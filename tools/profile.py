#!/usr/bin/env python3
"""Names the hot spots in a profile written by the recorder (IG2REC_PROFILE=FILE).

  tools/profile.py FILE --names ../ig2source/names/names.csv [--top 40]

"self" counts the sample's innermost function in ig2nt.exe (EIP if it is in the
exe, else the first exe address on the stack: the caller of the Wine or DirectX
code that was running); "total" counts every function seen on the stack once per
sample. Stack scanning also finds stale return addresses, so totals are rough."""
import argparse
import collections
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ig2rec  # noqa: E402

CODE_START, CODE_END = 0x401000, 0x67e000


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("profile")
    ap.add_argument("--names", required=True)
    ap.add_argument("--top", type=int, default=40)
    a = ap.parse_args()
    names = ig2rec.Names(a.names)
    data = open(a.profile, "rb").read()
    words = struct.unpack("<%dI" % (len(data) // 4), data[:len(data) // 4 * 4])

    def fn(addr):
        f = names.function_at(addr)
        return f.split("+")[0] if f else "0x%08x" % addr

    self_c, total_c = collections.Counter(), collections.Counter()
    outside = samples = i = 0
    while i + 2 <= len(words):
        n, eip = words[i], words[i + 1]
        stack = words[i + 2:i + 2 + n]
        i += 2 + n
        samples += 1
        in_exe = CODE_START <= eip < CODE_END
        if not in_exe:
            outside += 1
        leaf = eip if in_exe else (stack[0] if stack else None)
        self_c[(fn(leaf) if leaf else "?") + ("" if in_exe else " [in Wine/DirectX]")] += 1
        for f in set(fn(x) for x in stack) | ({fn(eip)} if in_exe else set()):
            total_c[f] += 1
    print("%d samples, %.0f%% outside ig2nt.exe" % (samples, 100.0 * outside / max(samples, 1)))
    print("\nself:")
    for k, v in self_c.most_common(a.top):
        print("  %5.1f%%  %s" % (100.0 * v / samples, k))
    print("\ntotal (rough):")
    for k, v in total_c.most_common(a.top):
        print("  %5.1f%%  %s" % (100.0 * v / samples, k))


if __name__ == "__main__":
    main()
