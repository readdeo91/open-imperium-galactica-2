#!/usr/bin/env python3
"""The original's code and constants, with ig2source's names.

    tools/ig2dis.py START END              disassemble START..END (hex addresses)
    tools/ig2dis.py --data ADDR [COUNT]    COUNT (default 8) words at ADDR: hex, int, float,
                                        and the double the word and the next make
    tools/ig2dis.py --name NAME            the address of an ig2source name, and back

Calls, and addresses of named functions and globals, get their ig2source name as a
comment. Reads ig2nt.exe (the recorded build; default run/game/ig2nt.exe) and
ig2source's names/names.csv (default ../ig2source next to this repository).
Disassembly needs ndisasm (nasm). The checked-out decompilation in ig2source/src/ is
easier to read; this is for checking what the code really does (register use, float
precision, the order of operations), which the port must match.
"""
import argparse
import csv
import os
import re
import struct
import subprocess
import sys
import tempfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main_repo_root():
    """The main checkout (a worktree's run/ is the main one's)."""
    out = subprocess.run(["git", "-C", ROOT, "rev-parse", "--path-format=absolute", "--git-common-dir"],
                         capture_output=True, text=True).stdout.strip()
    return os.path.dirname(out) if out else ROOT


def load_exe(path):
    f = open(path, "rb").read()
    pe = struct.unpack_from("<I", f, 0x3c)[0]
    n = struct.unpack_from("<H", f, pe + 6)[0]
    opt = struct.unpack_from("<H", f, pe + 20)[0]
    base = struct.unpack_from("<I", f, pe + 24 + 28)[0]
    secs = [struct.unpack_from("<8sIIII", f, pe + 24 + opt + i * 40) for i in range(n)]
    return f, base, secs


def read(exe, addr, size):
    f, base, secs = exe
    for _name, vsize, va, rsize, raw in secs:
        if va <= addr - base < va + max(vsize, rsize):
            off = addr - base - va
            data = f[raw + off:raw + min(off + size, rsize)] if off < rsize else b""
            return data + bytes(size - len(data))  # past the raw data: zeroed .bss
    raise SystemExit("0x%x is not in the exe" % addr)


def load_names(path):
    names = {}
    if not os.path.exists(path):
        return names
    with open(path, newline="", encoding="utf-8") as fh:
        for r in csv.reader(fh):
            m = re.search(r"_([0-9a-fA-F]{8})$", r[0]) if r else None
            if m and len(r) > 1:
                names[int(m.group(1), 16)] = r[1]
    return names


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("start", nargs="?")
    ap.add_argument("end", nargs="?")
    ap.add_argument("--data", metavar="ADDR")
    ap.add_argument("--name")
    ap.add_argument("--exe", default=os.path.join(main_repo_root(), "run", "game", "ig2nt.exe"))
    ap.add_argument("--names", default=os.path.join(os.path.dirname(main_repo_root()), "ig2source", "names",
                                                    "names.csv"))
    args = ap.parse_args()
    names = load_names(args.names)
    if args.name:
        try:
            a = int(args.name, 16)
            print("0x%x %s" % (a, names.get(a, "?")))
        except ValueError:
            hits = [a for a, n in names.items() if n == args.name]
            print("\n".join("0x%x %s" % (a, args.name) for a in hits) or "not found")
        return 0
    exe = load_exe(args.exe)
    if args.data:
        a = int(args.data, 16)
        count = int(args.start) if args.start else 8
        b = read(exe, a, 4 * count + 4)
        for k in range(count):
            u = struct.unpack_from("<I", b, 4 * k)[0]
            i, fl = struct.unpack_from("<i", b, 4 * k)[0], struct.unpack_from("<f", b, 4 * k)[0]
            d = struct.unpack_from("<d", b, 4 * k)[0]
            print("%x: %08x %11d %-14.7g double %.10g %s" % (a + 4 * k, u, i, fl, d, names.get(a + 4 * k, "")))
        return 0
    if not (args.start and args.end):
        ap.error("give START END, --data ADDR or --name NAME")
    a, b = int(args.start, 16), int(args.end, 16)
    with tempfile.NamedTemporaryFile(suffix=".bin") as tmp:
        tmp.write(read(exe, a, b - a))
        tmp.flush()
        out = subprocess.run(["ndisasm", "-b32", "-o", hex(a), tmp.name], capture_output=True, text=True).stdout
    for line in out.splitlines():
        parts = line.split(None, 2)
        if len(parts) < 3:
            continue
        ins = parts[2]
        m = re.search(r"call (0x[0-9a-f]+)", ins)
        if m:
            ins += "   ; " + names.get(int(m.group(1), 16), "?")
        else:
            for h in re.findall(r"0x[0-9a-f]{6}", ins):
                if int(h, 16) in names:
                    ins += "   ; " + names[int(h, 16)]
                    break
        print(parts[0][2:], ins)
    return 0


if __name__ == "__main__":
    sys.exit(main())
