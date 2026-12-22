#!/usr/bin/env python3
"""Add ten rank-20 spies to the player of an IG2 save.

    tools/save_spies.py GAME_DIR IN.sav -o OUT.sav --race N

Each is a copy of the game's template for race N (g_SpyRaceTemplates, 0x6d34f8 + N *
0x4c in ig2nt.exe; 1 Solarian, 2 Antari, 3 Shinari, ...): Ready, hired, loyal, all four
skills 99, XP 90,000, no skill points. The slot count (at most 12) and the hired count
grow with them. Record layout: ig2source docs/spies.md; save layout: save_reveal.py.
"""
import argparse
import struct
import sys
import zlib

import save_reveal as S

REC = 0x4c
NAMES = ["Raven", "Ryan", "Quinn", "Kilroy", "Troian", "Dane", "Shanarri", "Zarek", "The Boar", "Stash",
         "Drake", "IX-42"]


def exe_bytes(path, va, n):
    e = open(path, "rb").read()
    pe = struct.unpack_from("<I", e, 0x3c)[0]
    count, opt = struct.unpack_from("<H", e, pe + 6)[0], struct.unpack_from("<H", e, pe + 20)[0]
    for i in range(count):
        _, _, v, size, off = struct.unpack_from("<8sIIII", e, pe + 24 + opt + 40 * i)
        if 0x400000 + v <= va < 0x400000 + v + size:
            return e[off + va - 0x400000 - v:][:n]
    sys.exit("no template at %x" % va)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("game")
    ap.add_argument("save")
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--race", type=int, required=True)
    args = ap.parse_args()

    d = open(args.save, "rb").read()
    me = struct.unpack_from("<i", d, 64)[0]
    csize = struct.unpack_from("<I", d, 72)[0]
    raw = zlib.decompress(d[80:80 + csize])
    b = S.blocks_of(raw)
    size = [n for _, n in b]
    # slot counts (9 ints), the 8 empires' records (slot 0..count), 9 ints, hired counts (9 ints)
    hits = [i for i in range(len(b) - 10)
            if size[i] == size[i + 9] == size[i + 10] == 0x24
            and all(size[i + e] == REC * (struct.unpack_from("<i", raw, b[i][0] + 4 * e)[0] + 1) for e in range(1, 9))]
    if len(hits) != 1:
        sys.exit("can't find the spy records (found %d candidates)" % len(hits))
    i = hits[0]
    blocks = [bytearray(raw[a:a + n]) for a, n in b]
    tail = raw[b[-1][0] + b[-1][1]:]

    count = struct.unpack_from("<i", blocks[i], 4 * me)[0]
    rec = blocks[i + me]
    used = {bytes(rec[k * REC:k * REC + 16]).split(b"\0")[0].decode("latin1") for k in range(1, count + 1)}
    names = [n for n in NAMES if n not in used][:10]
    if count + len(names) > 12:
        sys.exit("no room: %d slots used" % count)
    tmpl = exe_bytes(args.game + "/ig2nt.exe", 0x6d34f8 + args.race * REC, REC)
    for n in names:
        r = bytearray(tmpl)
        r[0:16] = n.encode().ljust(16, b"\0")
        struct.pack_into("<h", r, 0x10, 1)      # g_Spy_State: Ready
        r[0x12] = args.race
        r[0x16:0x1e] = bytes(8)                 # hired, loyal, no mission, no target
        r[0x24:0x30] = bytes(12)
        r[0x31:0x35] = bytes([99] * 4)          # the four skills
        struct.pack_into("<ii", r, 0x38, 0, 90000)
        r[0x40] = 20                            # rank
        r[0x41:0x4c] = bytes(11)                # known by nobody
        rec += r
    struct.pack_into("<i", blocks[i], 4 * me, count + len(names))
    hired = struct.unpack_from("<i", blocks[i + 10], 4 * me)[0]
    struct.pack_into("<i", blocks[i + 10], 4 * me, hired + len(names))

    new = b"".join(struct.pack("<I", len(x)) + bytes(x) for x in blocks) + tail
    comp = zlib.compress(new, 9)
    head = bytearray(d[:80])
    struct.pack_into("<II", head, 72, len(comp), len(new))
    open(args.output, "wb").write(bytes(head) + comp)
    print("empire %d: %d -> %d spies: %s" % (me, count, count + len(names), ", ".join(names)))


if __name__ == "__main__":
    main()
