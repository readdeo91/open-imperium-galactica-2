"""Checks the hook table in recorder/ig2rec.c against the real ig2nt.exe.

Set IG2_EXE to the game's ig2nt.exe (tools/make_gamedir.sh's copy is fine);
skipped without it."""
import os
import re
import sys
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import ig2rec  # noqa: E402

HOOK_RE = re.compile(r'\{"([^"]+)", ((?:FN|SITE)_\w+), (\d+),\s*(\{[^}]*\}|[A-Z_]+)')


def read_defines(path):
    out = {}
    for m in re.finditer(r"#define (\w+) (0x[0-9a-fA-F]+)u", open(path).read()):
        out[m.group(1)] = int(m.group(2), 16)
    return out


@unittest.skipUnless(os.environ.get("IG2_EXE"), "set IG2_EXE to ig2nt.exe")
class HookBytesTests(unittest.TestCase):
    def test_hooks_match_exe(self):
        exe = ig2rec.Exe(os.environ["IG2_EXE"])
        defines = read_defines(os.path.join(ROOT, "recorder", "ig2.h"))
        src = open(os.path.join(ROOT, "recorder", "ig2rec.c")).read()
        table = src[src.index("static const HookSpec g_hooks[] = {"):]
        table = table[:table.index("\n};")]
        macros = dict(re.findall(r"#define ([A-Z_]+) \{([^}]*)\}", src))  # byte lists such as LCG_STEP
        hooks = HOOK_RE.findall(table)
        self.assertEqual(len(hooks), table.count('{"'))  # every entry parsed
        for name, fn, length, expect in hooks:
            expect = macros[expect] if expect in macros else expect.strip("{}")
            want = bytes(int(b, 16) for b in expect.split(","))
            self.assertEqual(len(want), int(length), name)
            va = defines[fn]
            for start, size, rawptr, rawsize in exe.sections:
                if start <= va < start + rawsize:
                    got = exe.data[rawptr + va - start:rawptr + va - start + len(want)]
                    break
            else:
                self.fail("%s: 0x%x not in the exe" % (name, va))
            self.assertEqual(got, want, "%s at 0x%x" % (name, va))

    def test_timestamp(self):
        exe = ig2rec.Exe(os.environ["IG2_EXE"])
        pe = int.from_bytes(exe.data[0x3c:0x40], "little")
        stamp = int.from_bytes(exe.data[pe + 8:pe + 12], "little")
        self.assertEqual(stamp, read_defines(os.path.join(ROOT, "recorder", "ig2.h"))["IG2_TIMESTAMP"])


if __name__ == "__main__":
    unittest.main()
