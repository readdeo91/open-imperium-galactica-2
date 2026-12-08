#!/usr/bin/env python3
"""Read, print and compare ig2rec recordings (see recorder/record.h).

    ig2rec.py summary REC
    ig2rec.py check REC [--names names.csv] [--exe ig2nt.exe]
    ig2rec.py dump REC [--from N] [--to N] [--rng] [--commands] [--exe ig2nt.exe]
    ig2rec.py diff A B [--names names.csv] [--exe ig2nt.exe] [--start K]

`diff` lines up the ticks of two recordings from a game start and reports the
first place they differ: the commands of a step, a random draw (with its call
site), the tick's own values, the random streams, or the 4 KB pages of .data
whose hashes differ (with the named globals that live in them).
"""
import argparse
import bisect
import csv
import os
import struct
import sys
from dataclasses import dataclass, field

REC_HEADER, REC_SEED, REC_GAME_START, REC_COMMANDS, REC_RNG, REC_TICK, REC_SNAPSHOT, REC_NOTE = range(1, 9)
TYPE_NAMES = {1: "HEADER", 2: "SEED", 3: "GAME_START", 4: "COMMANDS", 5: "RNG", 6: "TICK", 7: "SNAPSHOT", 8: "NOTE"}
MAGIC = b"IG2REC01"
VERSION = 1
FLAG_RNG, FLAG_HOOKED = 1, 2
RNG_STREAMS = 21
RNG_GET_RANDOM, RNG_RANDOM_RANGE, RNG_INLINE, RNG_WEIGHTED_PICK = 1, 2, 3, 4
RNG_KIND_NAMES = {1: "GetRandom", 2: "Random_Range", 3: "inline step", 4: "Random_WeightedPick"}

RECORD = struct.Struct("<HHI")
HEADER = struct.Struct("<8s8I")
SEED = struct.Struct("<II")
GAME_START = struct.Struct("<III")
COMMANDS = struct.Struct("<iihHi")
RNG = struct.Struct("<BBHiiIIIi")
TICK = struct.Struct("<I6i8B%dIII" % RNG_STREAMS)
PAGE = struct.Struct("<II")
SNAPSHOT = struct.Struct("<III")

# Sizes of the C structs, checked by the tests against sizeof() in record.h.
STRUCT_SIZES = {
    "RecHeader": HEADER.size, "RecSeed": SEED.size, "RecGameStart": GAME_START.size,
    "RecCommandsHead": COMMANDS.size, "RecRng": RNG.size, "RecTickHead": TICK.size,
    "RecPage": PAGE.size, "RecSnapshotHead": SNAPSHOT.size,
}

TICK_FIELDS = ("net_step", "game_clock", "view_mode", "speed", "game_day", "sim_ticks",
               "paused", "network", "space_battle", "ground_battle", "init_complete", "anim",
               "game_active", "session_open")


class FormatError(Exception):
    pass


@dataclass
class Header:
    version: int
    data_start: int
    data_end: int
    page_size: int
    exe_timestamp: int
    start_ms: int
    snapshot_every: int
    flags: int


@dataclass
class Rng:
    kind: int
    stream: int
    lo: int
    hi: int
    state_before: int
    caller: int
    file_ptr: int
    line: int

    def key(self):
        return (self.kind, self.stream, self.lo, self.hi, self.state_before, self.caller)


@dataclass
class Commands:
    obj_step: int
    rec_step: int
    sender: int
    net_step: int
    data: bytes

    def key(self):
        return (self.obj_step, self.rec_step, self.sender, self.data)


@dataclass
class Tick:
    tick: int
    values: dict
    rng_streams: tuple
    data_hash: int
    changed: list  # [(page, hash)]
    rng_calls: list = field(default_factory=list)  # draws since the previous tick
    commands: list = field(default_factory=list)   # commands since the previous tick
    snapshot: tuple = None                         # (file offset of the bytes, start, length)


@dataclass
class Recording:
    path: str
    header: Header = None
    notes: list = field(default_factory=list)
    seeds: list = field(default_factory=list)        # (tick index, seed, caller)
    game_starts: list = field(default_factory=list)  # (tick index, kind, caller, arg)
    ticks: list = field(default_factory=list)
    pending_rng: list = field(default_factory=list)  # draws after the last tick
    pending_commands: list = field(default_factory=list)


def iter_records(path):
    """Yields (type, file offset of the payload, payload bytes)."""
    with open(path, "rb") as f:
        size = os.fstat(f.fileno()).st_size
        while True:
            head = f.read(RECORD.size)
            if not head:
                return
            if len(head) < RECORD.size:
                raise FormatError("truncated record header at %d" % (f.tell() - len(head)))
            rtype, _flags, length = RECORD.unpack(head)
            offset = f.tell()
            if rtype == REC_SNAPSHOT:
                # Keep snapshots on disk: read only their small head.
                payload = f.read(SNAPSHOT.size)
                f.seek(offset + length)
            else:
                payload = f.read(length)
            if offset + length > size or len(payload) != min(length, SNAPSHOT.size if rtype == REC_SNAPSHOT else length):
                # A recording cut off by a crash ends in a partial record: stop there.
                return
            yield rtype, offset, payload


def load(path):
    rec = Recording(path)
    for rtype, offset, p in iter_records(path):
        if rtype == REC_HEADER:
            magic, *rest = HEADER.unpack(p)
            if magic != MAGIC:
                raise FormatError("%s: not an ig2rec file" % path)
            rec.header = Header(*rest)
            if rec.header.version != VERSION:
                raise FormatError("%s: format version %d, expected %d" % (path, rec.header.version, VERSION))
        elif rtype == REC_NOTE:
            rec.notes.append(p.decode("latin-1"))
        elif rtype == REC_SEED:
            rec.seeds.append((len(rec.ticks), *SEED.unpack(p)))
        elif rtype == REC_GAME_START:
            rec.game_starts.append((len(rec.ticks), *GAME_START.unpack(p)))
        elif rtype == REC_RNG:
            kind, stream, _pad, *rest = RNG.unpack(p)
            rec.pending_rng.append(Rng(kind, stream, *rest))
        elif rtype == REC_COMMANDS:
            obj_step, rec_step, sender, length, net_step = COMMANDS.unpack_from(p)
            rec.pending_commands.append(Commands(obj_step, rec_step, sender, net_step,
                                                 p[COMMANDS.size:COMMANDS.size + length]))
        elif rtype == REC_TICK:
            v = TICK.unpack_from(p)
            n_changed = v[-1]
            changed = [PAGE.unpack_from(p, TICK.size + i * PAGE.size) for i in range(n_changed)]
            t = Tick(v[0], dict(zip(TICK_FIELDS, v[1:15])), tuple(v[15:15 + RNG_STREAMS]), v[-2], changed,
                     rec.pending_rng, rec.pending_commands)
            rec.pending_rng, rec.pending_commands = [], []
            rec.ticks.append(t)
        elif rtype == REC_SNAPSHOT:
            tick, start, length = SNAPSHOT.unpack(p)
            # The snapshot is written right after the tick it belongs to.
            if rec.ticks and rec.ticks[-1].tick == tick:
                rec.ticks[-1].snapshot = (offset + SNAPSHOT.size, start, length)
    if rec.header is None:
        raise FormatError("%s: no header record" % path)
    return rec


def read_snapshot(rec, tick):
    off, start, length = tick.snapshot
    with open(rec.path, "rb") as f:
        f.seek(off)
        return start, f.read(length)


# ---- call sites, names and commands ----

class Exe:
    """Reads strings out of ig2nt.exe by virtual address (for GetRandom's __FILE__)."""

    def __init__(self, path):
        self.data = open(path, "rb").read()
        pe = struct.unpack_from("<I", self.data, 0x3c)[0]
        nsec = struct.unpack_from("<H", self.data, pe + 6)[0]
        opt = struct.unpack_from("<H", self.data, pe + 20)[0]
        self.base = struct.unpack_from("<I", self.data, pe + 24 + 28)[0]
        self.sections = []
        for i in range(nsec):
            s = pe + 24 + opt + i * 40
            vsize, va, rawsize, rawptr = struct.unpack_from("<IIII", self.data, s + 8)
            self.sections.append((self.base + va, max(vsize, rawsize), rawptr, rawsize))

    def cstr(self, va):
        for start, size, rawptr, rawsize in self.sections:
            if start <= va < start + size and va - start < rawsize:
                off = rawptr + va - start
                end = self.data.find(b"\0", off, off + 260)
                return self.data[off:end if end >= 0 else off + 260].decode("latin-1")
        return None


class Names:
    """Global and function names from ig2source's names/names.csv."""

    def __init__(self, path):
        data, funcs = {}, {}
        with open(path, newline="", encoding="utf-8") as f:
            for row in csv.DictReader(f):
                sym = row["symbol"]
                try:
                    addr = int(sym.split("_", 1)[1], 16)
                except (IndexError, ValueError):
                    continue
                (funcs if row["kind"] == "function" else data)[addr] = row["name"]
        self.data_addrs = sorted(data)
        self.data = data
        self.func_addrs = sorted(funcs)
        self.funcs = funcs

    def globals_in(self, lo, hi):
        i = bisect.bisect_left(self.data_addrs, lo)
        out = []
        while i < len(self.data_addrs) and self.data_addrs[i] < hi:
            out.append((self.data_addrs[i], self.data[self.data_addrs[i]]))
            i += 1
        return out

    def global_at(self, addr):
        i = bisect.bisect_right(self.data_addrs, addr) - 1
        if i < 0:
            return "0x%x" % addr
        base = self.data_addrs[i]
        return self.data[base] if base == addr else "%s+0x%x" % (self.data[base], addr - base)

    def function_at(self, addr):
        i = bisect.bisect_right(self.func_addrs, addr) - 1
        if i < 0:
            return None
        base = self.func_addrs[i]
        return "%s+0x%x" % (self.funcs[base], addr - base)


def decode_commands(data):
    """Splits a step's buffer into (type, empire, [arg bytes]) commands:
    type:2 empire:2 (size:2 data:size)* 0:2. Returns None if it does not parse."""
    out, pos = [], 0
    try:
        while pos < len(data):
            ctype, empire = struct.unpack_from("<hh", data, pos)
            pos += 4
            args = []
            while True:
                (size,) = struct.unpack_from("<h", data, pos)
                pos += 2
                if size == 0:
                    break
                if size < 0 or pos + size > len(data):
                    return None
                args.append(data[pos:pos + size])
                pos += size
            out.append((ctype, empire, args))
    except struct.error:
        return None
    return out


def fmt_commands(c):
    head = "step %d (record %d) from empire %d, %d bytes" % (c.obj_step, c.rec_step, c.sender, len(c.data))
    cmds = decode_commands(c.data)
    if cmds is None:
        return head + ": " + c.data.hex()
    lines = [head]
    for ctype, empire, args in cmds:
        lines.append("    cmd 0x%x empire %d %s" % (ctype, empire, " ".join(a.hex() for a in args)))
    return "\n".join(lines)


def fmt_rng(r, exe=None, names=None):
    kind = RNG_KIND_NAMES.get(r.kind, "kind %d" % r.kind)
    where = "caller 0x%08x" % r.caller
    if names:
        fn = names.function_at(r.caller)
        if fn:
            where += " (%s)" % fn
    if r.kind in (RNG_INLINE, RNG_WEIGHTED_PICK):
        site = names.function_at(r.file_ptr) if names else None
        where += ", step at 0x%08x%s" % (r.file_ptr, " (%s)" % site if site else "")
        args = "stream %d, weight %d, total %d" % (r.stream, r.lo, r.hi) if r.kind == RNG_WEIGHTED_PICK \
            else "stream %d" % r.stream
    else:
        if r.file_ptr:
            src = exe.cstr(r.file_ptr) if exe else None
            where += " %s:%d" % (src if src else "file@0x%08x" % r.file_ptr, r.line)
        args = "stream %d, %d..%d" % (r.stream, r.lo, r.hi)
    return "%s(%s) state 0x%08x, %s" % (kind, args, r.state_before, where)


def lcg_step(state):
    """One step of the game's generator (GetRandom): x * 0x343fd + 0x269ec3, rotated right by 11."""
    x = (state * 0x343FD + 0x269EC3) & 0xFFFFFFFF
    return ((x >> 11) | (x << 21)) & 0xFFFFFFFF


def fmt_tick(t):
    v = t.values
    flags = [k for k in ("paused", "network", "space_battle", "ground_battle", "anim") if v[k]]
    return ("tick %d: step %d clock %d day %d sim tick %d view %d speed %d%s, %d pages changed, hash %08x"
            % (t.tick, v["net_step"], v["game_clock"], v["game_day"], v["sim_ticks"], v["view_mode"],
               v["speed"], " [" + " ".join(flags) + "]" if flags else "", len(t.changed), t.data_hash))


# ---- commands ----

def cmd_summary(args):
    rec = load(args.rec)
    h = rec.header
    print("%s" % rec.path)
    print("  exe timestamp 0x%08x, .data 0x%x-0x%x, page %d, snapshot every %d ticks"
          % (h.exe_timestamp, h.data_start, h.data_end, h.page_size, h.snapshot_every))
    print("  hooks %s, random draws %s" % ("installed" if h.flags & FLAG_HOOKED else "NOT installed",
                                          "logged" if h.flags & FLAG_RNG else "not logged"))
    for n in rec.notes:
        print("  note: %s" % n)
    for at, seed, caller in rec.seeds:
        print("  seed %d (0x%08x) before tick #%d, caller 0x%08x" % (seed, seed, at, caller))
    for at, kind, caller, arg in rec.game_starts:
        print("  %s game start before tick #%d (arg %d)" % ("single" if kind == 1 else "network", at, arg))
    ticks = rec.ticks
    print("  %d ticks" % len(ticks))
    if ticks:
        print("    first: %s" % fmt_tick(ticks[0]))
        print("    last:  %s" % fmt_tick(ticks[-1]))
    print("  %d random draws, %d command blocks (%d with commands), %d snapshots"
          % (sum(len(t.rng_calls) for t in ticks) + len(rec.pending_rng),
             sum(len(t.commands) for t in ticks) + len(rec.pending_commands),
             sum(1 for t in ticks for c in t.commands if c.data),
             sum(1 for t in ticks if t.snapshot)))
    return 0


def check_rng(rec):
    """Follows every random stream through the recording. Each draw should start from
    the state the previous draw left. A break is one of:
      reset      the stream was set to 0 (UpdateColonyVisuals does this to stream 12)
      restored   the stream went back to a state it had before (UpdateColonyVisuals and
                 a diplomacy function save a stream, draw from it, and put it back)
      unexplained  anything else: a step the recorder does not hook, or a bad recording
    The same is checked for the stream values stored at every tick.
    Returns (Counter of outcomes, list of unexplained (tick, stream, expected, found, draw or None))."""
    from collections import Counter, defaultdict
    expect, seen = {}, defaultdict(set)
    counts, bad = Counter(), []

    def follow(tick, stream, found, draw, what):
        if stream not in expect:
            counts[what + " first"] += 1
        elif expect[stream] == found:
            counts[what + " chained"] += 1
        elif found == 0:
            counts[what + " reset"] += 1
        elif found in seen[stream]:
            counts[what + " restored"] += 1
        else:
            counts[what + " unexplained"] += 1
            bad.append((tick, stream, expect[stream], found, draw))
        seen[stream].add(found)

    for t in rec.ticks:
        for r in t.rng_calls:
            follow(t.tick, r.stream, r.state_before, r, "draw")
            expect[r.stream] = lcg_step(r.state_before)
            seen[r.stream].add(expect[r.stream])
        for stream, value in enumerate(t.rng_streams):
            follow(t.tick, stream, value, None, "tick")
            expect[stream] = value
    return counts, bad


def cmd_check(args):
    rec = load(args.rec)
    names = Names(args.names) if args.names else None
    exe = Exe(args.exe) if args.exe else None
    if not rec.header.flags & FLAG_RNG:
        print("random draws were not logged in this recording")
        return 2
    counts, bad = check_rng(rec)
    for what in ("draw", "tick"):
        print("%s: %s" % (what, ", ".join("%d %s" % (counts[what + " " + k], k)
                                          for k in ("chained", "first", "reset", "restored", "unexplained"))))
    for tick, stream, expected, found, draw in bad[:args.limit]:
        line = "  tick %d stream %d: expected 0x%08x, found 0x%08x" % (tick, stream, expected, found)
        if draw:
            line += " at " + fmt_rng(draw, exe, names)
        else:
            line += " in the tick's stream values"
        print(line)
    if len(bad) > args.limit:
        print("  ... %d more" % (len(bad) - args.limit))
    return 1 if bad else 0


def cmd_dump(args):
    rec = load(args.rec)
    exe = Exe(args.exe) if args.exe else None
    names = Names(args.names) if args.names else None
    lo, hi = args.from_tick, args.to_tick
    for t in rec.ticks:
        if t.tick < lo or (hi is not None and t.tick > hi):
            continue
        if args.commands or args.all:
            for c in t.commands:
                print("  commands: " + fmt_commands(c))
        if args.rng or args.all:
            for r in t.rng_calls:
                print("  rng: " + fmt_rng(r, exe, names))
        print(fmt_tick(t))
    return 0


def tick_window(rec, start_index):
    if not rec.game_starts:
        return rec.ticks
    if start_index >= len(rec.game_starts):
        raise SystemExit("%s has only %d game starts" % (rec.path, len(rec.game_starts)))
    return rec.ticks[rec.game_starts[start_index][0]:]


def describe_pages(pages, header, names, limit=12):
    lines = []
    for page in pages[:limit]:
        lo = header.data_start + page * header.page_size
        hi = lo + header.page_size
        line = "    page %d (0x%x-0x%x)" % (page, lo, hi - 1)
        if names:
            g = names.globals_in(lo, hi)
            if g:
                shown = ", ".join(n for _, n in g[:8])
                line += ": " + shown + (" (+%d more)" % (len(g) - 8) if len(g) > 8 else "")
        lines.append(line)
    if len(pages) > limit:
        lines.append("    ... and %d more pages" % (len(pages) - limit))
    return lines


def snapshot_diff(ra, ta, rb, tb, names, limit=20):
    sa, da = read_snapshot(ra, ta)
    sb, db = read_snapshot(rb, tb)
    if sa != sb or len(da) != len(db):
        return ["    snapshots cover different ranges"]
    lines, i, n = [], 0, len(da)
    while i < n and len(lines) < limit:
        if da[i] != db[i]:
            j = i
            while j < n and da[j] != db[j] and j - i < 16:
                j += 1
            addr = sa + i
            label = names.global_at(addr) if names else "0x%x" % addr
            lines.append("    0x%x %s: %s -> %s" % (addr, label, da[i:j].hex(), db[i:j].hex()))
            i = j
        else:
            i += 1
    return lines


def cmd_diff(args):
    ra, rb = load(args.a), load(args.b)
    exe = Exe(args.exe) if args.exe else None
    names = Names(args.names) if args.names else None
    if ra.header.exe_timestamp != rb.header.exe_timestamp:
        print("warning: recorded from different executables")
    seeds_a = [s for _, s, _ in ra.seeds]
    seeds_b = [s for _, s, _ in rb.seeds]
    if seeds_a != seeds_b:
        print("note: random seeds differ: %s vs %s" % (seeds_a, seeds_b))
    wa, wb = tick_window(ra, args.start), tick_window(rb, args.start)
    pages_a, pages_b = {}, {}
    for t in ra.ticks[:len(ra.ticks) - len(wa)]:
        pages_a.update(t.changed)
    for t in rb.ticks[:len(rb.ticks) - len(wb)]:
        pages_b.update(t.changed)
    pending_diff = None  # (index, pages) of a data difference waiting for a snapshot pair

    for i, (ta, tb) in enumerate(zip(wa, wb)):
        pages_a.update(ta.changed)
        pages_b.update(tb.changed)
        where = "tick %d of A / %d of B (game-start tick +%d)" % (ta.tick, tb.tick, i)

        if pending_diff:  # only looking for the next snapshot pair now
            if ta.snapshot and tb.snapshot:
                _, first_where, pages = pending_diff
                print("first difference: game data at " + first_where)
                print("  %d pages differ:" % len(pages))
                print("\n".join(describe_pages(pages, ra.header, names)))
                print("  bytes at the next snapshot pair (%s):" % where)
                print("\n".join(snapshot_diff(ra, ta, rb, tb, names)))
                return 1
            continue

        ca, cb = [c.key() for c in ta.commands], [c.key() for c in tb.commands]
        if ca != cb:
            print("first difference: commands before " + where)
            for c in ta.commands:
                print("  A: " + fmt_commands(c))
            for c in tb.commands:
                print("  B: " + fmt_commands(c))
            return 1

        for k, (x, y) in enumerate(zip(ta.rng_calls, tb.rng_calls)):
            if x.key() != y.key():
                print("first difference: random draw %d before %s" % (k, where))
                print("  A: " + fmt_rng(x, exe, names))
                print("  B: " + fmt_rng(y, exe, names))
                return 1
        if len(ta.rng_calls) != len(tb.rng_calls):
            n = min(len(ta.rng_calls), len(tb.rng_calls))
            print("first difference: %d random draws in A, %d in B before %s"
                  % (len(ta.rng_calls), len(tb.rng_calls), where))
            longer = ta.rng_calls if len(ta.rng_calls) > n else tb.rng_calls
            print("  first extra draw (%s): %s" % ("A" if longer is ta.rng_calls else "B",
                                                    fmt_rng(longer[n], exe, names)))
            return 1

        diffs = [k for k in TICK_FIELDS if ta.values[k] != tb.values[k]]
        if diffs:
            print("first difference: tick values at " + where)
            for k in diffs:
                print("  %s: %d vs %d" % (k, ta.values[k], tb.values[k]))
            return 1

        if ta.rng_streams != tb.rng_streams:
            print("first difference: random streams at " + where)
            for s, (x, y) in enumerate(zip(ta.rng_streams, tb.rng_streams)):
                if x != y:
                    print("  stream %d: 0x%08x vs 0x%08x" % (s, x, y))
            return 1

        if ta.data_hash != tb.data_hash:
            pages = sorted(p for p in set(pages_a) | set(pages_b) if pages_a.get(p) != pages_b.get(p))
            pending_diff = (i, where, pages)
            if not args.wait_snapshot:
                break
            if ta.snapshot and tb.snapshot:  # this tick has the bytes already
                print("first difference: game data at " + where)
                print("  %d pages differ:" % len(pages))
                print("\n".join(describe_pages(pages, ra.header, names)))
                print("  bytes:")
                print("\n".join(snapshot_diff(ra, ta, rb, tb, names)))
                return 1

    if pending_diff:
        _, where, pages = pending_diff
        print("first difference: game data at " + where)
        print("  %d pages differ:" % len(pages))
        print("\n".join(describe_pages(pages, ra.header, names)))
        return 1

    n = min(len(wa), len(wb))
    if len(wa) != len(wb):
        print("no difference in the %d ticks both have (A has %d, B has %d)" % (n, len(wa), len(wb)))
    else:
        print("no difference in %d ticks" % n)
    return 0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("summary", help="what a recording contains")
    p.add_argument("rec")
    p.set_defaults(fn=cmd_summary)

    p = sub.add_parser("check", help="follow the random streams and report unexplained changes")
    p.add_argument("rec")
    p.add_argument("--limit", type=int, default=20, help="unexplained changes to list")
    p.add_argument("--exe", help="ig2nt.exe, to show GetRandom's source file names")
    p.add_argument("--names", help="ig2source names/names.csv, to name call sites")
    p.set_defaults(fn=cmd_check)

    p = sub.add_parser("dump", help="print ticks, and optionally draws and commands")
    p.add_argument("rec")
    p.add_argument("--from", dest="from_tick", type=int, default=0)
    p.add_argument("--to", dest="to_tick", type=int)
    p.add_argument("--rng", action="store_true", help="print random draws")
    p.add_argument("--commands", action="store_true", help="print commands")
    p.add_argument("--all", action="store_true", help="print draws and commands")
    p.add_argument("--exe", help="ig2nt.exe, to show GetRandom's source file names")
    p.add_argument("--names", help="ig2source names/names.csv, to name call sites")
    p.set_defaults(fn=cmd_dump)

    p = sub.add_parser("diff", help="first difference between two recordings")
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--start", type=int, default=0, help="line up from this game start (0 = first)")
    p.add_argument("--exe", help="ig2nt.exe, to show GetRandom's source file names")
    p.add_argument("--names", help="ig2source names/names.csv, to name pages, globals and call sites")
    p.add_argument("--wait-snapshot", action="store_true",
                   help="on a data difference, go on to the next snapshot pair and show the bytes")
    p.set_defaults(fn=cmd_diff)

    args = ap.parse_args(argv)
    try:
        return args.fn(args)
    except FormatError as e:
        print("error: %s" % e, file=sys.stderr)
        return 2


if __name__ == "__main__":
    sys.exit(main())
