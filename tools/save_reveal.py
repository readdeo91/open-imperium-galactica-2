#!/usr/bin/env python3
"""Edit an IG2 save so the player knows every planet and has met every empire,
without the other empires learning anything about the player.

    tools/save_reveal.py run/game/Saves/save8.sav            # edits in place, keeps a .bak
    tools/save_reveal.py IN.sav -o OUT.sav [--planets-only]

What it changes (ig2source docs/network-and-saves.md, starmap.md, diplomacy.md):
- the "who has met whom" table, g_EmpireDiscoveryMatrix (19 x 19 bytes, [a][b] = a
  has met b, block of 0x169 bytes after g_Empire_NoPlanetDaysLeft): the player's row
  is set for empires 1..8. Nobody else's row changes, so they still have not met the
  player. Loading rebuilds the diplomacy list from the player's row (OnEmpireMet),
  which leaves out Kra'hen empires (race 5), as the original always does.
- each planet record (0x188 bytes, g_PlanetNames_Array, the block of
  (max planets + 1) * 0x188 bytes): the player's planet-knowledge short at
  +0xd8 + 2 * empire (g_Empire_PlanetKnowledge_Map) becomes 1 ("discovered", what
  radar sets) where it is 0. Owned (1000) and hidden (negative) entries stay.

The save is the header (80 bytes), then zlib data: blocks of `length:4` + bytes
(ReadWriteSaveData), then zero slack. Format 101 or later (the header has the
player empire).
"""
import argparse
import shutil
import struct
import sys
import zlib

HEADER = 80
REC = 0x188
KNOW = 0xd8
MATRIX = 0x169
ROW = 0x13


def blocks_of(raw):
    out, o = [], 0
    while o + 4 <= len(raw):
        n = struct.unpack_from("<I", raw, o)[0]
        if n == 0 or o + 4 + n > len(raw):
            break  # the zero slack at the end
        out.append((o + 4, n))
        o += 4 + n
    return out


def find_matrix(blocks):
    hits = [i for i, (_, n) in enumerate(blocks[:-1]) if n == MATRIX and blocks[i + 1][1] == 0x5a4]
    if len(hits) != 1:
        sys.exit("can't find the met-empires table (found %d candidates)" % len(hits))
    return hits[0]


def find_planets(raw, blocks):
    # count, scenario planet count (4 bytes each), then the records
    hits = []
    for i in range(2, len(blocks)):
        a, n = blocks[i]
        if n % REC or blocks[i - 1][1] != 4 or blocks[i - 2][1] != 4:
            continue
        count = struct.unpack_from("<i", raw, blocks[i - 2][0])[0]
        if 0 < count and n == (count + 1) * REC:
            hits.append(i)
    if len(hits) != 1:
        sys.exit("can't find the planet records (found %d candidates)" % len(hits))
    return hits[0]


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("save")
    ap.add_argument("-o", "--output", help="write here (default: in place, keeping SAVE.bak)")
    ap.add_argument("--planets-only", action="store_true",
                    help="leave the met-empires table alone, so first contacts still happen in play")
    ap.add_argument("--dry-run", action="store_true", help="only say what would change")
    args = ap.parse_args()

    d = bytearray(open(args.save, "rb").read())
    if d[:8] != b"VERS0002":
        sys.exit("not a compressed save (tag %r)" % bytes(d[:8]))
    version = struct.unpack_from("<i", d, 40)[0]
    if version <= 100:
        sys.exit("save format %d: no player empire in the header" % version)
    player = struct.unpack_from("<i", d, 64)[0]
    csize, usize = struct.unpack_from("<II", d, 72)
    raw = bytearray(zlib.decompress(bytes(d[HEADER:HEADER + csize])))
    if len(raw) != usize:
        sys.exit("uncompressed size %d, header says %d" % (len(raw), usize))
    blocks = blocks_of(raw)

    mi = find_matrix(blocks)
    ma = blocks[mi][0]
    met = []
    for e in range(1, 9):
        if not args.planets_only and e != player and raw[ma + player * ROW + e] == 0:
            raw[ma + player * ROW + e] = 1
            met.append(e)

    pi = find_planets(raw, blocks)
    pa, pn = blocks[pi]
    count = pn // REC - 1
    found = owned = hidden = 0
    for p in range(1, count + 1):
        at = pa + p * REC + KNOW + 2 * player
        k = struct.unpack_from("<h", raw, at)[0]
        if k == 0:
            struct.pack_into("<h", raw, at, 1)
            found += 1
        elif k < 0:
            hidden += 1
        elif k >= 1000:
            owned += 1

    print("player empire %d; newly met: %s; planets: %d newly discovered, %d owned, %d hidden (left), of %d"
          % (player, met or "none", found, owned, hidden, count))
    if args.dry_run:
        return

    packed = zlib.compress(bytes(raw), 6)
    struct.pack_into("<II", d, 72, len(packed), len(raw))
    out = bytes(d[:HEADER]) + packed + bytes(d[HEADER + csize:])
    target = args.output or args.save
    if not args.output:
        shutil.copy2(args.save, args.save + ".bak")
    open(target, "wb").write(out)
    print("wrote", target)


if __name__ == "__main__":
    main()
