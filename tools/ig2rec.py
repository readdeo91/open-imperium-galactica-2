#!/usr/bin/env python3
"""Read, print and compare ig2rec recordings (see recorder/record.h).

    ig2rec.py summary REC
    ig2rec.py check REC [--names names.csv] [--exe ig2nt.exe]
    ig2rec.py script REC -o FILE [--start K]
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
import dataclasses
import hashlib
import os
import re
import collections
import struct
import sys
import zlib
from dataclasses import dataclass, field

(REC_HEADER, REC_SEED, REC_GAME_START, REC_COMMANDS, REC_RNG, REC_TICK, REC_SNAPSHOT, REC_NOTE, REC_TICK_START,
 REC_SCREEN_WRITES, REC_INPUT, REC_COMMAND_ORIGIN, REC_FRAME_RAND, REC_SAVE, REC_PASS, REC_SCREEN_STATE, REC_HEAP,
 REC_HEAP_COPY, REC_NEW_OBJECT, REC_HELD, REC_STRAY_READ, REC_STATE, REC_SHOT, REC_SOUND) = range(1, 25)
MAGIC = b"IG2REC01"
VERSIONS = (1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11)
START_SINGLE, START_MULTI, START_LOAD = 1, 2, 3
START_NAMES = {1: "single-player game", 2: "network game", 3: "load"}
PHASE_OTHER, PHASE_FRAME, PHASE_TICK, PHASE_STEP = 0, 1, 2, 3  # recorder/record.h
PHASE_NAMES = {0: "other", 1: "screen frame", 2: "simulation tick", 3: "step"}
FLAG_RNG, FLAG_HOOKED = 1, 2
RNG_STREAMS = 21
RNG_GET_RANDOM, RNG_RANDOM_RANGE, RNG_INLINE, RNG_WEIGHTED_PICK = 1, 2, 3, 4
RNG_KIND_NAMES = {1: "GetRandom", 2: "Random_Range", 3: "inline step", 4: "Random_WeightedPick"}

RECORD = struct.Struct("<HHI")
HEADER = struct.Struct("<8s8I")
SEED = struct.Struct("<II")
GAME_START = struct.Struct("<III")      # version 1
GAME_START_V2 = struct.Struct("<IIIII")
COMMANDS = struct.Struct("<iihHi")
RNG = struct.Struct("<BBHiiIIIi")
TICK = struct.Struct("<I6i8B%dIII" % RNG_STREAMS)
PAGE = struct.Struct("<II")
SNAPSHOT = struct.Struct("<III")
TICK_START = struct.Struct("<Iiii4B")     # version 2
TICK_START_V3 = struct.Struct("<Iiii4BI")
TICK_START_FIELDS = ("frames", "view_mode", "current_planet", "speed", "paused", "init_complete", "anim", "game_active",
                     "ms")
SCREEN_WRITES = struct.Struct("<II")
SCREEN_RUN = struct.Struct("<IH")
INPUT = struct.Struct("<8I2i")
ORIGIN_RETS = 12
ORIGIN = struct.Struct("<IHhiI%dI" % ORIGIN_RETS)
FRAME_RAND = struct.Struct("<IHH")  # version 4: tick_rand, n_frames, n_states; then n_states u32
INPUT_V5 = struct.Struct("<8I2i3i4B")
SAVE = struct.Struct("<6I")
PASS = struct.Struct("<II4B")
SCREEN_STATE = struct.Struct("<IIIiiBBH")
HEAP_HEAD = struct.Struct("<4I")
HEAP_ITEM = struct.Struct("<HHII")
NEW_OBJECT = struct.Struct("<IBBHIII")  # RecNewObject: tick, site, phase, reserved, addr, size, rand
NEW_OBJECT_SITES = {1: "tank", 2: "turret", 3: "mine", 4: "loaded"}
RPL_NEW_OBJECT = struct.Struct("<IBHI")  # RplNewObject: tick from the script's start, site, size, rand
STRAY_READ = struct.Struct("<IHHIII")  # RecStrayRead / RplStrayRead: tick, site, ok, index, x, y
STRAY_GUARD_POST, STRAY_MEMBERS = 1, 2
HELD = struct.Struct("<IBBHII")  # RecHeld: tick, kind, reserved, planet, index, size
RPL_HELD = struct.Struct("<BHHH")  # RplHeld: kind, planet, index, size
HELD_OBJECT, HELD_MEMBERS, HELD_PATH, HELD_BUILDINGS, HELD_STREAMS, HELD_GONE, HELD_PLANET = 1, 2, 3, 4, 5, 6, 7
HELD_NAMES = {1: "object", 2: "members", 3: "path", 4: "buildings", 5: "streams", 6: "gone", 7: "planet record"}
HELD_POINTER_OFFSETS = (0x0, 0x94, 0x154, 0x160, 0x168, 0x170, 0x178, 0x19c, 0x234, 0x270)  # recorder/record.h
HEAP_FLEET, HEAP_PLANET_OBJECT, HEAP_MEMBERS, HEAP_PATH, HEAP_LOSSES, HEAP_PROXIMITY = 1, 2, 3, 4, 5, 6
HEAP_KIND_NAMES = {1: "fleet", 2: "planet object", 3: "members", 4: "path", 5: "loss list", 6: "proximity grid"}
STATE_HEAD = struct.Struct("<II")  # RecStateHead: tick, len (version 9)
SHOT = struct.Struct("<IIIiHHBBHIIII")  # RecShot (version 11)
SOUND = struct.Struct("<8I6IBBH")       # RecSound (version 11)
SHOT_REASONS = {1: "screen", 2: "input", 3: "timer"}
SOUND_FUNCTIONS = {0x522220: "PlayMusicTrack", 0x55dea0: "PlaySoundEffect", 0x55e360: "StopAllMusic",
                   0x55e520: "PlayWavFile", 0x55e760: "PlaySoundEffectFile", 0x55f080: "PlayClickSound",
                   0x55f840: "SoundEffect_Stop", 0x560960: "MessageVoice_Stop", 0x560c50: "MessageVoice_Play",
                   0x562500: "StartSoundBufferPlayback", 0x56c1e0: "PlayRaceSpeech", 0x56c820: "SoundFile_Play",
                   0x56c8a0: "Speech_PlayFile", 0x5721f0: "SpaceBattle_EmitExplosionFlash"}
WM_NAMES = {0x0f: "WM_PAINT", 0x10: "WM_CLOSE", 0x12: "WM_QUIT", 0x1c: "WM_ACTIVATEAPP", 0x100: "WM_KEYDOWN",
            0x101: "WM_KEYUP", 0x102: "WM_CHAR", 0x104: "WM_SYSKEYDOWN", 0x105: "WM_SYSKEYUP", 0x113: "WM_TIMER",
            0x200: "WM_MOUSEMOVE", 0x201: "WM_LBUTTONDOWN", 0x202: "WM_LBUTTONUP", 0x203: "WM_LBUTTONDBLCLK",
            0x204: "WM_RBUTTONDOWN", 0x205: "WM_RBUTTONUP", 0x206: "WM_RBUTTONDBLCLK", 0x20a: "WM_MOUSEWHEEL"}
# Values a replay gives each tick (frames and game_active are not forced).
GATE_FIELDS = ("view_mode", "current_planet", "speed", "paused", "init_complete", "anim")

RPL_MAGIC = b"IG2RPL01"
RPL_VERSION = 15
RPL_HEADER = struct.Struct("<8s8I")
RPL_TICK = struct.Struct("<4BiiiHHBHHBBHHI")
RPL_PASS = struct.Struct("<BBBh")  # RplPass: frames, ticks, inputs (version 14), ms from the tick start (15)
RPL_PASS_NO_MS = -32768
RPL_INPUT = struct.Struct("<HIIIBhhBBIBii")
RPL_NO_UI_FRAME = 0xffff
RPL_STREAM = struct.Struct("<BI")
RPL_WRITE = struct.Struct("<IH")
VISUAL_STREAM = 12  # UpdateColonyVisuals: scenery only, never read by the simulation
# Sizes of the C structs, checked by the tests against sizeof() in record.h.
STRUCT_SIZES = {
    "RecHeader": HEADER.size, "RecSeed": SEED.size, "RecGameStart": GAME_START_V2.size,
    "RecCommandsHead": COMMANDS.size, "RecRng": RNG.size, "RecTickHead": TICK.size,
    "RecPage": PAGE.size, "RecSnapshotHead": SNAPSHOT.size, "RecTickStart": TICK_START_V3.size,
    "RecScreenWritesHead": SCREEN_WRITES.size, "RecInput": INPUT_V5.size, "RecCommandOrigin": ORIGIN.size,
    "RplHeader": RPL_HEADER.size, "RplTick": RPL_TICK.size, "RplPass": RPL_PASS.size, "RplStream": RPL_STREAM.size, "RplWrite": RPL_WRITE.size,
    "RplInput": RPL_INPUT.size, "RecFrameRandHead": FRAME_RAND.size, "RecSave": SAVE.size, "RecPass": PASS.size,
    "RecScreenState": SCREEN_STATE.size, "RecHeapHead": HEAP_HEAD.size, "RecHeapItem": HEAP_ITEM.size,
    "RecShot": SHOT.size, "RecSound": SOUND.size,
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
    phase: int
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
class Seed:
    at: int  # index of the next tick
    seed: int
    caller: int
    seq: int  # record number in the file


@dataclass
class GameStart:
    at: int
    kind: int
    caller: int
    arg: int
    save_size: int
    save_hash: int
    seq: int


@dataclass
class Input:
    tick: int
    frames: int
    ms: int
    hwnd: int
    message: int
    wparam: int
    lparam: int
    time: int
    x: int
    y: int
    # version 5: the screen as the message was taken (None before)
    view: int = None
    hover: int = None
    requested: int = None
    switching: int = None
    animating: int = None
    window_active: int = None


@dataclass
class Save:
    tick: int       # recorder tick count
    slot: int       # slot the game asked for
    file_slot: int  # file written (a replay writes slot + 100)
    size: int
    hash: int
    copied: int


@dataclass
class Pass:
    ms: int
    tick: int
    inputs: int
    frames: int
    ticks: int


@dataclass
class ScreenState:
    tick: int
    frames: int
    ms: int
    view: int
    requested: int
    switching: int
    animating: int


@dataclass
class CommandOrigin:
    tick: int
    phase: int
    type: int
    empire: int
    size: int
    rets: tuple  # return addresses into the exe, the direct caller first


@dataclass
class Tick:
    tick: int
    values: dict
    rng_streams: tuple
    data_hash: int
    changed: list  # [(page, hash)]
    rng_calls: list = field(default_factory=list)  # draws since the previous tick
    commands: list = field(default_factory=list)   # commands applied in this tick's step
    snapshot: tuple = None                         # (file offset of the bytes, start, length)
    start: dict = None                             # TICK_START values the tick used (version 2)
    # Version 3, all since the previous tick record:
    screen_writes: list = None                     # [(offset from data_start, new bytes)] made outside steps
    inputs: list = field(default_factory=list)     # [Input] messages the game took
    origins: list = field(default_factory=list)    # [CommandOrigin] commands queued
    # Version 4: rand() state at each frame start since the previous tick start, and at
    # this tick's start: (frame states tuple, n_frames, tick start state)
    frame_rand: tuple = None
    # Version 5: main-loop passes and screen state changes since the previous tick
    # record; heap objects hashed at this tick: {"total", "objects", "items": [(kind,
    # owner, index, hash)]}; raw copies written with its snapshot: [(kind, owner, index,
    # file offset of the bytes, length)]
    passes: list = field(default_factory=list)
    screen_states: list = field(default_factory=list)
    heap: dict = None
    heap_copies: list = field(default_factory=list)
    # Version 6: planet ground objects allocated since the previous tick record, before
    # their constructors ran: [(tick, site, phase, file offset of the bytes, length, rand() state)]
    new_objects: list = field(default_factory=list)
    # Version 7: ground state that changed in this tick, written at its step:
    # [(kind, planet, index, file offset of the bytes, length)]
    held: list = field(default_factory=list)
    # Version 8: reads past the end of lists in the step before: [(tick, site, ok, index, x, y)]
    stray_reads: list = field(default_factory=list)


@dataclass
class Recording:
    path: str
    header: Header = None
    notes: list = field(default_factory=list)
    seeds: list = field(default_factory=list)        # [Seed]
    game_starts: list = field(default_factory=list)  # [GameStart]
    ticks: list = field(default_factory=list)
    pending_rng: list = field(default_factory=list)  # draws after the last tick
    pending_commands: list = field(default_factory=list)  # commands before the first tick
    pending_start: dict = None
    pending_frame_rand: tuple = None
    pending_passes: list = field(default_factory=list)
    pending_screen_states: list = field(default_factory=list)
    saves: list = field(default_factory=list)  # [Save] (version 5)
    pending_screen: list = None
    pending_inputs: list = field(default_factory=list)
    pending_origins: list = field(default_factory=list)
    pending_new_objects: list = field(default_factory=list)
    pending_stray_reads: list = field(default_factory=list)
    dropped: int = 0  # records past MAX_PER_TICK / MAX_NOTES, not kept


# A game that stops ticking can go on writing draws and screen records for ever (a
# stalled replay wrote 60 GB): the reader keeps at most this many of each kind per tick,
# and this many notes, so it never runs out of memory.
MAX_PER_TICK = 200000
MAX_NOTES = 100000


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


def iter_ticks(rec):
    """Reads rec.path tick by tick: yields each Tick once its commands and snapshot are
    attached, and fills rec's header, notes, seeds and game starts as it goes (seeds and
    game starts come before the ticks they belong to). Keeps no tick itself, so a
    recording of any length takes little memory this way."""
    path, n_ticks, last = rec.path, 0, None
    for seq, (rtype, offset, p) in enumerate(iter_records(path)):
        if rtype == REC_HEADER:
            magic, *rest = HEADER.unpack(p)
            if magic != MAGIC:
                raise FormatError("%s: not an ig2rec file" % path)
            rec.header = Header(*rest)
            if rec.header.version not in VERSIONS:
                raise FormatError("%s: format version %d, expected one of %s" % (path, rec.header.version, VERSIONS))
        elif rtype == REC_NOTE:
            if len(rec.notes) < MAX_NOTES:
                rec.notes.append(p.decode("latin-1"))
            else:
                rec.dropped += 1
        elif rtype == REC_SEED:
            rec.seeds.append(Seed(n_ticks, *SEED.unpack(p), seq))
        elif rtype == REC_GAME_START:
            v = GAME_START_V2.unpack(p) if len(p) >= GAME_START_V2.size else GAME_START.unpack(p) + (0, 0)
            rec.game_starts.append(GameStart(n_ticks, *v, seq))
            rec.pending_new_objects = []  # a load allocates its objects after this
            rec.pending_stray_reads = []
        elif rtype == REC_RNG:
            if len(rec.pending_rng) < MAX_PER_TICK:
                rec.pending_rng.append(Rng(*RNG.unpack(p)))
            else:
                rec.dropped += 1
        elif rtype == REC_COMMANDS:
            obj_step, rec_step, sender, length, net_step = COMMANDS.unpack_from(p)
            c = Commands(obj_step, rec_step, sender, net_step, p[COMMANDS.size:COMMANDS.size + length])
            # Written by Net_AdvanceStep after its TICK record: they belong to that tick.
            (last.commands if last else rec.pending_commands).append(c)
        elif rtype == REC_SAVE:
            rec.saves.append(Save(*SAVE.unpack(p)))
        elif rtype == REC_PASS:
            if len(rec.pending_passes) < MAX_PER_TICK:
                rec.pending_passes.append(Pass(*PASS.unpack(p)[:5]))
            else:
                rec.dropped += 1
        elif rtype == REC_SCREEN_STATE:
            if len(rec.pending_screen_states) < MAX_PER_TICK:
                rec.pending_screen_states.append(ScreenState(*SCREEN_STATE.unpack(p)[:7]))
        elif rtype == REC_HEAP:
            # written right after the tick record of the same tick
            tick, n_items, total, n_objects = HEAP_HEAD.unpack_from(p)
            if last and last.tick == tick:
                if last.heap is None:
                    last.heap = {"total": None, "objects": None, "items": []}
                last.heap["items"].extend(HEAP_ITEM.unpack_from(p, HEAP_HEAD.size + k * HEAP_ITEM.size)
                                          for k in range(n_items))
                if n_objects:
                    last.heap["total"], last.heap["objects"] = total, n_objects
        elif rtype == REC_HEAP_COPY:
            kind, owner, index, _ = HEAP_ITEM.unpack_from(p)
            if last:  # written with the snapshot, after the tick record
                last.heap_copies.append((kind, owner, index, offset + HEAP_ITEM.size, len(p) - HEAP_ITEM.size))
        elif rtype == REC_HELD:
            _tick, kind, _, planet, index, n = HELD.unpack_from(p)
            if last:  # written at the step, after the tick record
                last.held.append((kind, planet, index, offset + HELD.size, n))
        elif rtype == REC_NEW_OBJECT:
            tick, site, phase, _, _addr, n, rand_state = NEW_OBJECT.unpack_from(p)
            rec.pending_new_objects.append((tick, site, phase, offset + NEW_OBJECT.size, n, rand_state))
        elif rtype == REC_STRAY_READ:
            rec.pending_stray_reads.append(STRAY_READ.unpack_from(p))
        elif rtype == REC_FRAME_RAND:
            tick_rand, n_frames, n_states = FRAME_RAND.unpack_from(p)
            rec.pending_frame_rand = (struct.unpack_from("<%dI" % n_states, p, FRAME_RAND.size), n_frames, tick_rand)
        elif rtype == REC_TICK_START:
            v = TICK_START_V3.unpack(p) if len(p) >= TICK_START_V3.size else TICK_START.unpack(p) + (None,)
            rec.pending_start = dict(zip(TICK_START_FIELDS, v))
        elif rtype == REC_SCREEN_WRITES:
            _tick, n_runs = SCREEN_WRITES.unpack_from(p)
            pos = SCREEN_WRITES.size
            if rec.pending_screen is None:
                rec.pending_screen = []
            for _ in range(n_runs):
                off, ln = SCREEN_RUN.unpack_from(p, pos)
                pos += SCREEN_RUN.size
                if len(rec.pending_screen) < MAX_PER_TICK:
                    rec.pending_screen.append((off, p[pos:pos + ln]))
                else:
                    rec.dropped += 1
                pos += ln
        elif rtype == REC_INPUT:
            if len(rec.pending_inputs) < MAX_PER_TICK:
                v = INPUT_V5.unpack(p) if len(p) >= INPUT_V5.size else INPUT.unpack(p)
                rec.pending_inputs.append(Input(*v[:16]))
            else:
                rec.dropped += 1
        elif rtype == REC_COMMAND_ORIGIN:
            v = ORIGIN.unpack(p)
            if len(rec.pending_origins) < MAX_PER_TICK:
                rec.pending_origins.append(CommandOrigin(*v[:5], tuple(r for r in v[5:] if r)))
            else:
                rec.dropped += 1
        elif rtype == REC_TICK:
            v = TICK.unpack_from(p)
            n_changed = v[-1]
            changed = [PAGE.unpack_from(p, TICK.size + i * PAGE.size) for i in range(n_changed)]
            t = Tick(v[0], dict(zip(TICK_FIELDS, v[1:15])), tuple(v[15:15 + RNG_STREAMS]), v[-2], changed,
                     rec.pending_rng, [], start=rec.pending_start, screen_writes=rec.pending_screen,
                     inputs=rec.pending_inputs, origins=rec.pending_origins,
                     frame_rand=rec.pending_frame_rand, passes=rec.pending_passes,
                     screen_states=rec.pending_screen_states, new_objects=rec.pending_new_objects,
                     stray_reads=rec.pending_stray_reads)
            rec.pending_new_objects = []
            rec.pending_stray_reads = []
            rec.pending_rng, rec.pending_start, rec.pending_screen = [], None, None
            rec.pending_frame_rand = None
            rec.pending_passes, rec.pending_screen_states = [], []
            rec.pending_inputs, rec.pending_origins = [], []
            n_ticks += 1
            if last:
                yield last
            last = t
        elif rtype == REC_SNAPSHOT:
            tick, start, length = SNAPSHOT.unpack(p)
            # The snapshot is written right after the tick it belongs to.
            if last and last.tick == tick:
                last.snapshot = (offset + SNAPSHOT.size, start, length)
    if rec.header is None:
        raise FormatError("%s: no header record" % path)
    if last:
        yield last


def load(path, keep=None):
    """The whole recording in memory. keep(i) (optional) says which ticks (by index)
    keep their draws, screen writes, inputs, command origins and page hashes; the others
    keep only their values, start values and commands. A whole recording of an hour
    takes several GB otherwise."""
    rec = Recording(path)
    for i, t in enumerate(iter_ticks(rec)):
        if keep is not None and not keep(i):
            t.rng_calls, t.screen_writes, t.inputs, t.origins, t.changed = [], None, [], [], []
        rec.ticks.append(t)
    if rec.header is None:
        raise FormatError("%s: no header record" % path)
    return rec


def load_for_script(path, to_tick=None):
    """The recording with only what build_script uses: each tick keeps its commands,
    start values, screen writes and inputs; its draws are reduced to the stream states
    the script carries (screen_stream_states), and page hashes and command origins are
    dropped. A three-hour recording (1.4 GB) needed more than 10 GB with load()."""
    rec = Recording(path)
    recent = {}
    prev = None
    for t in iter_ticks(rec):
        if to_tick is not None and t.tick > to_tick:
            break
        t.script_streams = screen_stream_states(t, recent)
        t.script_streams += unexplained_streams(prev, t, t.script_streams)
        prev = t
        t.rng_calls, t.origins, t.changed = [], [], []
        rec.ticks.append(t)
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
    phase = " [%s]" % PHASE_NAMES.get(r.phase, r.phase) if r.phase else ""
    return "%s(%s) state 0x%08x, %s%s" % (kind, args, r.state_before, where, phase)


def fmt_input(i):
    return "input %s wparam 0x%x lparam 0x%x at (%d,%d), %d frames into the tick, clock %d" % (
        WM_NAMES.get(i.message, "0x%x" % i.message), i.wparam, i.lparam, i.x, i.y, i.frames, i.ms)


def fmt_origin(o, names=None):
    where = []
    for r in o.rets[:4]:
        fn = names.function_at(r) if names else None
        where.append(fn or "0x%08x" % r)
    return "queued cmd 0x%x empire %d (%d bytes) [%s] from %s" % (
        o.type & 0xffff, o.empire, o.size, PHASE_NAMES.get(o.phase, o.phase), " < ".join(where))


def fmt_screen_writes(w, names=None, data_start=0, limit=8):
    parts = []
    for off, b in w[:limit]:
        g = names.global_at(data_start + off) if names else None
        parts.append("%s=%s" % (g or "0x%x" % (data_start + off), b[:16].hex() + ("..." if len(b) > 16 else "")))
    more = " (+%d more)" % (len(w) - limit) if len(w) > limit else ""
    return "screen writes %d runs, %d bytes: %s%s" % (len(w), sum(len(b) for _, b in w), " ".join(parts), more)


def lcg_step(state):
    """One step of the game's generator (GetRandom): x * 0x343fd + 0x269ec3, rotated right by 11."""
    x = (state * 0x343FD + 0x269EC3) & 0xFFFFFFFF
    return ((x >> 11) | (x << 21)) & 0xFFFFFFFF


def fmt_tick(t):
    v = t.values
    flags = [k for k in ("paused", "network", "space_battle", "ground_battle", "anim") if v[k]]
    out = ("tick %d: step %d clock %d day %d sim tick %d view %d speed %d%s, %d pages changed, hash %08x"
           % (t.tick, v["net_step"], v["game_clock"], v["game_day"], v["sim_ticks"], v["view_mode"],
              v["speed"], " [" + " ".join(flags) + "]" if flags else "", len(t.changed), t.data_hash))
    if t.start:
        out += "; started with " + fmt_start(t.start)
    return out


def fmt_start(g):
    flags = [k for k in ("paused", "init_complete", "anim") if g[k]]
    return "view %d planet %d speed %d%s after %d frames" % (
        g["view_mode"], g["current_planet"], g["speed"], " [" + " ".join(flags) + "]" if flags else "", g["frames"])


def fmt_game_start(g):
    s = START_NAMES.get(g.kind, "kind %d" % g.kind)
    if g.kind == START_LOAD:
        s += " of slot %d (%d bytes, hash %08x)" % (g.arg, g.save_size, g.save_hash)
    return s


# ---- commands ----

def cmd_summary(args):
    """Streamed (iter_ticks): counts as it goes and keeps no tick, so a recording of
    any length takes little memory."""
    from collections import Counter
    rec = Recording(args.rec)
    n_ticks = draws = blocks = with_cmds = snaps = 0
    first = last = None
    phases, msgs, types = Counter(), Counter(), Counter()
    frames_n, frames_lo, frames_hi = 0, None, None
    sw_ticks = sw_runs = sw_bytes = n_pass = n_ss = heap_ticks = 0
    heap_last = 0
    for t in iter_ticks(rec):
        if first is None:
            first = fmt_tick(t)
        last = t
        n_ticks += 1
        draws += len(t.rng_calls)
        blocks += len(t.commands)
        with_cmds += sum(1 for c in t.commands if c.data)
        snaps += 1 if t.snapshot else 0
        phases.update(r.phase for r in t.rng_calls)
        if t.start:
            f = t.start["frames"]
            frames_n += 1
            frames_lo = f if frames_lo is None else min(frames_lo, f)
            frames_hi = f if frames_hi is None else max(frames_hi, f)
        if t.screen_writes is not None:
            sw_ticks += 1
            sw_runs += len(t.screen_writes)
            sw_bytes += sum(len(b) for _, b in t.screen_writes)
        msgs.update(i.message for i in t.inputs)
        types.update(o.type for o in t.origins)
        n_pass += len(t.passes)
        n_ss += len(t.screen_states)
        if t.heap:
            heap_ticks += 1
            heap_last = t.heap["objects"]
    h = rec.header
    print("%s" % rec.path)
    print("  exe timestamp 0x%08x, .data 0x%x-0x%x, page %d, snapshot every %d ticks"
          % (h.exe_timestamp, h.data_start, h.data_end, h.page_size, h.snapshot_every))
    print("  hooks %s, random draws %s" % ("installed" if h.flags & FLAG_HOOKED else "NOT installed",
                                          "logged" if h.flags & FLAG_RNG else "not logged"))
    for n in rec.notes:
        print("  note: %s" % n)
    for e in sorted(rec.seeds + rec.game_starts, key=lambda e: e.seq):
        if isinstance(e, Seed):
            print("  seed %d (0x%08x) before tick #%d, caller 0x%08x" % (e.seed, e.seed, e.at, e.caller))
        else:
            print("  %s before tick #%d" % (fmt_game_start(e), e.at))
    print("  %d ticks" % n_ticks)
    if n_ticks:
        print("    first: %s" % first)
        print("    last:  %s" % fmt_tick(last))
    print("  %d random draws, %d command blocks (%d with commands), %d snapshots"
          % (draws + len(rec.pending_rng), blocks + len(rec.pending_commands), with_cmds, snaps))
    if h.version >= 2:
        print("  draws by phase: " + ", ".join("%s %d" % (PHASE_NAMES[k], phases[k]) for k in sorted(phases)))
        if frames_n:
            print("  %d ticks with start values; screen frames per tick %d-%d" % (frames_n, frames_lo, frames_hi))
    if h.version >= 3:
        print("  screen writes before %d ticks: %d runs, %d bytes" % (sw_ticks, sw_runs, sw_bytes))
        print("  %d input messages%s" % (sum(msgs.values()), ": " + ", ".join(
            "%s %d" % (WM_NAMES.get(m, "0x%x" % m), n) for m, n in msgs.most_common(8)) if msgs else ""))
        print("  %d commands queued%s" % (sum(types.values()), ": " + ", ".join(
            "0x%x %d" % (k, n) for k, n in types.most_common(12)) if types else ""))
    if h.version >= 5:
        print("  %d main-loop passes, %d screen state changes, heap hashed in %d ticks (%s objects at the last)"
              % (n_pass, n_ss, heap_ticks, heap_last))
        for v in rec.saves:
            print("  save: slot %d (file slot %d) at tick %d, %d bytes, hash 0x%08x%s"
                  % (v.slot, v.file_slot, v.tick, v.size, v.hash, ", copied" if v.copied else ", NOT copied"))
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


# Simulation state that screen code writes directly, which a replay (whose screens
# do not follow the player's clicks) has to repeat: [lo, hi) addresses, each with why.
# Every entry is part of what a port's screens may write into the simulation.
# What the port's checker (setup_check) takes from the screens between ticks, as W
# lines of tick-vectors: values the screens set and the simulation step reads.
CHECKER_SCREEN_RANGES = [
    (0x8aa638, 0x8aad08, "diplomatic event records"),  # as in SCREEN_SIM_RANGES
    (0x9a3008, 0x9a3030, "battle options and console switches"),
    # g_CurrentPlanetID and g_Starmap_CurrentViewMode: the colony tick's weather roll
    # (RecalculateEmpireEconomy) skips the planet on screen while the colony view is
    # up (freegame, 2026-12-13: the port's stale planet rolled 14 rand() calls fewer
    # at tick 11,939, and the trade delivery days rolled after them came out 32, not 23)
    (0x982960, 0x982964, "the planet on screen"),
    (0x999f5c, 0x999f60, "starmap view mode"),
    # g_GameTime_Frames: +1 every screen frame (ColonyView_Tick); GrWar_UpdateEffects
    # moves the landing pods (GrWar_UpdateGroupArrival) in frames that are multiples of 5
    (0x830440, 0x830444, "screen frame counter"),
    # the formation the player picks in a space battle's formation phase (battle +0x2dd8,
    # in each of the 10 battle records g_SpaceBattleDataArray, 0x2dec bytes apart): the
    # battle screen's tick calls SpaceBattle_ApplyFormation when it differs from +0x2ddc,
    # and the redeploy moves (and splits) the player's ships (freegame, 2026-12-13: the
    # third battle, at tick 105,540, was fought in another formation than felallas1)
] + [(0xa9e6c8 + b * 0x2dec + 0x2dd8, 0xa9e6c8 + b * 0x2dec + 0x2ddc, "battle %d formation" % b) for b in range(10)]
# SpaceBattle_UpdateStatus (the battle screen's tick, every 6th frame) writes, in each
# of the 19 empire blocks (0x6c bytes from the record's start): +0x54 the empire's
# strength (SpaceBattleAI_CheckRetreat reads it), +0 the once-per-battle crew level
# mark and +0x68 whether it can still act; and +0x2de8, the once flag: when it goes to
# 0 the checker runs the port's SpaceBattle_UpdateStatus first, for the crew levels
# (on the heap). Not the rest of the blocks: the screen's battle clean-up frees the
# group lists (+4, +8) and +0x5c, which the port keeps itself.
CHECKER_SCREEN_RANGES += [(0xa9e6c8 + b * 0x2dec + e * 0x6c + lo, 0xa9e6c8 + b * 0x2dec + e * 0x6c + hi,
                           "battle %d empire %d status" % (b, e))
                          for b in range(10) for e in range(19) for lo, hi in ((0, 1), (0x54, 0x58), (0x68, 0x69))]
CHECKER_SCREEN_RANGES += [(0xa9e6c8 + b * 0x2dec + 0x2de8, 0xa9e6c8 + b * 0x2dec + 0x2de9, "battle %d once flag" % b) for b in range(10)]
# The fleet transfer window (g_Transfer_Open, its two fleets g_Transfer_SideB/A and
# g_Transfer_WithPlanet): command 0x14 (split) opens it for the player, and when the
# screen closes it, Transfer_Close deletes an empty side of the player's at once (no
# command); the checker runs that when the flag goes to 0 (freegame: the split at
# 174,266 left an empty fleet the original deleted).
# A story message read on the messages screen (MessagesUI, no command): its record's
# done and viewed bytes (+4, +5 of g_StoryMsg_ID's 0x88-byte records, 100 of them) go
# to 1, and the screen calls Story_OnMessageViewed, which runs the stories (slot12:
# story 10's message 0x65 read at tick 13,307 sets story var 0x66, so the daily pass
# picks a building, FindBuildingByType); the checker calls it when +5 goes to 1.
CHECKER_SCREEN_RANGES += [(0x9dd46c + i * 0x88, 0x9dd46e + i * 0x88, "story message %d read" % i) for i in range(100)]
# An answer picked on the messages screen (MessagesUI_ChooseAnswer, 0x4d6c5b) calls
# Story_OnMessageAnswered and then appends the answer to the record's list
# (g_StoryMsg_AnswerCount 0x9f3d28 + i * 0x54, the answers from +4); the checker calls
# it when a count goes up (slot12: story 179's mercenary fleet bought).
CHECKER_SCREEN_RANGES += [(0x9f3d28 + i * 0x54, 0x9f3d28 + (i + 1) * 0x54, "story message %d answers" % i) for i in range(100)]
# A story design (a hired ship) dismissed in the fleet panel's unit menu raises story event
# 0x19 (fleet, design) from the screen (Starmap_HandleMouse, 0x5b2f..), no command: the
# script removes the ship at once, and only an emptied fleet's deletion is a command 0x1b
# (shinari2, tick 92,659: Rafgar Grunt). The checker calls it when the event's record
# (g_StorySpecial_Type, _Data1 the fleet, _Data2 the design) is written with that type.
# The starmap's commands 0x11 and 0x12 (0x5b2028) raise their events the same way: 0x12 sends
# the giga-bomb to the planet in _Data1 (solarian4, planet 44, gone 60 days later).
CHECKER_SCREEN_RANGES += [(0xba33f8, 0xba33fc, "story event type"), (0xba4234, 0xba423c, "story event fleet and design")]
CHECKER_SCREEN_RANGES += [(0x96f4f0, 0x96f4f1, "transfer window open"), (0x99bee8, 0x99bef0, "transfer window fleets"),
                          (0x96e3bc, 0x96e3bd, "transfer window with a planet")]
# SpaceBattle_CheckEnd (0x580360) skips its turn, one in 100 steps, while the battle screen's
# camera glides (silveda2, tick 3275: the battle went on 25 ticks longer).
CHECKER_SCREEN_RANGES += [(0xabebb8, 0xabebbc, "space battle: camera glide progress")]
# g_UI_AnimInProgress: while a screen change plays, the end of a battle on the screen does not
# set the speed back (krahen1 starts in the middle of a load, where it is set).
CHECKER_SCREEN_RANGES += [(0x96e40c, 0x96e40d, "screen change animation")]


SCREEN_SIM_RANGES = [
    # g_DiplomaticEvents_*: one record per empire (0xc4 bytes) up to g_StringTable. The
    # diplomacy screen clears g_DiplomaticEventFlag_Array when the player reads the AI's
    # message; ProcessDiplomacyAI sends the player no new message while it is set.
    (0x8aa638, 0x8aad08, "diplomatic event records"),
    # g_Debug_AutoSpaceBattles .. g_Cheat_AllResearch: switches the options screen
    # (auto space/ground battles, no overrun) and console commands set, and the
    # simulation reads: StartFleetBattle auto-resolves a battle the player chose to
    # fight when g_Debug_AutoSpaceBattles is still set.
    (0x9a3008, 0x9a3030, "battle options and console switches"),
    # g_GameTime_Frames: +1 every screen frame (ColonyView_Tick), so a replay's runs
    # ahead by the extra frames it spends in screen switches; GrWar_UpdateEffects lands
    # arriving troops only in frames where it is a multiple of 5.
    (0x830440, 0x830444, "screen frame counter"),
    # g_CRT_holdrand: the C library's rand() state. Screen code calls rand() for
    # visual effects all the time, and the simulation calls it too: a ground unit
    # gets its landing height from rand() % 500 - 1650 when it is created.
    (0x71c160, 0x71c164, "C library rand() state"),
    # The colony camera (g_ColonyCam_*): the game works out the map cell a click hits
    # from it, and a right-click lands troops there. Its glides and easing advance
    # once per drawn pass, and the original drew many passes per frame, a replay few.
    (0x6aea88, 0x6aea89, "colony camera: drag armed"),
    (0x6aeae4, 0x6aeaf0, "colony camera: follow angle, last pivot"),
    (0x76080c, 0x760810, "colony camera: drag start yaw"),
    (0x77973c, 0x779740, "colony camera: glide target y"),
    (0x779744, 0x779748, "colony camera: glide target x"),
    (0x7fa9f8, 0x7fa9fc, "colony camera: glide frames left"),
    (0x808f68, 0x808f69, "colony camera: easing"),
    (0x821e0c, 0x821e10, "colony camera: drag start pitch"),
    (0x8249f4, 0x8249f8, "colony camera: ease frames"),
    (0x824a64, 0x824a68, "colony camera: zoom target"),
    (0x824be4, 0x824bec, "colony camera: drag start mouse"),
    (0x824c00, 0x824c04, "colony camera: pitch target"),
    (0x830428, 0x830429, "colony camera: gliding"),
    (0x830438, 0x830440, "colony camera: arrow and zoom keys held"),
    (0x830448, 0x83044c, "colony camera: preset"),
    (0x8304e2, 0x8304e3, "colony camera: follow"),
    (0x830528, 0x830534, "colony camera: zoom, yaw and pitch velocity"),
    (0x96df70, 0x96df74, "colony camera: zoom"),
    (0x96e324, 0x96e328, "colony camera: centre y"),
    (0x982d24, 0x982d28, "colony camera: pitch"),
    (0x98fd4c, 0x98fd50, "colony camera: centre x"),
    (0x9961ec, 0x9961f0, "colony camera: yaw"),
    # The spy screen (g_SpyUI_*): the agent carousel turns while the mouse is near its
    # left or right edge, and a click picks the spy in front. The turn is not a function
    # of the mouse messages alone, so handing the replay the clicks picked other spies
    # (slot 1 play, 2026-12-11: a release at tick 76,869 ran spy.cpp 3607's 2,000 draws
    # the original never made); without them the screen drifted and crashed in DrawText
    # at tick 101,419. So the replay keeps its state as the original had it. Object,
    # light and texture handles are left out (each run has its own).
    (0x99bf98, 0x99bf9c, "spy screen: selected spy"),
    (0x70a304, 0x70a308, "spy screen: carousel's last spy"),
    (0xad25a0, 0xad25a4, "spy screen: fire confirmation open"),
    (0xad25cc, 0xad25d0, "spy screen: order changed"),
    (0xad25e0, 0xad25e4, "spy screen: carousel centred"),
    (0xad25f8, 0xad25fc, "spy screen: carousel speed"),
    (0xad2620, 0xad2628, "spy screen: report shown, target list kind"),
    (0xad2778, 0xad2784, "spy screen: carousel angle, order parameter"),
    (0xad27c8, 0xad27cc, "spy screen: mission list open"),
    (0xad2980, 0xad2984, "spy screen: empire list open"),
    # The spy report queue (g_SpyReport_*, 51 records of 0x30, and g_SpyReport_Count):
    # the simulation adds a report at the count, the spy screen takes the first off when
    # the player answers it (ProcessSpyUIAction, element 0x21). A replay's spy screen
    # did not take them (slot 1 f5 play, 2026-12-11): the queue filled to 50 and
    # SpyUI_DrawInfo drew a report's target name out of g_SpyLevelNames_Minus1 with a
    # NULL entry, crashing in DrawText at tick 78,977.
    (0x96e8f8, 0x96f288, "spy report queue"),
    (0x992cc4, 0x992cc8, "spy report count"),
]


# Keys and clicks that change pause or speed: 1 2 3 (speeds), space (pause), and
# clicks on the speed buttons.
WM_KEYDOWN, WM_LBUTTONUP = 0x100, 0x202
SPEED_KEYS = (0x20, 0x31, 0x32, 0x33)


def ui_change_frame(prev_start, t):
    """The screen frame (1 = the first after the previous tick) in which the player's
    key or click changed pause or speed to tick t's values, or RPL_NO_UI_FRAME when they
    did not change or no key or click explains it (the game changed them itself). An
    input read after `frames` frames is handled in the next one."""
    st = t.start
    if not st or not prev_start or (st["paused"], st["speed"]) == (prev_start["paused"], prev_start["speed"]):
        return RPL_NO_UI_FRAME
    keys = [i for i in t.inputs if i.message == WM_KEYDOWN and i.wparam in SPEED_KEYS]
    # a click the replay hands over changes them itself
    clicks = [i for i in t.inputs if i.message == WM_LBUTTONUP] if not injected_inputs(t) else []
    cause = keys or clicks
    return min(cause[-1].frames + 1, st["frames"]) if cause else RPL_NO_UI_FRAME


# Mouse messages a replay hands to the game at the recorded frame (RplInput in
# recorder/replay.h), on the screens where clicks change simulation state without a
# command. Colony screen (view 3): in single player, invading troops wait in orbit
# until the player right-clicks the map, and land at the clicked cell
# (Colony_GetObjectIDAtMousePosition -> UpdatePlanetViewPosition); the game works the
# cell out from the mouse and the camera, so it gets every mouse message there.
WM_MOUSEFIRST, WM_MOUSELAST = 0x200, 0x20e
# With each screen: the frames the original's main loop ran in a pass there (it
# drew once a pass), which is how long after reading a message the screen saw it.
# Colony screen: 1 (troops landed after 1 frame). Space battle: 2 (of 13 set-up
# clicks, each one read after 2 frames or fewer took effect before the next tick,
# each one read after 3 or more after it).
INJECT_MOUSE_VIEWS = {
    3: (1, "colony screen: right-click lands waiting troops"),
    # the paused set-up's side panel buttons change the battle without a command
    11: (2, "space battle: set-up panel"),
    # a story message's answer (MessagesUI_ChooseAnswer) goes straight to the story
    # scripts (g_StoryTrig_MessageAnswered), no command: accepting a mission adds its
    # end actions (slot 12 play, 2026-12-12: the replay opened and closed the messages
    # and missed story 6's and 10's missions, first seen as a draw at tick 18,784)
    10: (1, "messages screen: story message answers"),
}


# A pass whose clock read came at most this many ms before the tick's ran the tick
# too: the game reads the clock once a pass, and passes came every ~16.7 ms (the
# gaps between a message and the next tick start cluster at 0-3, 16-20 and 32-36 ms).
SAME_PASS_MS = 8
RPL_PASS_WITH_TICK = 0xFF
# Messages read at most this many ms apart, with no frame between them, came out of
# one message loop (one pass): passes came every ~16.7 ms. Slot 1 play, tick 152,330: a
# set-up click at 563 ms and a mouse move at 564 ms, both before the pass that also ran
# the tick; the replay took them in two passes, and the screen acted on the click in
# the first, before the tick instead of after it.
SAME_LOOP_MS = 2


def input_pass_frames(t, i):
    """RplInput.pass_frames for message i, handed over before tick t: the screen's
    frames a pass, or RPL_PASS_WITH_TICK when the pass that took it also ran the
    tick (the original's screens saw the click after the tick: a move order the player
    gave 2 ms before slot 2's tick 87,020 went out after it)."""
    if t.start["ms"] - i.ms <= SAME_PASS_MS:
        return RPL_PASS_WITH_TICK
    return INJECT_MOUSE_VIEWS[t.start["view_mode"]][0]


VIEW_COLONY = 3
# g_Colony_MouseCellX, g_Colony_MouseCellY: the colony map cell under the mouse
COLONY_MOUSE_CELL = ((0x6aea98, "<i"), (0x6aea9c, "<i"))


LANDING_NOTE = re.compile(r"colony (?:right-)?click lands (?:troops|a unit): planet \d+ cell (\d+),(\d+) .* in tick (\d+)(?:.* scene point (-?\d+),(-?\d+))?(?:.* rand ([0-9a-f]{8}))?")


LANDING_LINE = re.compile(r"colony (?:right-)?click lands (troops|a unit): planet (\d+) cell (\d+),(\d+) empire (\d+)"
                          r"(?: \((waiting units|all units)\))?(?: in tick \d+ after (\d+) frames)?")


def landing_cells(rec):
    """{tick record: (x, y, rand or None, (point x, y) or None)}: the cell, rand() state
    and scene point each landing used
    (rand from format 4 on), from the recorder's landing
    notes. The landing in tick N follows the messages of record N + 1. The cell under
    the mouse that screens keep (COLONY_MOUSE_CELL) is only updated by a drawn frame:
    a click right after a screen switch lands where the game picks from the mouse,
    not there (slot 1 f5 play, 2026-12-11: planet 92 at tick 124,950 landed on 111,101
    with g_Colony_MouseCell still 109,96)."""
    out = {}
    for n in rec.notes:
        m = LANDING_NOTE.search(n)
        if m:
            point = (int(m.group(4)) - 100000, int(m.group(5)) - 100000) if m.group(4) else None
            out[int(m.group(3)) + 1] = (int(m.group(1)), int(m.group(2)),
                                        int(m.group(6), 16) if m.group(6) else None, point)
    return out


class ScreenValues:
    """Values screen code keeps in .data, followed through the recording's screen writes:
    after update(t), what they were at tick t's start."""

    def __init__(self, rec, fields):
        self.data_start = rec.header.data_start
        self.fields = fields
        self.values = [-1] * len(fields)

    def update(self, t):
        for off, b in t.screen_writes or ():
            lo = self.data_start + off
            for k, (addr, fmt) in enumerate(self.fields):
                n = struct.calcsize(fmt)
                if lo <= addr and addr + n <= lo + len(b):
                    self.values[k] = struct.unpack_from(fmt, b, addr - lo)[0]

    def get(self):
        return tuple(self.values)


def injected_inputs(t):
    """The recorded messages of tick record t that a replay hands to the game: the
    mouse while the screen before the tick was one of INJECT_MOUSE_VIEWS."""
    if not t.start or t.start.get("view_mode") not in INJECT_MOUSE_VIEWS:
        return []
    return [i for i in t.inputs if WM_MOUSEFIRST <= i.message <= WM_MOUSELAST][:255]


BUTTON_PRESS = {0x201: 0x202, 0x204: 0x205, 0x207: 0x208}  # down -> up
BUTTON_RELEASE = {v: k for k, v in BUTTON_PRESS.items()}


def carry_presses(pressed, t, inputs):
    """A button pressed on a screen whose mouse the replay does not hand over and
    released on one it does: the game takes the release as the end of a click only
    after the press, so the press goes in just before the release. pressed holds the
    presses not released yet, across ticks. (slot 1 f5 play, 2026-12-11: a right press
    on planet 92 on the starmap opened its colony screen at tick 124,950, and the
    release there landed the waiting troops; the replay handed over only the release,
    landed nothing, and the next right-click 21 ticks later landed them elsewhere.)"""
    if not inputs:
        for i in t.inputs:
            if i.message in BUTTON_PRESS:
                pressed[i.message] = i
            elif i.message in BUTTON_RELEASE:
                pressed.pop(BUTTON_RELEASE[i.message], None)
        return inputs
    out = []
    for i in inputs:
        if i.message in BUTTON_PRESS:
            pressed.pop(i.message, None)
        elif i.message in BUTTON_RELEASE and BUTTON_RELEASE[i.message] in pressed:
            down = pressed.pop(BUTTON_RELEASE[i.message])
            # in a pass of its own before the release's (not same_pass): the game takes
            # a press and release in one pass as no click edge, and handled the release
            # a frame later than the original, whose press came passes before
            out.append(dataclasses.replace(down, frames=i.frames, ms=i.ms - 10))
        out.append(i)
    return out[:255]


# Option switches the player can set in the menus before loading a game: no tick runs
# there, so the recorder logs no screen write, and the save does not hold them. The
# script sets them before its first tick to what the recording's first snapshot has.
# (slot 1 play, 2026-12-11: auto ground battles off and no ground overrun on, set
# before the load; the replay kept the defaults and auto-resolved a ground battle at
# tick 122,132 that the original left to the player.)
START_OPTION_RANGES = [
    (0x9a3008, 0x9a3030, "battle options and console switches"),
]


# Screen state the script sets to its recorded value at every tick on its screen, not
# only when the recording wrote it: a replay's screen can change it where the original
# never did, and then there is no recorded write to carry. (addr, struct format, view,
# why.)
HELD_SCREEN_STATE = [
    # g_ColonyUI_InfoPanelOpen: the colony screen's full-screen info panel. A left
    # release over the info button opens it; while it is open the map takes no click.
    # Slot 1 play, 2026-12-11: the player entered planet 29 with a click at tick 124,868
    # that the original's colony screen never saw, as its screen switch was still going
    # on; the replay's switch was done, so the release opened the panel, and the
    # right-click at tick 125,010 that landed the waiting troops hit the panel instead.
    (0x808ef2, "<B", 3, "colony screen: info panel open"),
]


def held_state_writes(held, t):
    """(addr, bytes) setting HELD_SCREEN_STATE on tick t's screen to the recorded values
    (held: a ScreenValues over those fields, updated to t)."""
    view = t.start["view_mode"] if t.start else None
    return [(addr, struct.pack(fmt, v)) for (addr, fmt, v_mode, _), v in zip(HELD_SCREEN_STATE, held.get())
            if v_mode == view and v >= 0]


def start_option_writes(rec, window):
    """(addr, bytes) for START_OPTION_RANGES from the first snapshot in the window."""
    first = next((t for t in window if t.snapshot), None)
    if first is None:
        return []
    start, snap = read_snapshot(rec, first)
    return [(lo, snap[lo - start:hi - start]) for lo, hi, _ in START_OPTION_RANGES
            if start <= lo and hi <= start + len(snap)]


def screen_sim_writes(rec, t, ranges=None):
    """(addr, bytes) of the screen writes recorded before tick t that land in the
    simulation ranges, clipped to them."""
    out = []
    for off, b in t.screen_writes or []:
        lo = rec.header.data_start + off
        for r_lo, r_hi, _ in (SCREEN_SIM_RANGES if ranges is None else ranges):
            a, z = max(lo, r_lo), min(lo + len(b), r_hi)
            if a < z:
                out.append((a, b[a - lo:z - lo]))
    return out


# Ticks a stream's state stays carried after the original's screens last drew from it:
# the replay's screens can draw from it a frame longer or shorter (slot 1 f5 play,
# 2026-12-11: troop arrival animation, GrWar_UpdateGroupArrival, 7 draws on stream 0 a
# frame; the original's ended a tick before the replay's, no state was carried for that
# tick, and the simulation's next draws at tick 125,103 started 7 draws off).
STREAM_CARRY_TICKS = 50


def screen_stream_states(t, recent=None):
    """(stream, state) for each random stream that screen code (draws outside a tick
    or step) drew from before tick t, or in the STREAM_CARRY_TICKS before it (recent:
    {stream: ticks left}, kept by the caller across ticks): the state the tick started
    with. A tick's record holds the draws since the previous step began, so screen
    draws come before this tick's own (phase TICK); the state at its start is the
    state before its first own draw on the stream, or else the state recorded when
    its step began."""
    screen = {r.stream for r in t.rng_calls
              if r.phase in (PHASE_OTHER, PHASE_FRAME) and r.stream != VISUAL_STREAM}
    if recent is not None:
        for s in list(recent):
            recent[s] -= 1
            if recent[s] <= 0:
                del recent[s]
        carried = screen | set(recent)
        for s in screen:
            recent[s] = STREAM_CARRY_TICKS
    else:
        carried = screen
    out = []
    for s in sorted(carried):
        first = next((r for r in t.rng_calls if r.stream == s and r.phase == PHASE_TICK), None)
        out.append((s, first.state_before if first else t.rng_streams[s]))
    return out


def unexplained_streams(prev, t, forced):
    """(stream, state) for streams that changed between two tick records without a
    draw on them in between: something set them (a replay forcing them, a load). The
    recording's tick started with the new state, so the replay's is set to it."""
    if prev is None:
        return []
    drawn = {r.stream for r in t.rng_calls}
    have = {k for k, _ in forced}
    return [(k, t.rng_streams[k]) for k in range(min(len(prev.rng_streams), len(t.rng_streams)))
            if k not in drawn and k not in have and k != VISUAL_STREAM
            and prev.rng_streams[k] != t.rng_streams[k]]


def fnv1a(data, h=2166136261):
    """The recorder's byte hash (rec_hash_bytes)."""
    for b in data:
        h = ((h ^ b) * 16777619) & 0xffffffff
    return h


def build_script(rec, start_index=0, ranges=None, from_save=None):
    """Replay script bytes for the run of ticks from a game start (see recorder/replay.h).
    from_save = (tick, save file, slot): instead, from a save the recording wrote in
    tick `tick` (an autosave copy), loaded from `slot`; the script begins with the
    next tick, which also gets every random stream, rand() and the frame counter as
    the recording had them (a save does not hold the last two)."""
    starts = start_points(rec)
    if not starts:
        raise FormatError("%s: no game start to replay from" % rec.path)
    if from_save is not None:
        save_tick, save_path, slot = from_save
        with open(save_path, "rb") as f:
            data = f.read()
        at = next(k for k, t in enumerate(rec.ticks) if t.tick == save_tick + 1)
        g = GameStart(at, START_LOAD, 0, slot, len(data), fnv1a(data), 1 << 30)
        later = [x for x in starts if x.at > at]
        end = later[0].at if later else len(rec.ticks)
    else:
        if start_index >= len(starts):
            raise FormatError("%s has only %d game starts" % (rec.path, len(starts)))
        g = starts[start_index]
        end = starts[start_index + 1].at if start_index + 1 < len(starts) else len(rec.ticks)
    if g.kind == START_MULTI:
        raise FormatError("network games cannot be replayed yet")
    window = rec.ticks[g.at:end]
    seed = [e for e in rec.seeds if e.seq < g.seq]
    has_seed = int(g.kind == START_SINGLE and bool(seed))
    out = [RPL_HEADER.pack(RPL_MAGIC, RPL_VERSION, g.kind, g.arg, g.save_size, g.save_hash,
                           has_seed, seed[-1].seed if has_seed else 0, len(window))]
    prev_start = rec.ticks[g.at - 1].start if g.at > 0 else None
    cell = ScreenValues(rec, COLONY_MOUSE_CELL)
    landed = landing_cells(rec)
    held = ScreenValues(rec, [(addr, fmt) for addr, fmt, _, _ in HELD_SCREEN_STATE])
    first = next((t for t in window if t.snapshot), None)
    if first is not None:
        start, snap = read_snapshot(rec, first)
        held.values = [struct.unpack_from(fmt, snap, addr - start)[0]
                       if start <= addr and addr + struct.calcsize(fmt) <= start + len(snap) else -1
                       for addr, fmt, _, _ in HELD_SCREEN_STATE]
    frame_counter = ScreenValues(rec, [(0x830440, "<I")])  # g_GameTime_Frames
    for t in rec.ticks[:g.at]:
        cell.update(t)
        if from_save is not None:
            frame_counter.update(t)
    passes = recorded_passes(rec)
    pass_of = input_passes(rec)
    held_presses = {}
    recent_streams = {}
    held_file = open(rec.path, "rb")
    prev_tick = rec.ticks[g.at - 1] if g.at > 0 else None
    for t in window:
        cell.update(t)
        held.update(t)
        cx, cy = cell.get() if t.start and t.start["view_mode"] == VIEW_COLONY else (-1, -1)
        cx, cy, land_rand, land_point = landed.get(t.tick, (cx, cy, None, None))
        senders = [c for c in t.commands if c.data]
        if len(senders) > 1:
            raise FormatError("tick %d has commands from %d machines" % (t.tick, len(senders)))
        data = senders[0].data if senders else b""
        st = t.start
        streams = getattr(t, "script_streams", None)
        if streams is None:  # a fully loaded recording: its draws are still there
            streams = screen_stream_states(t, recent_streams)
            streams = streams + unexplained_streams(prev_tick, t, streams)
        prev_tick = t
        writes = screen_sim_writes(rec, t, ranges)
        writes = held_state_writes(held, t) + writes
        if t is window[0]:
            writes = start_option_writes(rec, window) + writes
            if from_save is not None:
                frame_counter.update(t)
                have = dict(streams)
                # rng_streams is the state at the step after a tick's draws: the
                # tick before's is this tick's start, unless screens drew (have)
                before = rec.ticks[g.at - 1].rng_streams
                streams = [(k, have.get(k, before[k])) for k in range(len(before)) if k != VISUAL_STREAM]
                if t.frame_rand:
                    writes = [(0x71c160, struct.pack("<I", t.frame_rand[2]))] + writes
                fc = frame_counter.get()[0]
                if fc >= 0:
                    writes = [(0x830440, struct.pack("<I", fc))] + writes
        ui_frame = ui_change_frame(prev_start, t)
        inputs = carry_presses(held_presses, t, injected_inputs(t))
        frame_rands = list(t.frame_rand[0][:255]) if t.frame_rand else []
        held_state = [h for h in t.held if h[4] <= 0xffff]
        group = tick_passes(passes, t)
        prev_start = t.start or prev_start
        out.append(RPL_TICK.pack(1 if st else 0, st["paused"] if st else 0, st["init_complete"] if st else 0,
                                 st["anim"] if st else 0, st["view_mode"] if st else 0,
                                 st["current_planet"] if st else 0, st["speed"] if st else 0, len(data),
                                 min(st["frames"], 0xffff) if st else 0, len(streams), len(writes), ui_frame,
                                 len(inputs), len(frame_rands), len(held_state) + bool(held_state), len(group),
                                 (st.get("ms") or 0) & 0xffffffff if st else 0))
        out.append(data)
        out.extend(RPL_STREAM.pack(s, v) for s, v in streams)
        for a, b in writes:
            out.append(RPL_WRITE.pack(a, len(b)) + b)
        for k, i in enumerate(inputs):
            prev = inputs[k - 1] if k else None
            if prev is not None and id(prev) in pass_of and id(i) in pass_of:
                same_pass = int(pass_of[id(prev)] == pass_of[id(i)])  # the recorded pass took both
            else:
                same_pass = int(prev is not None and prev.frames == i.frames and i.ms - prev.ms <= SAME_LOOP_MS)
            # the rand() a landing used goes with the button messages of its record
            button = i.message in (0x201, 0x202, 0x204, 0x205)
            lands = land_rand is not None and button
            pt = land_point if button and land_point else None
            out.append(RPL_INPUT.pack(min(i.frames, 0xffff), i.message, i.wparam, i.lparam, input_pass_frames(t, i),
                                      cx, cy, same_pass, int(lands), land_rand if lands else 0,
                                      int(pt is not None), pt[0] if pt else 0, pt[1] if pt else 0))
        out.extend(struct.pack("<I", v) for v in frame_rands)
        out.extend(RPL_PASS.pack(min(p.frames, 255), min(p.ticks, 255), min(p.inputs, 255), pass_ms(p, st))
                   for p in group)
        # ground state the tick left (format 7), and every stream at that point
        for kind, planet, index, off, n in held_state:
            held_file.seek(off)
            out.append(RPL_HELD.pack(kind, planet, index, n) + held_file.read(n))
        if held_state:
            out.append(RPL_HELD.pack(HELD_STREAMS, 0, 0, 4 * RNG_STREAMS) + struct.pack("<21I", *t.rng_streams))
    held_file.close()
    # Every ground object allocated from the game start on, with its bytes as allocated
    # (format 6): the replayer puts them into its own objects (replay_new_object).
    base = window[0].tick - 1 if window else 0
    objs = [o for t in window for o in t.new_objects]
    out.append(struct.pack("<I", len(objs)))
    with open(rec.path, "rb") as f:
        for tick, site, _phase, off, n, rand_state in objs:
            f.seek(off)
            out.append(RPL_NEW_OBJECT.pack(max(tick - base, 0), site, n, rand_state) + f.read(n))
    # and what every read past the end of a list gave (format 8)
    reads = [g for t in window for g in t.stray_reads]
    out.append(struct.pack("<I", len(reads)))
    out.extend(STRAY_READ.pack(max(tick - base, 0), site, ok, index, x, y) for tick, site, ok, index, x, y in reads)
    return b"".join(out), g, window


def recorded_passes(rec):
    """Main-loop passes by the tick they lead up to (format 5): a pass that starts
    after tick T-1 ran its frames, then tick T if it ran one."""
    groups = {}
    for t in rec.ticks:
        for p in t.passes:
            groups.setdefault(p.tick + 1, []).append(p)
    return groups


def input_passes(rec):
    """id(input) -> the number of the main-loop pass that took it: each pass record
    counts the messages taken just before it (RecPass.inputs), in the order they were
    read. Empty for recordings whose passes count none (older formats); then the
    script guesses from frame and clock time which messages came in one pass."""
    queue, out, n = collections.deque(), {}, 0
    for t in rec.ticks:
        queue.extend(t.inputs)
        for p in t.passes:
            n += 1
            for _ in range(p.inputs):
                if queue:
                    out[id(queue.popleft())] = n
    return out


def pass_ms(p, start):
    """A recorded pass's clock as an offset from its tick's start clock (RplPass.ms);
    RPL_PASS_NO_MS when either is missing or it does not fit."""
    if not start or not start.get("ms"):
        return RPL_PASS_NO_MS
    d = (p.ms - start["ms"]) & 0xffffffff
    d = d - (1 << 32) if d >= 1 << 31 else d
    return d if -32767 <= d <= 32767 else RPL_PASS_NO_MS


def tick_passes(groups, t):
    """RplPass entries for tick t (version 14): the recording's passes from the one
    after tick t-1's to the one that ran t. Only a whole group is given (it ends in the
    pass that ran the tick, and its frames are the tick's recorded frames); otherwise
    none, and the replayer paces the tick as before."""
    group = groups.get(t.tick, [])
    if not group or not t.start or group[-1].ticks < 1 or any(p.ticks for p in group[:-1]):
        return []
    if sum(p.frames for p in group) != t.start["frames"] or len(group) > 0xffff:
        return []
    return group


def cmd_script(args):
    rec = load_for_script(args.rec, args.to_tick)
    if rec.header.version < 2:
        print("note: a version 1 recording has no tick start values; only seed and commands are replayed")
    from_save = None
    if args.from_save is not None:
        save = next((v for v in rec.saves if v.tick == args.from_save), None)
        if save is None:
            raise SystemExit("no save written in tick %d" % args.from_save)
        path = os.path.join(os.path.splitext(rec.path)[0] + "-saves", "t%d-slot%d.sav" % (save.tick, save.slot))
        from_save = (args.from_save, path, args.slot)
        print("copy %s to the game's saves\\save%d.sav first" % (path, args.slot))
    data, g, window = build_script(rec, args.start, from_save=from_save)
    with open(args.output, "wb") as f:
        f.write(data)
    n_cmd = sum(1 for t in window if any(c.data for c in t.commands))
    print("%s: %d ticks from a %s, %d with commands, %d bytes"
          % (args.output, len(window), fmt_game_start(g), n_cmd, len(data)))
    if g.kind == START_LOAD:
        print("replay it with:  IG2_REPLAY=%s tools/run.sh game load%d" % (args.output, g.arg))
    else:
        print("replay it with:  IG2_REPLAY=%s tools/run.sh   (then start a game with the same settings)"
              % args.output)
    return 0


def cmd_dump(args):
    rec = load(args.rec)
    exe = Exe(args.exe) if args.exe else None
    names = Names(args.names) if args.names else None
    lo, hi = args.from_tick, args.to_tick
    for t in rec.ticks:
        if t.tick < lo or (hi is not None and t.tick > hi):
            continue
        if args.screen or args.all:
            if t.screen_writes:
                print("  " + fmt_screen_writes(t.screen_writes, names, rec.header.data_start))
        if args.input or args.all:
            for i in t.inputs:
                print("  " + fmt_input(i))
        if args.commands or args.all:
            for o in t.origins:
                print("  " + fmt_origin(o, names))
            for c in t.commands:
                print("  commands: " + fmt_commands(c))
        if args.rng or args.all:
            for r in t.rng_calls:
                print("  rng: " + fmt_rng(r, exe, names))
        print(fmt_tick(t))
    return 0


def start_points(rec):
    """Game starts that begin a run of ticks: a load and the single-player start it
    triggers count once (the load)."""
    out = []
    for g in rec.game_starts:
        if out and out[-1].at == g.at:
            if g.kind == START_LOAD:
                out[-1] = g
            continue
        out.append(g)
    return out


def tick_window(rec, start_index):
    starts = start_points(rec)
    if not starts:
        return rec.ticks
    if start_index >= len(starts):
        raise SystemExit("%s has only %d game starts" % (rec.path, len(starts)))
    return rec.ticks[starts[start_index].at:]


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


def sim_draws(draws):
    """The draws the simulation itself makes (in a tick or step), scenery aside: what a
    replay must repeat. Screen code's draws are not repeated by a replay; the stream
    states they leave are (see screen_stream_states)."""
    return [r for r in draws if r.phase in (PHASE_TICK, PHASE_STEP) and r.stream != VISUAL_STREAM]


def window_stream(rec, start_index, pages, counts, from_tick=None):
    """Streams rec's ticks from game start start_index on (see tick_window), or from
    tick record from_tick on, keeping the page hashes of the ticks before it in pages;
    counts[0] counts the ticks yielded."""
    for i, t in enumerate(iter_ticks(rec)):
        if from_tick is not None:
            if t.tick < from_tick:
                pages.update(t.changed)
                continue
            counts[0] += 1
            yield t
            continue
        starts = start_points(rec)
        if starts and (start_index >= len(starts) or i < starts[start_index].at):
            pages.update(t.changed)
            continue
        counts[0] += 1
        yield t
    if start_points(rec) and start_index >= len(start_points(rec)):
        raise SystemExit("%s has only %d game starts" % (rec.path, len(start_points(rec))))


def save_bytes(data):
    """A save's own bytes: the game does not truncate the file it writes over, so a
    shorter save leaves the end of an earlier one behind. Version 0x6a saves end after
    the compressed data (size at offset 72, data from 80)."""
    if len(data) >= 80 and struct.unpack_from("<I", data, 40)[0] == 0x6a:
        end = 80 + struct.unpack_from("<I", data, 72)[0]
        if end <= len(data):
            return data[:end]
    return data


def save_data(data):
    """A save's uncompressed data (zlib from offset 80), or None."""
    try:
        return zlib.decompress(data[80:])
    except zlib.error:
        return None


def save_copy(rec, save):
    """The recorder's copy of a save, beside the recording (NAME-saves), or None."""
    path = os.path.join(os.path.splitext(rec.path)[0] + "-saves", "t%d-slot%d.sav" % (save.tick, save.slot))
    try:
        with open(path, "rb") as f:
            return save_bytes(f.read())
    except OSError:
        return None


def heap_difference(ha, hb):
    """The first heap object whose hash differs between two ticks' heap records."""
    a = {(k, o, i): h for k, o, i, h in ha["items"]}
    b = {(k, o, i): h for k, o, i, h in hb["items"]}
    for key in sorted(set(a) | set(b)):
        if a.get(key) != b.get(key):
            k, o, i = key
            what = "fleet %d" % i if k == HEAP_FLEET else "planet %d object %d" % (o, i)
            return "%s (%s of %d objects)" % (what, "hash", ha["objects"] or 0)
    return "totals 0x%08x vs 0x%08x over %s and %s objects" % (ha["total"] or 0, hb["total"] or 0,
                                                              ha["objects"], hb["objects"])


def held_bytes(f, kind, off, n):
    f.seek(off)
    b = bytearray(f.read(n))
    if kind == HELD_OBJECT:
        for o in HELD_POINTER_OFFSETS:
            b[o:o + 4] = bytes(4)
    elif kind == HELD_PLANET:  # only what a replay puts back (recorder/replay.c)
        for i in range(0, len(b) - 3, 4):
            off = 0x18c + i
            v = struct.unpack_from("<I", b, i)[0]
            if off != 0x190 and off < 0x334 or 0x100000 <= v < 0x30000000:
                b[i:i + 4] = bytes(4)
    return bytes(b)


# A ground object's orientation matrices: +0x1c (smoothed), +0x40 (terrain fit) and
# +0x64 (turret), nine floats each. A reference and its replays differ in their last
# bits from tick 2,718 of the slot 6 run: drawing rebuilds +0x40 once per frame
# (docs/records-and-replays.md, "Unit matrices"); a 64-bit port
# using SSE instead of the x87's 80-bit intermediates will too. `held` lets them
# differ by --ulps units in the last place of 1.0 and compares everything else exactly.
HELD_MATRICES = (0x1c, 0x88)  # [from, to) object offsets


def float_ulps(a, b):
    """How far apart two float bit patterns are, in units in the last place of 1.0
    (2**-23): the matrices hold values up to 1, so an element near zero is judged by
    the matrix's scale, not its own (inf for NaN or infinity)."""
    x, y = struct.unpack("<f", struct.pack("<I", a))[0], struct.unpack("<f", struct.pack("<I", b))[0]
    if x != x or y != y or abs(x) == float("inf") or abs(y) == float("inf"):
        return float("inf") if a != b else 0
    return abs(x - y) * 2.0 ** 23


def held_same(kind, want, got, ulps):
    """0: equal; 1: only matrix floats differ, within ulps; 2: different."""
    if want == got:
        return 0
    if kind != HELD_OBJECT or not ulps or want is None or got is None or len(want) != len(got):
        return 2
    lo, hi = HELD_MATRICES
    for off in range(0, len(want) - 3, 4):
        x, y = struct.unpack_from("<I", want, off)[0], struct.unpack_from("<I", got, off)[0]
        if x != y and not (lo <= off < hi and float_ulps(x, y) <= ulps):
            return 2
    return 1


def cmd_rng_vectors(args):
    """Every random draw of a recording, in order, as text for the port's rng_check:
    `S seed` (InitRandomTable), `L` (a save was loaded: the streams come from it),
    `D kind stream lo hi state_before tick phase` (one draw, before it stepped the
    stream). Streamed: any recording length."""
    ticks = draws = 0
    with open(args.output, "w") as out:
        for rtype, _offset, p in iter_records(args.rec):
            if rtype == REC_SEED:
                seed, _caller = SEED.unpack(p)
                out.write("S %d\n" % seed)
            elif rtype == REC_GAME_START:
                kind = GAME_START.unpack_from(p)[0]
                if kind == 3:  # START_LOAD
                    out.write("L\n")
            elif rtype == REC_RNG:
                r = Rng(*RNG.unpack(p))
                out.write("D %d %d %d %d %08x %d %d\n" % (r.kind, r.stream, r.lo, r.hi, r.state_before, ticks, r.phase))
                draws += 1
            elif rtype == REC_TICK:
                ticks += 1
                if args.ticks and ticks >= args.ticks:
                    break
    print("%s: %d draws in %d ticks" % (args.output, draws, ticks))


def unit_height_line(p, planet, index, known):
    """`planet slot x y z speed` (the floats' bytes as hex) of a held ground group (not a
    mine) whose +0x1d4/+0x1d8/+0x1dc or +0x150 changed since the last line for its slot.
    Placing a group also sets +0x150, the speed on the slope it stands on. The
    colony screen places the groups it shows (InitializeColony3DScene,
    UpdateGroundWarObjects: the height under the scene's terrain, not the
    simulation's), and shots aim at that height; the checker takes the height where
    its group stands at the same x, y."""
    o = HELD.size
    if struct.unpack_from("<I", p, o + 0x188)[0] & 0x20000:
        return None
    xyz = p[o + 0x1d4:o + 0x1e0] + p[o + 0x150:o + 0x154]
    if known.get((planet, index)) == xyz:
        return None
    known[(planet, index)] = xyz
    return "%d %d %s %s %s %s\n" % (planet, index, xyz[0:4].hex(), xyz[4:8].hex(), xyz[8:12].hex(), xyz[12:16].hex())


def cmd_unit_heights(args):
    """The U lines of tick-vectors alone, with their tick (`U tick planet slot x y z`),
    for setup_check's IG2_UNITS: vectors made before them need no regeneration.
    Streamed."""
    ticks = lines = 0
    known = {}
    with open(args.output, "w") as out:
        for rtype, offset, p in iter_records(args.rec):
            if rtype == REC_TICK:
                ticks += 1
            elif rtype == REC_HELD and ticks:
                tick, kind, _res, planet, index, size = HELD.unpack_from(p)
                if kind == 1 and size >= 0x1e0:
                    line = unit_height_line(p, planet, index, known)
                    if line:
                        out.write("U %d %s" % (ticks, line))
                        lines += 1
    print("%s: %d lines in %d ticks" % (args.output, lines, ticks))


def cmd_pages(args):
    """The .data page hashes (FNV-1a over 32-bit words) of an address range, as `G tick
    address hash` at each tick that changed one, for setup_check's IG2_PAGES. Streamed."""
    lo, hi = (int(x, 16) for x in args.range.split(":"))
    lines = 0
    rec = Recording(args.rec)
    with open(args.output, "w") as out:
        for t in iter_ticks(rec):
            for page, h in t.changed:
                a = rec.header.data_start + page * rec.header.page_size
                if lo <= a < hi:
                    out.write("G %d %x %08x\n" % (t.tick, a, h))
                    lines += 1
    print("%s: %d lines" % (args.output, lines))


def cmd_tick_vectors(args):
    """The simulation ticks of a recording, as text for the port's tick_check. Per
    tick, in recording order: `D phase kind stream lo hi state caller line` for each
    draw (state before the draw; phase 1 = screen frame, 2 = the simulation step,
    3 = the commands step after it, 0 = other), then `T tick clock day view speed
    paused sim_ticks streams...` (the tick record: values and the 21 streams after
    the simulation step). `C state f..`: the C runtime's rand() state at the tick's
    start (the screen frames call rand()), then at the start of each screen frame since
    the last tick start (up to 64: the first is the state the last step left). Snapshots after the first tick go to OUTPUT.snap<tick>
    (`N tick` lines name them), up to --snapshots, from tick --snapshots-from on, at
    ticks that are multiples of --snapshots-every; their fleet records (the heap
    copies, recorder format 5+) to OUTPUT.fleets<tick> as slot (uint32) + 0x80 bytes.
    `F slot tick`: a save written (after the T line of the tick it follows).
    `P step sender hex`: commands that arrived for a step (the player's actions,
    REC_COMMANDS with data). `W addr hex`: the screens' writes between ticks to what
    the simulation reads (CHECKER_SCREEN_RANGES). `U planet slot x y z`: where the
    colony screen put a ground group (the floats' bytes), before the T line it is for. Streamed: any recording length."""
    ticks = draws = snaps = pre_snaps = 0
    fleet_file = None  # the snapshot's fleet records (REC_HEAP_COPY): OUTPUT.fleets<tick>
    data_start = 0  # from the header record
    pending_t = None  # the last T line, written after the tick's held records
    z_known = {}  # planet -> slot -> the building height bytes last written
    mine_known = {}  # (planet, slot) -> (x, y, the mine height bytes) last written
    unit_known = {}  # (planet, slot) -> the group's x, y, z bytes last written (U lines)
    ranges = sorted(CHECKER_SCREEN_RANGES)  # none overlap
    range_ends = [r[1] for r in ranges]
    with open(args.output, "w") as out:
        for rtype, offset, p in iter_records(args.rec):
            if pending_t is not None and rtype != REC_HELD:
                out.write(pending_t)
                pending_t = None
            if rtype == REC_HEADER:
                data_start = Header(*HEADER.unpack(p)[1:]).data_start
            elif rtype == REC_HELD:
                # `Z planet slot hex`: a building's height (+0x14 of its record), which
                # only the colony screen writes (InitializeColony3DScene and
                # ColonyView_AddBuilding: GetTerrainHeight under the building's model)
                # and shots aim at. From the held building tables (recorder format 7),
                # written after the tick's record: put before its T line, so the
                # checker has them for the step, as the screen did.
                tick, kind, _res, planet, index, size = HELD.unpack_from(p)
                if kind == 1 and ticks and size >= 0x1e0:
                    # `G planet slot x y hex`: a mine's height (+0x1dc), which only the
                    # colony screen writes (UpdateGroundWarObjects: GetTerrainHeight under
                    # the mine's model); shots aim at it. With the mine's cell, as the
                    # slot may be another group's until the mine is laid.
                    o = HELD.size
                    if struct.unpack_from("<I", p, o + 0x188)[0] & 0x20000:
                        cx, cy = struct.unpack_from("<2i", p, o + 0x1a0)
                        z = p[o + 0x1dc:o + 0x1e0]
                        if mine_known.get((planet, index)) != (cx, cy, z):
                            mine_known[(planet, index)] = (cx, cy, z)
                            out.write("G %d %d %d %d %s\n" % (planet, index, cx, cy, z.hex()))
                if kind == 1 and ticks and size >= 0x1e0:
                    line = unit_height_line(p, planet, index, unit_known)
                    if line:
                        out.write("U " + line)
                if kind == 4 and ticks:
                    known = z_known.setdefault(planet, {})
                    for slot in range(size // 0x20):
                        z = p[HELD.size + slot * 0x20 + 0x14:HELD.size + slot * 0x20 + 0x18]
                        if known.get(slot, b"\0\0\0\0") != z:
                            known[slot] = z
                            out.write("Z %d %d %s\n" % (planet, slot, z.hex()))
            elif rtype == REC_RNG:
                if ticks or pre_snaps >= 2:  # after the set-up's end (.done)
                    r = Rng(*RNG.unpack(p))
                    out.write("D %d %d %d %d %d %08x %x %d\n" % (r.phase, r.kind, r.stream, r.lo, r.hi, r.state_before,
                                                                 r.caller, r.line))
                    draws += 1
            elif rtype == REC_FRAME_RAND and ticks:
                # `C state f0 f1 ..`: the state at the tick start, then at each screen
                # frame's start since the last tick start (the first: after that step)
                tick_rand, _n_frames, n_states = FRAME_RAND.unpack_from(p)
                frames = struct.unpack_from("<%dI" % n_states, p, FRAME_RAND.size)
                out.write("C %08x%s\n" % (tick_rand, "".join(" %08x" % f for f in frames)))
            elif rtype == REC_SAVE and ticks:
                # `F slot tick`: the game wrote a save here (slot 24: the half-year
                # autosave, which the port makes itself; others: the player's, from
                # the save screen). Writing a save changes the game a little.
                sv = Save(*SAVE.unpack(p))
                out.write("F %d %d\n" % (sv.slot, sv.tick))
            elif rtype == REC_STRAY_READ and ticks:
                # `S site ok index x y`: what a ground battle's read past a list gave
                # (recorder/record.h RecStrayRead), in the order of the step's reads
                _tick, site, ok, index, x, y = STRAY_READ.unpack_from(p)
                out.write("S %d %d %d %d %d\n" % (site, ok, index, x, y))
            elif rtype == REC_SCREEN_WRITES and ticks:
                # `W addr hex`: screen writes since the last tick that land in what the
                # simulation reads (CHECKER_SCREEN_RANGES), clipped to it
                _tick, n_runs = SCREEN_WRITES.unpack_from(p)
                pos = SCREEN_WRITES.size
                for _ in range(n_runs):
                    off, ln = SCREEN_RUN.unpack_from(p, pos)
                    pos += SCREEN_RUN.size
                    lo = data_start + off
                    for k in range(bisect.bisect_right(range_ends, lo), len(ranges)):
                        r_lo, r_hi, _ = ranges[k]
                        if r_lo >= lo + ln:
                            break
                        a, z = max(lo, r_lo), min(lo + ln, r_hi)
                        if a < z:
                            out.write("W %x %s\n" % (a, p[pos + a - lo:pos + z - lo].hex()))
                    pos += ln
            elif rtype == REC_NOTE and ticks:
                # `L kind planet x y empire frames`: the colony screen's landing clicks
                # (no command): 0 a left click lands one waiting unit, 1 a right click the
                # waiting units, 2 a right click every unit; frames: the tick's screen
                # frames before the click
                n = LANDING_LINE.search(bytes(p).split(b"\0")[0].decode("latin1", "replace"))
                if n:
                    kind = 0 if n.group(1) == "a unit" else 2 if n.group(6) == "all units" else 1
                    # then the screen frames of the tick before the click (-1: not known)
                    out.write("L %d %s %s %s %s %s\n" % (kind, n.group(2), n.group(3), n.group(4), n.group(5),
                                                         n.group(7) if n.group(7) else -1))
            elif rtype == REC_COMMANDS and ticks:
                h = COMMANDS.unpack_from(p)
                if h[3]:  # one machine's commands for a step: sender, then the bytes
                    out.write("P %d %d %s\n" % (h[4], h[2], p[COMMANDS.size:COMMANDS.size + h[3]].hex()))
            elif rtype == REC_TICK:
                v = TICK.unpack_from(p)
                vals = dict(zip(TICK_FIELDS, v[1:15]))
                streams = v[15:15 + RNG_STREAMS]
                pending_t = "T %d %d %d %d %d %d %d %s\n" % (v[0], vals["game_clock"], vals["game_day"], vals["view_mode"],
                                                           vals["speed"], vals["paused"], vals["sim_ticks"],
                                                           " ".join("%08x" % x for x in streams))
                ticks += 1
                if args.ticks and ticks >= args.ticks:
                    break
            elif rtype == REC_SNAPSHOT and not ticks:
                pre_snaps += 1
            elif rtype == REC_HEAP_COPY and fleet_file:
                kind, owner, index, _ = HEAP_ITEM.unpack_from(p)
                if kind == 1:  # HEAP_FLEET: the fleet record of slot `index`
                    fleet_file.write(struct.pack("<I", index) + p[HEAP_ITEM.size:])
            elif rtype == REC_SNAPSHOT and snaps < args.snapshots:
                tick, start, length = SNAPSHOT.unpack(p[:SNAPSHOT.size])
                if fleet_file:
                    fleet_file.close()
                    fleet_file = None
                if tick < args.snapshots_from or tick % args.snapshots_every:
                    continue
                fleet_file = open("%s.fleets%d" % (args.output, tick), "wb")
                with open(args.rec, "rb") as rf, open("%s.snap%d" % (args.output, tick), "wb") as sf:
                    rf.seek(offset + SNAPSHOT.size)  # the records' iterator leaves snapshot bytes in the file
                    sf.write(rf.read(length))
                out.write("N %d\n" % tick)
                snaps += 1
        if pending_t is not None:
            out.write(pending_t)
    print("%s: %d draws in %d ticks, %d snapshots" % (args.output, draws, ticks, snaps))


def cmd_start_state(args):
    """A recorded game's state at a snapshot, for the port's checker to start from
    (setup_check --state PREFIX): PREFIX.tick (the snapshot's tick), PREFIX.blocks (the game's save blocks the recorder
    wrote just before the snapshot, IG2REC_STATE), PREFIX.data (the snapshot's .data)
    and PREFIX.heap (the heap copies taken with it: kind u16, owner u16, index u32,
    length u32, bytes). --tick: the snapshot's tick (default: the first with state).
    Streamed."""
    state = None  # (tick, offset, length) of the last REC_STATE
    found = None
    copies = []
    with open(args.rec, "rb") as rf:
        for rtype, offset, p in iter_records(args.rec):
            if rtype == REC_STATE:
                if found:
                    continue  # the next snapshot's
                tick, length = STATE_HEAD.unpack_from(p)
                state = (tick, offset + STATE_HEAD.size, length)
            elif rtype == REC_SNAPSHOT:
                if found:
                    break
                tick, start, length = SNAPSHOT.unpack(p[:SNAPSHOT.size])
                if state and state[0] == tick and (not args.tick or args.tick == tick):
                    found = (tick, start, offset + SNAPSHOT.size, length)
            elif rtype == REC_HEAP_COPY and found and HEAP_ITEM.unpack_from(p)[0] in HEAP_KIND_NAMES:
                copies.append(p)  # (not a battle's step: kinds 7 to 10)
        if not found:
            sys.exit("%s: no snapshot with state%s (record with IG2REC_STATE=1)"
                     % (args.rec, " at tick %d" % args.tick if args.tick else ""))
        tick, start, data_offset, length = found
        if start != 0x694000:
            sys.exit("%s: the snapshot starts at %#x, the port expects 0x694000" % (args.rec, start))
        rf.seek(state[1])
        with open(args.output + ".blocks", "wb") as o:
            o.write(rf.read(state[2]))
        rf.seek(data_offset)
        with open(args.output + ".data", "wb") as o:
            o.write(rf.read(length))
    with open(args.output + ".tick", "w") as o:
        o.write("%d\n" % tick)
    with open(args.output + ".heap", "wb") as o:
        for p in copies:
            kind, owner, index, _ = HEAP_ITEM.unpack_from(p)
            body = p[HEAP_ITEM.size:]
            o.write(struct.pack("<HHII", kind, owner, index, len(body)) + body)
    kinds = collections.Counter(HEAP_KIND_NAMES.get(HEAP_ITEM.unpack_from(p)[0], "?") for p in copies)
    print("%s: tick %d, %d bytes of save blocks, heap copies: %s" % (args.output, tick, state[2],
          ", ".join("%d %s" % (n, k) for k, n in sorted(kinds.items()))))


def cmd_setup_vectors(args):
    """What a new game's set-up produced, as text for the port's setup_check:
    `seed S` (the last InitRandomTable before the first draw); `R stream kind line
    state` for each draw before the first tick (state before the draw); `planets N`;
    `P i x y name` per planet from the first snapshot (planet record +0x18, +0x1c,
    +0x00); `S id planet` per story planet id (g_Story_PlanetIDMap); `V id value` per
    story variable (g_StoryVar_ID). The snapshot's raw bytes go to OUTPUT.data
    (`snapshot BASE` names it), for checks of any global. Recordings of recorder
    version 8 also give OUTPUT.before (at InitializeGameSession's seed) and, from
    2026-12-12, OUTPUT.done (when it returns, before the first tick)."""
    seed = None
    draws = []
    snap = None
    before = None  # recorder version 8+: a snapshot at InitializeGameSession's seed
    done = None    # and one when it returns (before the first tick)
    ticked = False
    for rtype, offset, p in iter_records(args.rec):
        if rtype == REC_SEED:
            if not draws:
                seed = SEED.unpack(p)[0]
        elif rtype == REC_RNG and snap is None:
            r = Rng(*RNG.unpack(p))
            draws.append((r.stream, r.kind, r.line, r.state_before))
        elif rtype == REC_TICK:
            ticked = True
        elif rtype == REC_SNAPSHOT:
            tick, start, length = SNAPSHOT.unpack(p[:SNAPSHOT.size])
            if not ticked:
                if before is None:
                    before = (offset + SNAPSHOT.size, start, length)
                else:
                    done = (offset + SNAPSHOT.size, start, length)
                continue
            snap = (offset + SNAPSHOT.size, start, length)
            break
    if not snap or seed is None:
        sys.exit("%s: no seed or no snapshot" % args.rec)
    with open(args.rec, "rb") as f:
        f.seek(snap[0])
        data = f.read(snap[2])
    base = snap[1]
    u32 = lambda a: struct.unpack_from("<i", data, a - base)[0]
    n = u32(0x993f04)  # g_ScenarioNumPlanets
    with open(args.output + ".data", "wb") as out:
        out.write(data)
    for snap_at, suffix in ((before, ".before"), (done, ".done")):
        if snap_at:
            with open(args.rec, "rb") as f, open(args.output + suffix, "wb") as out:
                f.seek(snap_at[0])
                out.write(f.read(snap_at[2]))
    with open(args.output, "w") as out:
        out.write("seed %d\n" % seed)
        out.write("snapshot %x\n" % base)
        if before:
            out.write("before\n")
        for st, kind, line, state in draws:
            out.write("R %d %d %d %08x\n" % (st, kind, line, state))
        out.write("planets %d\n" % n)
        for i in range(1, n + 1):
            rec = 0x96f520 + i * 0x188 - base  # g_PlanetNames_Array, 0x188 per planet
            x, y = struct.unpack_from("<ff", data, rec + 0x18)
            name = data[rec:rec + 0x18].split(b"\0")[0].decode("latin1")
            out.write("P %d %r %r %s\n" % (i, x, y, name))
        for i in range(1, u32(0xba27e8) + 1):  # g_Story_PlanetIDMapCount, 8-byte entries from 0xb84fb8
            out.write("S %d %d\n" % (u32(0xb84fb8 + i * 8), data[0xb84fbc + i * 8 - base]))
        for i in range(1, u32(0xba249c) + 1):  # g_StoryVar_Count, (id, value) from 0xba14d0
            out.write("V %d %d\n" % (u32(0xba14d0 + i * 8), u32(0xba14d4 + i * 8)))
    print("%s: seed %d, %d draws, %d planets" % (args.output, seed, len(draws), n))


def cmd_held(args):
    """Tick by tick, the ground state a replay's ticks left against the recording's
    (format 7). The replay puts the recording's state back at every step, so each
    tick is checked on its own: a tick whose result differs is listed, and the next
    one starts from the recording's state again."""
    ra, rb = Recording(args.a), Recording(args.b)
    fa, fb = open(args.a, "rb"), open(args.b, "rb")
    ta_iter, tb_iter = iter_ticks(ra), iter_ticks(rb)
    for _ in range(args.skip_a):
        next(ta_iter)
    state = {}  # (kind, planet, index) -> the recording's bytes so far
    bad = ticks = near = 0
    fields, spread = {}, {}  # (kind, offset) -> times differing, most ulps apart
    first_bad = []
    for k, (ta, tb) in enumerate(zip(ta_iter, tb_iter)):
        if args.to and k >= args.to:
            break
        ticks += 1
        before = dict(state)
        wrote_a = {(kd, pl, ix): held_bytes(fa, kd, off, n) for kd, pl, ix, off, n in ta.held
                  if kd not in (HELD_GONE, HELD_BUILDINGS) or args.buildings and kd == HELD_BUILDINGS}
        gone_a = {(pl, ix) for kd, pl, ix, _o, _n in ta.held if kd == HELD_GONE}
        wrote_b = {(kd, pl, ix): held_bytes(fb, kd, off, n) for kd, pl, ix, off, n in tb.held
                  if kd not in (HELD_GONE, HELD_BUILDINGS) or args.buildings and kd == HELD_BUILDINGS}
        gone_b = {(pl, ix) for kd, pl, ix, _o, _n in tb.held if kd == HELD_GONE}
        for pl, ix in gone_a:
            for kd in (HELD_OBJECT, HELD_MEMBERS, HELD_PATH):
                state.pop((kd, pl, ix), None)
        state.update(wrote_a)
        if k == 0:
            continue  # the load: everything is written once
        diffs = []
        within = False
        for key in set(wrote_a) | set(wrote_b):
            want = state.get(key)
            got = wrote_b[key] if key in wrote_b else before.get(key)
            same = held_same(key[0], want, got, args.ulps)
            if same == 2:
                diffs.append(key)
                if args.fields and want is not None and got is not None and len(want) == len(got):
                    for off in range(0, len(want) - 3, 4):
                        x, y = struct.unpack_from("<I", want, off)[0], struct.unpack_from("<I", got, off)[0]
                        if x != y:
                            fields[(key[0], off)] = fields.get((key[0], off), 0) + 1
                            spread[(key[0], off)] = max(spread.get((key[0], off), 0), float_ulps(x, y))
            within |= same == 1
        draws_a = [(r.stream, r.lo, r.hi, r.state_before, r.caller) for r in ta.rng_calls
                   if r.phase != PHASE_FRAME and r.stream != VISUAL_STREAM]
        draws_b = [(r.stream, r.lo, r.hi, r.state_before, r.caller) for r in tb.rng_calls
                   if r.phase != PHASE_FRAME and r.stream != VISUAL_STREAM]
        if diffs or draws_a != draws_b or ta.commands != tb.commands and args.commands:
            bad += 1
            if len(first_bad) < args.show:
                first_bad.append((ta.tick, tb.tick, sorted(diffs)[:6], draws_a != draws_b))
        elif within:
            near += 1
    for a_tick, b_tick, diffs, draws in first_bad:
        print("tick %d of A / %d of B: %s%s" % (a_tick, b_tick,
              ", ".join("%s planet %d #%d" % (HELD_NAMES.get(kd, kd), pl, ix) for kd, pl, ix in diffs),
              "; draws differ" if draws else ""))
    print("%d of %d ticks left different ground state or draws" % (bad, ticks))
    if near:
        print("%d more ticks differed only in unit matrix floats, within %d ulps" % (near, args.ulps))
    for (kd, off), n in sorted(fields.items(), key=lambda kv: -kv[1]):
        far = (", at most %.4g ulps of 1.0 apart" % spread[(kd, off)]
               if kd == HELD_OBJECT and HELD_MATRICES[0] <= off < HELD_MATRICES[1] else "")
        print("  %s +0x%x: differs %d times%s" % (HELD_NAMES.get(kd, kd), off, n, far))
    return 1 if bad else 0


def cmd_diff(args):
    # Streamed tick by tick: two recordings of an hour each would take many GB loaded.
    ra, rb = Recording(args.a), Recording(args.b)
    exe = Exe(args.exe) if args.exe else None
    names = Names(args.names) if args.names else None
    pages_a, pages_b = {}, {}
    na, nb = [0], [0]
    sa, sb = window_stream(ra, args.start, pages_a, na, args.from_tick_a), window_stream(rb, args.start if args.start_b is None else args.start_b, pages_b, nb)
    pending_diff = None  # (index, pages) of a data difference waiting for a snapshot pair
    noted = False
    heap_noted = False  # heap hashes hold pointers and screen fields: reported, not failed

    for i, (ta, tb) in enumerate(zip(sa, sb)):
        if not noted:  # header and seeds are read once the first ticks are
            noted = True
            if ra.header.exe_timestamp != rb.header.exe_timestamp:
                print("warning: recorded from different executables")
            seeds_a = [e.seed for e in ra.seeds]
            seeds_b = [e.seed for e in rb.seeds]
            if seeds_a != seeds_b:
                print("note: random seeds differ: %s vs %s" % (seeds_a, seeds_b))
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

        if ta.start and tb.start and not (i == 0 and args.from_tick_a is not None):
            # (a replay's first tick follows its load, which leaves the screen's anim flag)
            gates = [k for k in GATE_FIELDS if ta.start[k] != tb.start[k]]
            if gates:
                print("first difference: values the tick started with, at " + where)
                for k in gates:
                    print("  %s: %d vs %d" % (k, ta.start[k], tb.start[k]))
                return 1

        if i == 0:  # the step counter goes on from before a load in A but starts at the load in a replay
            step_a, step_b = ta.values["net_step"], tb.values["net_step"]
        ca = [(c.obj_step - step_a,) + c.key()[1:] for c in ta.commands]
        cb = [(c.obj_step - step_b,) + c.key()[1:] for c in tb.commands]
        if ca != cb:
            print("first difference: commands applied at " + where)
            for c in ta.commands:
                print("  A: " + fmt_commands(c))
            for c in tb.commands:
                print("  B: " + fmt_commands(c))
            return 1

        da, db = ta.rng_calls, tb.rng_calls
        if args.sim and i == 0 and args.from_tick_a is not None:
            # B loaded a save A only wrote: B's load set-up has no counterpart in A
            da, db = sim_draws(da), [r for r in db if r.phase == PHASE_TICK]
        elif args.sim and i == 0:
            # the draws of the game start (a load's set-up) carry the phase of whatever
            # ran before it: all of them are the simulation's
            da = [r for r in da if r.stream != VISUAL_STREAM]
            db = [r for r in db if r.stream != VISUAL_STREAM]
        elif args.sim:
            da, db = sim_draws(da), sim_draws(db)
        for k, (x, y) in enumerate(zip(da, db)):
            if x.key() != y.key():
                print("first difference: random draw %d before %s" % (k, where))
                print("  A: " + fmt_rng(x, exe, names))
                print("  B: " + fmt_rng(y, exe, names))
                return 1
        if len(da) != len(db):
            n = min(len(da), len(db))
            print("first difference: %d random draws in A, %d in B before %s" % (len(da), len(db), where))
            longer = da if len(da) > n else db
            print("  first extra draw (%s): %s" % ("A" if longer is da else "B", fmt_rng(longer[n], exe, names)))
            return 1

        diffs = [k for k in TICK_FIELDS if ta.values[k] != tb.values[k]
                 and not (k == "net_step" and ta.values[k] - step_a == tb.values[k] - step_b)
                 and not (k == "anim" and i == 0 and args.from_tick_a is not None)]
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

        if ta.heap and tb.heap and not heap_noted and ta.heap["total"] != tb.heap["total"]:
            heap_noted = True
            print("note: heap objects first differ at %s: %s" % (where, heap_difference(ta.heap, tb.heap)))

        if ta.data_hash != tb.data_hash and not args.sim:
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

    for _ in sa:  # count the rest
        pass
    for _ in sb:
        pass
    saves_a = [v for v in ra.saves if args.from_tick_a is None or v.tick >= args.from_tick_a]
    for k, (x, y) in enumerate(zip(saves_a, rb.saves)):
        # the copies beside the recordings, when both are there: their own bytes (older
        # recordings hashed the whole file, the stale tail of an earlier save included)
        ca, cb = save_copy(ra, x), save_copy(rb, y)
        if ca is not None and cb is not None:
            same = x.slot == y.slot and ca == cb
            ka = "%d bytes sha256 %s" % (len(ca), hashlib.sha256(ca).hexdigest()[:12])
            kb = "%d bytes sha256 %s" % (len(cb), hashlib.sha256(cb).hexdigest()[:12])
        else:
            same = (x.slot, x.size, x.hash) == (y.slot, y.size, y.hash)
            ka, kb = "%d bytes hash 0x%08x" % (x.size, x.hash), "%d bytes hash 0x%08x" % (y.size, y.hash)
        if not same:
            # saves hold heap pointers and screen-side fields (and a stack byte at 39):
            # reported, not failed, until masks for those are known
            print("note: save %d (slot %d) first differs, written at tick %d of A / %d of B: %s vs %s"
                  % (k + 1, x.slot, x.tick, y.tick, ka, kb))
            if ca is not None and cb is not None:
                ua, ub = save_data(ca), save_data(cb)
                if ua is not None and ub is not None:
                    n = sum(1 for p, q in zip(ua, ub) if p != q)
                    j = next((j for j in range(min(len(ua), len(ub))) if ua[j] != ub[j]), None)
                    print("  uncompressed: %d and %d bytes, %d differ, the first at 0x%x"
                          % (len(ua), len(ub), n, j if j is not None else -1))
            break
    else:
        if ra.saves or rb.saves:
            print("saves: %d in A, %d in B, the first %d identical" % (len(saves_a), len(rb.saves),
                                                                        min(len(saves_a), len(rb.saves))))
    n = min(na[0], nb[0])
    if na[0] != nb[0]:
        print("no difference in the %d ticks both have (A has %d, B has %d)" % (n, na[0], nb[0]))
    else:
        print("no difference in %d ticks" % n)
    return 0


@dataclass
class Shot:
    tick: int
    frames: int
    ms: int
    view: int
    width: int
    height: int
    bpp: int
    reason: int
    flags: int
    red_mask: int
    green_mask: int
    blue_mask: int


def unpack_words(packed):
    """RecShot's packing undone: the pixel bytes."""
    words = struct.unpack("<%dH" % (len(packed) // 2), packed)
    out, i = [], 0
    while i < len(words):
        n = words[i]
        if n >= 0x8000:
            out.extend([words[i + 1]] * (n - 0x7fff))
            i += 2
        else:
            out.extend(words[i + 1:i + 2 + n])
            i += n + 2
    return struct.pack("<%dH" % len(out), *out)


def iter_shots(path, lo=0, hi=1 << 62):
    """Yields (Shot, pixel bytes, rows top first as the surface holds them) for the
    pictures of the screen (format 11) with a tick in lo..hi. Pictures stored as a
    difference from the one before are rebuilt, so every earlier one is read; one
    picture is kept at a time."""
    prev = None
    for rtype, _off, p in iter_records(path):
        if rtype != REC_SHOT:
            continue
        v = SHOT.unpack_from(p)
        head = Shot(*v[:12])
        words = unpack_words(bytes(p[SHOT.size:SHOT.size + v[12]]))
        if head.flags & 1:  # SHOT_DELTA
            words = (int.from_bytes(words, "little") ^ int.from_bytes(prev, "little")).to_bytes(len(words), "little")
        prev = words
        if not lo <= head.tick <= hi:
            continue
        if head.flags & 2:  # SHOT_PLANAR: low words, then high words
            half = len(words) // 2
            pixels = bytearray(len(words))
            pixels[0::4], pixels[1::4] = words[0:half:2], words[1:half:2]
            pixels[2::4], pixels[3::4] = words[half::2], words[half + 1::2]
            words = bytes(pixels)
        yield head, words


@dataclass
class SoundCall:
    tick: int
    frames: int
    ms: int
    fn: int
    ret: int
    ecx: int
    edx: int
    eax: int
    args: tuple
    phase: int
    text_arg: int


def iter_sounds(path):
    """Yields (SoundCall, text or None) for each sound function call (format 11)."""
    for rtype, _off, p in iter_records(path):
        if rtype != REC_SOUND:
            continue
        v = SOUND.unpack_from(p)
        text = bytes(p[SOUND.size:SOUND.size + v[16]]).decode("latin-1") if v[15] != 0xff else None
        yield SoundCall(*v[:8], tuple(v[8:14]), v[14], v[15]), text


def shot_png(head, pixels):
    """A PNG (8-bit RGB) of a picture, from its pixel format's masks."""
    def channel(mask):
        shift = (mask & -mask).bit_length() - 1 if mask else 0
        top = (mask >> shift) if mask else 1
        return shift, top
    chans = [channel(m) for m in (head.red_mask, head.green_mask, head.blue_mask)]
    fmt = "<%d%s" % (head.width, "H" if head.bpp == 16 else "I")
    row_bytes = head.width * head.bpp // 8
    raw = bytearray()
    for y in range(head.height):
        raw.append(0)
        for px in struct.unpack_from(fmt, pixels, y * row_bytes):
            for shift, top in chans:
                raw.append(((px >> shift) & top) * 255 // top)
    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xffffffff)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", head.width, head.height, 8, 2, 0, 0, 0))
            + chunk(b"IDAT", zlib.compress(bytes(raw), 6)) + chunk(b"IEND", b""))


def cmd_shots(args):
    os.makedirs(args.out, exist_ok=True)
    n = 0
    for head, pixels in iter_shots(args.rec, args.from_tick, args.to_tick):
        name = "t%07d-%05dms-view%d-%s.png" % (head.tick, head.ms % 100000, head.view, SHOT_REASONS.get(head.reason, "?"))
        with open(os.path.join(args.out, name), "wb") as f:
            f.write(shot_png(head, pixels))
        n += 1
    print("%d pictures written to %s" % (n, args.out))
    return 0


def cmd_sounds(args):
    for c, text in iter_sounds(args.rec):
        name = SOUND_FUNCTIONS.get(c.fn, "0x%x" % c.fn)
        args_text = ", ".join("%d" % a if a < 0x10000 or a >= 0xffff0000 else "0x%x" % a for a in c.args)
        print("tick %d +%d frames %s(%s) ecx 0x%x from 0x%x%s" % (
            c.tick, c.frames, name, args_text, c.ecx, c.ret,
            ' arg %d "%s"' % (c.text_arg, text) if text is not None else ""))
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

    p = sub.add_parser("script", help="make a replay script for the recorder DLL")
    p.add_argument("rec")
    p.add_argument("-o", "--output", required=True)
    p.add_argument("--start", type=int, default=0, help="replay from this game start (0 = first)")
    p.add_argument("--from-save", type=int, metavar="TICK",
                   help="replay from the save the recording wrote in this tick (its copy in NAME-saves)")
    p.add_argument("--slot", type=int, default=9, help="the slot that save is loaded from (default 9)")
    p.add_argument("--to", dest="to_tick", type=int, help="read the recording only up to this tick")
    p.set_defaults(fn=cmd_script)

    p = sub.add_parser("dump", help="print ticks, and optionally draws and commands")
    p.add_argument("rec")
    p.add_argument("--from", dest="from_tick", type=int, default=0)
    p.add_argument("--to", dest="to_tick", type=int)
    p.add_argument("--rng", action="store_true", help="print random draws")
    p.add_argument("--commands", action="store_true", help="print commands")
    p.add_argument("--screen", action="store_true", help="print what screens wrote between ticks (version 3)")
    p.add_argument("--input", action="store_true", help="print the player's input messages (version 3)")
    p.add_argument("--all", action="store_true", help="print everything")
    p.add_argument("--exe", help="ig2nt.exe, to show GetRandom's source file names")
    p.add_argument("--names", help="ig2source names/names.csv, to name call sites")
    p.set_defaults(fn=cmd_dump)

    p = sub.add_parser("tick-vectors", help="the simulation ticks' draws and values, as text for the port's tick_check")
    p.add_argument("rec")
    p.add_argument("-o", "--output", required=True)
    p.add_argument("--ticks", type=int, default=0)
    p.add_argument("--snapshots", type=int, default=8)
    p.add_argument("--snapshots-from", type=int, default=0)
    p.add_argument("--snapshots-every", type=int, default=1)
    p.set_defaults(fn=cmd_tick_vectors)

    p = sub.add_parser("pages", help="the hashes of the 4 KB .data pages of a range (setup_check's IG2_PAGES)")
    p.add_argument("rec")
    p.add_argument("range", help="LO:HI, hexadecimal addresses")
    p.add_argument("-o", "--output", required=True)
    p.set_defaults(fn=cmd_pages)

    p = sub.add_parser("unit-heights", help="the colony screen's ground group places (tick-vectors' U lines, with ticks)")
    p.add_argument("rec")
    p.add_argument("-o", "--output", required=True)
    p.set_defaults(fn=cmd_unit_heights)

    p = sub.add_parser("start-state", help="a recorded game's state at a snapshot, for setup_check --state")
    p.add_argument("rec")
    p.add_argument("-o", "--output", required=True, help="prefix: PREFIX.blocks, .data, .heap")
    p.add_argument("--tick", type=int, default=0, help="the snapshot's tick (default: the first with state)")
    p.set_defaults(fn=cmd_start_state)

    p = sub.add_parser("rng-vectors", help="every random draw of a recording, as text for the port's rng_check")
    p.add_argument("rec")
    p.add_argument("-o", "--output", required=True)
    p.add_argument("--ticks", type=int, default=0, help="stop after this many ticks (0: all)")
    p.set_defaults(fn=cmd_rng_vectors)

    p = sub.add_parser("setup-vectors", help="a new game's set-up results, as text for the port's setup_check")
    p.add_argument("rec")
    p.add_argument("-o", "--output", required=True)
    p.set_defaults(fn=cmd_setup_vectors)

    p = sub.add_parser("held", help="tick by tick, a replay's ground state against its recording's (format 7)")
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--skip-a", type=int, default=0, help="tick records of A before the replay's first")
    p.add_argument("--to", type=int, default=0, help="stop after this many ticks")
    p.add_argument("--show", type=int, default=20, help="ticks to list")
    p.add_argument("--commands", action="store_true", help="also count ticks whose commands differ")
    p.add_argument("--buildings", action="store_true",
                   help="also compare building tables (recordings from before 2026-12-12 wrote them past their end)")
    p.add_argument("--fields", action="store_true", help="list the fields that differ, with how far apart")
    p.add_argument("--ulps", type=int, default=4,
                   help="how far unit matrix floats (+0x1c..+0x87) may differ, in units in the last place of 1.0 (0: exact)")
    p.set_defaults(fn=cmd_held)

    p = sub.add_parser("shots", help="the pictures of the screen as PNG files (format 11)")
    p.add_argument("rec")
    p.add_argument("-o", "--out", required=True, help="folder for the PNG files")
    p.add_argument("--from-tick", type=int, default=0)
    p.add_argument("--to-tick", type=int, default=1 << 62)
    p.set_defaults(fn=cmd_shots)

    p = sub.add_parser("sounds", help="the calls of the sound functions (format 11)")
    p.add_argument("rec")
    p.set_defaults(fn=cmd_sounds)

    p = sub.add_parser("diff", help="first difference between two recordings")
    p.add_argument("a")
    p.add_argument("b")
    p.add_argument("--start", type=int, default=0, help="line up from this game start (0 = first)")
    p.add_argument("--from-tick-a", type=int, metavar="TICK",
                   help="line A up from this tick record (a replay from a save A wrote in the tick before)")
    p.add_argument("--start-b", type=int, help="game start of B to line up with, if not the same as --start "
                   "(a replay of a load starts at the load)")
    p.add_argument("--exe", help="ig2nt.exe, to show GetRandom's source file names")
    p.add_argument("--names", help="ig2source names/names.csv, to name pages, globals and call sites")
    p.add_argument("--sim", action="store_true",
                   help="compare a replay with its recording: only the simulation's own draws, no data hashes")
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
