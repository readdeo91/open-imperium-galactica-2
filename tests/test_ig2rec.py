"""Tests tools/ig2rec.py against recordings written by the C writer (build/test_record)."""
import contextlib
import io
import os
import subprocess
import sys
import tempfile
import struct
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path.insert(0, os.path.join(ROOT, "tools"))
import ig2rec  # noqa: E402

WRITER = os.path.join(ROOT, "build", "test_record")
REPLAYER = os.path.join(ROOT, "build", "test_replay")


def run(*args):
    buf = io.StringIO()
    with contextlib.redirect_stdout(buf):
        code = ig2rec.main(list(args))
    return code, buf.getvalue()


class RecordingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.files = {}
        for variant in ("base", "rng", "cmd", "page", "ticks", "truncated", "chain", "replay", "media"):
            path = os.path.join(cls.tmp.name, variant + ".bin")
            subprocess.run([WRITER, path, variant], check=True)
            cls.files[variant] = path

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def test_struct_sizes_match_c(self):
        out = subprocess.run([WRITER, "--sizes"], check=True, capture_output=True, text=True).stdout
        sizes = {name: int(n) for name, n in (line.split() for line in out.splitlines())}
        self.assertEqual(sizes, ig2rec.STRUCT_SIZES)

    def test_media_records(self):
        shots = list(ig2rec.iter_shots(self.files["media"]))
        self.assertEqual(len(shots), 2)
        head, pixels = shots[0]
        self.assertEqual((head.width, head.height, head.bpp, head.view, head.reason), (4, 3, 16, 4, 1))
        self.assertEqual(struct.unpack("<12H", pixels), (1, 2, 3, 3, 3, 3, 7, 7, 8, 9, 9, 9))
        head, pixels = shots[1]
        self.assertEqual((head.width, head.height, head.bpp, head.flags), (2, 3, 32, 3))
        self.assertEqual(struct.unpack("<6I", pixels), (0xa0000, 0xa0002, 0xa0003, 0xb0003, 0xb0003, 0xb0003))
        sounds = list(ig2rec.iter_sounds(self.files["media"]))
        self.assertEqual(len(sounds), 1)
        self.assertEqual((sounds[0][0].fn, sounds[0][0].args[1], sounds[0][1]), (0x56c8a0, 5, "test.wav"))
        code, out = run("sounds", self.files["media"])
        self.assertEqual(code, 0)
        self.assertIn("test.wav", out)
        with tempfile.TemporaryDirectory() as d:
            code, out = run("shots", self.files["media"], "-o", d)
            self.assertEqual(code, 0)
            self.assertEqual(len(os.listdir(d)), 2)
            png = open(os.path.join(d, os.listdir(d)[0]), "rb").read()
            self.assertEqual(png[:8], b"\x89PNG\r\n\x1a\n")

    def test_load(self):
        rec = ig2rec.load(self.files["base"])
        self.assertEqual(rec.header.exe_timestamp, 0x3F563B54)
        self.assertEqual([(e.at, e.seed, e.caller) for e in rec.seeds], [(0, 777, 0x4c1800)])
        self.assertEqual([(e.at, e.kind, e.caller, e.arg) for e in rec.game_starts], [(0, 1, 0x4caf60, 0)])
        self.assertEqual([t.tick for t in rec.ticks], [1, 2, 3, 4, 5])
        t1, t2 = rec.ticks[0], rec.ticks[1]
        self.assertEqual(len(t1.changed), 3)  # first tick lists every page
        self.assertEqual([p for p, _ in t2.changed], [0])
        self.assertEqual(t2.values["net_step"], 12)
        self.assertEqual(t2.rng_streams[2], 0x2002)
        self.assertEqual(len(t2.rng_calls), 2)
        self.assertEqual(t2.rng_calls[1].caller, 0x4d0010)
        self.assertEqual(t2.rng_calls[1].line, 200)
        self.assertEqual(len(t2.commands), 1)  # applied by tick 2's step
        self.assertEqual(ig2rec.decode_commands(t2.commands[0].data), [(0x27, 1, [b"\x08\x00"])])
        self.assertEqual(t1.commands, [])
        self.assertTrue(t1.snapshot and rec.ticks[3].snapshot and not t2.snapshot)
        start, data = ig2rec.read_snapshot(rec, t1)
        self.assertEqual((start, len(data)), (0x10000, 3 * 4096))

    def test_truncated_recording_stops_at_the_cut(self):
        rec = ig2rec.load(self.files["truncated"])
        self.assertEqual(len(rec.ticks), 4)

    def test_summary(self):
        code, out = run("summary", self.files["base"])
        self.assertEqual(code, 0)
        self.assertIn("hooks installed", out)
        self.assertIn("5 ticks", out)
        self.assertIn("10 random draws, 1 command blocks (1 with commands), 2 snapshots", out)

    def test_diff_identical(self):
        code, out = run("diff", self.files["base"], self.files["base"])
        self.assertEqual(code, 0)
        self.assertIn("no difference in 5 ticks", out)

    def test_diff_random_draw(self):
        code, out = run("diff", self.files["base"], self.files["rng"])
        self.assertEqual(code, 1)
        self.assertIn("first difference: random draw 1 before tick 3", out)
        self.assertIn("caller 0x004d9999", out)

    def test_diff_commands(self):
        code, out = run("diff", self.files["base"], self.files["cmd"])
        self.assertEqual(code, 1)
        self.assertIn("first difference: commands applied at tick 2", out)
        self.assertIn("cmd 0x27 empire 1 0900", out)

    def test_diff_data_pages(self):
        code, out = run("diff", self.files["base"], self.files["page"])
        self.assertEqual(code, 1)
        self.assertIn("first difference: game data at tick 4", out)
        self.assertIn("page 1 (0x11000-0x11fff)", out)

    def test_diff_sim_ignores_screen_draws_and_data(self):
        # the test files' draws are made outside ticks (phase "other") and pages differ:
        # neither is something a replay has to repeat
        for other in ("rng", "page"):
            code, out = run("diff", "--sim", self.files["base"], self.files[other])
            self.assertEqual(code, 0, out)
            self.assertIn("no difference in 5 ticks", out)
        code, out = run("diff", "--sim", self.files["base"], self.files["cmd"])
        self.assertEqual(code, 1)

    def test_diff_data_bytes_from_snapshot(self):
        code, out = run("diff", "--wait-snapshot", self.files["base"], self.files["page"])
        self.assertEqual(code, 1)
        self.assertIn("0x11008 0x11008: 00 -> aa", out)

    def test_lcg_step(self):
        # GetRandom: x * 0x343fd + 0x269ec3, rotated right by 11
        x = (0x1234 * 0x343FD + 0x269EC3) & 0xFFFFFFFF
        self.assertEqual(ig2rec.lcg_step(0x1234), ((x >> 11) | (x << 21)) & 0xFFFFFFFF)

    def test_check_classifies_breaks(self):
        rec = ig2rec.load(self.files["chain"])
        counts, bad = ig2rec.check_rng(rec)
        self.assertEqual(counts["draw first"], 1)
        self.assertEqual(counts["draw chained"], 2)
        self.assertEqual(counts["draw reset"], 1)
        self.assertEqual(counts["draw restored"], 1)
        self.assertEqual(counts["draw unexplained"], 1)
        self.assertEqual(counts["tick chained"], 22)
        self.assertEqual(counts["tick first"], 20)
        self.assertEqual(counts["tick unexplained"], 0)
        self.assertEqual([(t, s, found) for t, s, _, found, _ in bad], [(1, 2, 0xdeadbeef)])
        code, out = run("check", self.files["chain"])
        self.assertEqual(code, 1)
        self.assertIn("tick 1 stream 2:", out)

    def test_tick_start_values(self):
        rec = ig2rec.load(self.files["replay"])
        self.assertEqual([g.kind for g in rec.game_starts], [3, 1])
        self.assertEqual([g.kind for g in ig2rec.start_points(rec)], [3])  # the load counts once
        t = rec.ticks
        self.assertEqual(t[4].start["view_mode"], 3)
        self.assertEqual(t[2].start["paused"], 1)
        self.assertEqual([len(x.commands) for x in t], [0, 1, 0, 1, 0, 0])

    def test_version_3_records(self):
        rec = ig2rec.load(self.files["replay"])
        t = rec.ticks
        self.assertEqual([x.start["ms"] for x in t], [1050, 1100, 1150, 1200, 1250, 1300])
        self.assertEqual(t[1].screen_writes, [(0x10, b"\xaa\xbb"), (0x40, b"\xcc")])
        self.assertIsNone(t[0].screen_writes)
        (i,) = t[1].inputs
        self.assertEqual((i.message, i.x, i.y, i.frames, i.ms), (0x201, 50, 100, 2, 1040))
        (o,) = t[1].origins
        self.assertEqual((o.type, o.empire, o.size, o.rets), (0x3e, 1, 8, (0x4e6000, 0x450000)))
        code, out = run("summary", self.files["replay"])
        self.assertIn("screen writes before 1 ticks: 2 runs, 3 bytes", out)
        self.assertIn("4 input messages: WM_LBUTTONDOWN 1, WM_MOUSEMOVE 1, WM_RBUTTONDOWN 1, WM_KEYDOWN 1", out)
        self.assertIn("1 commands queued: 0x3e 1", out)
        code, out = run("dump", "--all", self.files["replay"])
        self.assertIn("input WM_LBUTTONDOWN wparam 0x1 lparam 0x640032 at (50,100)", out)
        self.assertIn("queued cmd 0x3e empire 1 (8 bytes) [screen frame] from 0x004e6000 < 0x00450000", out)
        self.assertIn("screen writes 2 runs, 3 bytes: 0x10010=aabb 0x10040=cc", out)

    def test_version_4_frame_rand(self):
        t = ig2rec.load(self.files["replay"]).ticks
        self.assertEqual(t[2].frame_rand, ((0x1111, 0x2222, 0x3333), 3, 0x7777))
        self.assertIsNone(t[1].frame_rand)

    def test_version_5_records(self):
        rec = ig2rec.load(self.files["replay"])
        t = rec.ticks
        (i,) = t[1].inputs
        self.assertEqual((i.view, i.hover, i.requested, i.switching, i.animating, i.window_active), (2, 19, -1, 0, 1, 1))
        (ps,) = t[2].passes
        self.assertEqual((ps.ms, ps.inputs, ps.frames, ps.ticks), (1140, 1, 3, 0))
        (ss,) = t[2].screen_states
        self.assertEqual((ss.view, ss.requested, ss.switching), (2, 6, 1))
        (sv,) = rec.saves
        self.assertEqual((sv.slot, sv.file_slot, sv.size, sv.hash, sv.copied), (24, 124, 181895, 0x12345678, 1))
        # heap records and copies follow the tick record they belong to (tick 42 = t[1])
        self.assertEqual(t[1].heap, {"total": 0xcccc, "objects": 150,
                                     "items": [(1, 0, 3, 0xaaaa), (2, 29, 7, 0xbbbb)]})
        ((kind, owner, index, _off, length),) = t[1].heap_copies
        self.assertEqual((kind, owner, index, length), (1, 0, 3, 0x80))
        # version 7: held ground state goes with the tick record before it (its step)
        ((kind, planet, index, _off, length),) = t[1].held
        self.assertEqual(t[2].stray_reads, [(42, ig2rec.STRAY_GUARD_POST, 1, 0x01010101, 0x7a, 0x7c)])
        self.assertEqual((kind, planet, index, length), (ig2rec.HELD_MEMBERS, 3, 0, 0x20))
        # version 6: a ground object as allocated goes with the next tick record
        ((tick, site, phase, off, length, rand_state),) = t[2].new_objects
        self.assertEqual((tick, site, phase, length, rand_state), (42, 1, 3, 0x290, 0x5eed1234))
        code, out = run("summary", self.files["replay"])
        self.assertIn("save: slot 24 (file slot 124) at tick 42, 181895 bytes, hash 0x12345678, copied", out)

    def test_screen_sim_writes_are_clipped_to_the_ranges(self):
        rec = ig2rec.load(self.files["replay"])
        t = rec.ticks[1]  # the screen wrote 0x10010=aabb and 0x10040=cc before it
        self.assertEqual(ig2rec.screen_sim_writes(rec, t, [(0x10011, 0x10041, "test")]),
                         [(0x10011, b"\xbb"), (0x10040, b"\xcc")])
        self.assertEqual(ig2rec.screen_sim_writes(rec, t, [(0x10020, 0x10030, "test")]), [])
        self.assertEqual(ig2rec.screen_sim_writes(rec, rec.ticks[2], [(0x10000, 0x10100, "test")]), [])

    def test_screen_values_follow_screen_writes(self):
        class Rec:
            class header:
                data_start = 0x6a0000

        class T:
            def __init__(self, writes):
                self.screen_writes = writes
        v = ig2rec.ScreenValues(Rec, ig2rec.COLONY_MOUSE_CELL)
        self.assertEqual(v.get(), (-1, -1))
        v.update(T([(0xea90, bytes(8) + struct.pack("<ii", 94, 82))]))
        self.assertEqual(v.get(), (94, 82))
        v.update(T([(0xea9c, struct.pack("<i", 83))]))  # only Y written: X keeps its value
        self.assertEqual(v.get(), (94, 83))
        v.update(T(None))
        self.assertEqual(v.get(), (94, 83))

    def test_input_pass_frames_follow_the_clock(self):
        t = ig2rec.Tick.__new__(ig2rec.Tick)
        t.start = {"ms": 1250, "view_mode": 3}

        class Msg:
            pass
        m = Msg()
        for ms, want in ((1230, 1), (1241, 1), (1242, ig2rec.RPL_PASS_WITH_TICK), (1250, ig2rec.RPL_PASS_WITH_TICK)):
            m.ms = ms
            self.assertEqual(ig2rec.input_pass_frames(t, m), want, ms)
        t.start["view_mode"] = 11
        m.ms = 1233
        self.assertEqual(ig2rec.input_pass_frames(t, m), 2)

    def test_ui_change_frame_follows_the_key_that_changed_pause_or_speed(self):
        from types import SimpleNamespace as NS
        before = {"paused": 1, "speed": 16, "frames": 5}
        after = dict(before, paused=0)
        key = lambda frames, vk: NS(message=ig2rec.WM_KEYDOWN, wparam=vk, frames=frames)
        tick = lambda start, *inputs: NS(start=start, inputs=list(inputs))
        f = ig2rec.ui_change_frame
        self.assertEqual(f(before, tick(after, key(3, 0x33))), 4)  # read after 3 frames: handled in the 4th
        self.assertEqual(f(before, tick(after, key(9, 0x20))), 5)  # never past the tick's own frames
        self.assertEqual(f(before, tick(before, key(3, 0x33))), ig2rec.RPL_NO_UI_FRAME)  # nothing changed
        self.assertEqual(f(before, tick(after, key(3, 0x45))), ig2rec.RPL_NO_UI_FRAME)  # not a speed key
        self.assertEqual(f(before, tick(after)), ig2rec.RPL_NO_UI_FRAME)  # the game paused itself

    def test_replayer_follows_recorded_passes(self):
        rec = ig2rec.load(self.files["replay"])
        data, g, window = ig2rec.build_script(rec, ranges=[])
        t2 = window[1]
        self.assertEqual(t2.start["frames"], 3)
        # the recording ran tick 2's three frames as one frame, then two and the tick
        t2.passes = [p for p in t2.passes if p.tick + 1 != t2.tick] + [
            ig2rec.Pass(0, t2.tick - 1, 0, 1, 0), ig2rec.Pass(0, t2.tick - 1, 0, 2, 1)]
        for t in rec.ticks:
            if t is not t2:
                t.passes = [p for p in t.passes if p.tick + 1 != t2.tick]
        data, g, window = ig2rec.build_script(rec, ranges=[])
        off = -t2.start["ms"]  # the test's passes have clock 0
        self.assertIn(ig2rec.RPL_PASS.pack(1, 0, 0, off) + ig2rec.RPL_PASS.pack(2, 1, 0, off), data)
        script = os.path.join(self.tmp.name, "passes.rpl")
        with open(script, "wb") as f:
            f.write(data)
        out = subprocess.run([REPLAYER, script, "3", "3", "108561", str(0xabcdef01)], check=True,
                             capture_output=True, text=True).stdout
        ticks = [l for l in out.splitlines() if l.startswith("tick ")]
        # the pass during the screen switch after tick 1 is the first recorded pass: one
        # frame (without the passes it ran all three); the next runs the other two and
        # the tick
        self.assertIn(" | switching: | pass runs 1 frames 0 ticks", ticks[0])
        self.assertTrue(ticks[1].startswith("tick 2: | pass runs 2 frames 1 ticks | forced"), ticks[1])
        self.assertTrue(ticks[0].startswith("tick 1: | pass runs 2 frames 1 ticks"), ticks[0])
        # each recorded pass sets the replay's clock to the recording's (version 15): the
        # first of tick 2's passes ran during tick 1's switch, the second with tick 2
        self.assertIn("pass clocks 1: 0\n", out)
        self.assertIn("pass clocks 2: 0\n", out)

    def test_replayer_follows_recorded_clock(self):
        rec = ig2rec.load(self.files["replay"])
        data, g, window = ig2rec.build_script(rec, ranges=[])
        script = os.path.join(self.tmp.name, "clock.rpl")
        with open(script, "wb") as f:
            f.write(data)
        out = subprocess.run([REPLAYER, script, "3", "3", "108561", str(0xabcdef01)], check=True,
                             capture_output=True, text=True).stdout
        clocks = [l for l in out.splitlines() if l.startswith("clock ")]
        # each tick start sets the replay's clock to the recording's (script version 15)
        self.assertEqual(clocks, ["clock %d: %d" % (k + 1, t.start["ms"]) for k, t in enumerate(window)])

    def test_script_drives_the_replayer(self):
        rec = ig2rec.load(self.files["replay"])
        # the test's screen writes lie outside the game's data, so the replayer must
        # skip them, but the script has to carry and parse them
        data, g, window = ig2rec.build_script(rec, ranges=[(0x10000, 0x10100, "test")])
        self.assertIn(ig2rec.RPL_WRITE.pack(0x10010, 2) + b"\xaa\xbb", data)
        self.assertEqual((g.kind, g.arg, len(window)), (3, 3, 6))
        script = os.path.join(self.tmp.name, "replay.rpl")
        with open(script, "wb") as f:
            f.write(data)
        out = subprocess.run([REPLAYER, script, "3", "3", "108561", str(0xabcdef01)], check=True,
                             capture_output=True, text=True).stdout
        lines = out.splitlines()
        self.assertIn("note: replay: loaded a script of 6 ticks", lines)
        self.assertIn("seed 12345", lines)  # a load: the seed is not touched
        self.assertIn("note: replay: started at recorder tick 40", lines)
        ticks = [l for l in lines if l.startswith("tick ")]
        self.assertEqual(len(ticks), 8)
        for c, line in enumerate(ticks[:6], 1):
            st = window[c - 1].start
            want = "forced view %d planet %d speed %d paused %d init 0 anim %d" % (
                st["view_mode"], st["current_planet"], st["speed"], st["paused"], st["anim"])
            self.assertIn(want, line, line)
            # the battle multiplier follows the recorded speed as SetGameSpeed sets it
            battle = {1: 1, 4: 2, 16: 4}.get(st["speed"], 7)
            self.assertIn("anim %d battle %d rng" % (st["anim"], battle), line)
            self.assertIn("battle 7", line.split(" | after ")[1])
            # the recording ran 3 screen frames before each tick; 1 already ran. Before
            # tick 5 (colony screen) the recorded mouse is due after that frame: the pass
            # runs nothing until the message loop took it (keys are not handed over)
            # the mouse move and the right-click were read in one pass (same frame and clock):
            # the message loop takes both before the screens run
            keys = ("| pass runs 0 frames 0 ticks | key 200 0 10c01b9 | same pass "
                    "| key 204 2 10c01b9 ") if c == 5 else ""
            # and the pass after it runs one frame only, as a real-time game would
            run = "1 frames 0 ticks" if c == 5 else "2 frames 1 ticks"
            self.assertTrue(line.startswith("tick %d: %s| pass runs %s | forced" % (c, keys, run)), line)
            if " | switch to " in line:  # the mouse due after 1 frame stops the switch's frames there;
                # tick 6 was recorded during a screen animation, so it runs during the switch
                self.assertIn(" | switching: | pass runs %d frames %d ticks" % (1 if c == 4 else 3, c == 5), line)
            cmd = window[c - 1].commands[0].data.hex() if window[c - 1].commands else ""
            self.assertTrue(line.split(" | switch to")[0].endswith("queued %d cmd %s" % (len(cmd) // 2 if cmd else 0, cmd)),
                            line)
        # the screen gets its own values back, except a pause the simulation made itself
        self.assertIn("after view 7 planet 99 speed 2 paused 1 init 0 anim 0", ticks[0])
        self.assertIn("after view 6 planet 99 speed 2 paused 1 init 0 anim 0", ticks[2])
        # screens follow the recording (views 2 2 6 2 3 2): each switch, colony screens
        # included, happens after the tick before the recording shows it
        self.assertEqual([(i + 1, l.split(" | switch to ")[1]) for i, l in enumerate(ticks) if " | switch" in l],
                         [(1, "view 2 planet 0"), (2, "view 6 planet 0"), (3, "view 2 planet 0"),
                          (4, "view 3 planet 15"), (5, "view 2 planet 15")])
        # streams screen code drew from before a tick get the state the tick started
        # with: the step's state, or the state before the tick's own first draw;
        # scenery (stream 12) is left alone
        # 0x3000 + recorder tick 44; streams 4 and 12 kept what the held step before set
        # (the recording's states at tick 42's step), then 4 changed with no draw: forced
        self.assertIn("rng3 302c rng4 402c rng12 c02a |", ticks[3])
        # and keep getting it for STREAM_CARRY_TICKS after (recorder tick 45)
        self.assertIn("rng3 302d rng4 abcd rng12 c02a |", ticks[4])
        self.assertIn("note: replay: switching to screen 6", lines)
        self.assertIn("note: replay: opening the colony screen of planet 15", lines)
        # after the script the game runs by itself: nothing forced, screen commands kept
        self.assertIn("forced view 2 planet 15 speed 2 paused 1", ticks[6])
        self.assertTrue(ticks[6].endswith("queued 5 cmd "), ticks[6])
        self.assertIn("note: replay: finished after 6 ticks; the game goes on by itself", lines)
        # a tick with held state carries it and every stream; the step puts the streams back
        self.assertIn(ig2rec.RPL_HELD.pack(ig2rec.HELD_MEMBERS, 3, 0, 0x20), data)
        # and the step puts the member hit points back into the unit, and again at every
        # later step (the fake game clears them after each)
        self.assertEqual(out.count(" | held members 2b 64"), 5)
        # the guard post read goes with the tick after the step that made it, once
        self.assertEqual(out.count(" | guard post read 7a 7c ok 1"), 1)
        self.assertIn(ig2rec.RPL_HELD.pack(ig2rec.HELD_STREAMS, 0, 0, 84) + struct.pack("<21I", *rec.ticks[1].rng_streams),
                      data)
        # the script carries the ground object's bytes as the recording allocated it,
        # and the replayer puts them into the game's next new object (once)
        self.assertIn("note: replay: with 1 new ground objects", lines)
        self.assertIn(" | new object cd 81 rand 5eed1234 |", ticks[0])
        self.assertEqual(sum(" | new object " in l for l in ticks), 1)

    def test_replay_refuses_a_different_save(self):
        rec = ig2rec.load(self.files["replay"])
        data, _, _ = ig2rec.build_script(rec)
        script = os.path.join(self.tmp.name, "replay2.rpl")
        with open(script, "wb") as f:
            f.write(data)
        out = subprocess.run([REPLAYER, script, "3", "3", "108561", "1"], check=True,
                             capture_output=True, text=True).stdout
        self.assertIn("not replaying: save slot 3 is not the file the recording loaded", out)
        self.assertIn("| forced view 7 planet 99 speed 2 paused 1", out)

    def test_new_game_script_forces_the_seed(self):
        rec = ig2rec.load(self.files["base"])
        data, g, _ = ig2rec.build_script(rec)
        script = os.path.join(self.tmp.name, "new.rpl")
        with open(script, "wb") as f:
            f.write(data)
        out = subprocess.run([REPLAYER, script, "1", "0", "0", "0"], check=True,
                             capture_output=True, text=True).stdout
        self.assertIn("seed 777", out)
        self.assertIn("note: replay: started at recorder tick 40", out)

    def test_diff_different_lengths(self):
        code, out = run("diff", self.files["base"], self.files["ticks"])
        self.assertEqual(code, 0)
        self.assertIn("no difference in the 5 ticks both have (A has 5, B has 6)", out)


if __name__ == "__main__":
    unittest.main()


class HeldToleranceTests(unittest.TestCase):
    """`held` lets unit matrix floats differ by a few ulps of 1.0, nothing else."""

    @staticmethod
    def obj(**words):
        b = bytearray(ig2rec.PLANET_OBJECT_SIZE if hasattr(ig2rec, "PLANET_OBJECT_SIZE") else 0x290)
        for off, v in words.items():
            struct.pack_into("<f", b, int(off[1:], 16), v)
        return bytes(b)

    def test_matrix_floats(self):
        f = lambda x: struct.unpack("<I", struct.pack("<f", x))[0]
        self.assertEqual(ig2rec.float_ulps(f(1.0), f(1.0 - 2 ** -23)), 1)
        self.assertLess(ig2rec.float_ulps(f(1e-3), f(1e-3 + 2 ** -23)), 1.01)  # judged at 1.0's scale
        a = self.obj(o4c=1.0, o28=1e-3)
        near = self.obj(o4c=1.0 - 3 * 2 ** -24, o28=1e-3 + 2 ** -23)
        far = self.obj(o4c=1.0 - 2 ** -16)
        self.assertEqual(ig2rec.held_same(ig2rec.HELD_OBJECT, a, a, 4), 0)
        self.assertEqual(ig2rec.held_same(ig2rec.HELD_OBJECT, a, near, 4), 1)
        self.assertEqual(ig2rec.held_same(ig2rec.HELD_OBJECT, a, near, 0), 2)
        self.assertEqual(ig2rec.held_same(ig2rec.HELD_OBJECT, a, far, 4), 2)

    def test_other_fields_exact(self):
        a, b = self.obj(o150=5.0), self.obj(o150=5.0000005)  # outside the matrices
        self.assertEqual(ig2rec.held_same(ig2rec.HELD_OBJECT, a, b, 1000), 2)
        self.assertEqual(ig2rec.held_same(ig2rec.HELD_MEMBERS, b"\0" * 4, b"\1" * 4, 1000), 2)


class RecordedPassTests(unittest.TestCase):
    """Version 14: a tick's recorded main-loop passes go into the script when whole."""

    @staticmethod
    def tick(n, frames, *passes):
        t = ig2rec.Tick(tick=n, values={}, rng_streams=(), data_hash=0, changed=[])
        t.start = {"frames": frames}
        t.passes = [ig2rec.Pass(0, n - 1 if p[2] is None else p[2], 0, p[0], p[1]) for p in passes]
        return t

    def test_groups(self):
        # passes that start after tick 9: two frames, then three frames and tick 10
        t10 = self.tick(10, 5, (2, 0, None), (3, 1, None))
        groups = ig2rec.recorded_passes(type("R", (), {"ticks": [t10]})())
        self.assertEqual([(p.frames, p.ticks) for p in ig2rec.tick_passes(groups, t10)], [(2, 0), (3, 1)])
        # frames that do not add up, or a group that does not end in the tick: none
        t11 = self.tick(11, 4, (2, 0, None), (3, 1, None))
        t12 = self.tick(12, 2, (2, 0, None))
        groups = ig2rec.recorded_passes(type("R", (), {"ticks": [t11, t12]})())
        self.assertEqual(ig2rec.tick_passes(groups, t11), [])
        self.assertEqual(ig2rec.tick_passes(groups, t12), [])
