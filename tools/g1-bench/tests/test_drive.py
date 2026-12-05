import contextlib
import io
import json
import os
import tempfile
import unittest

import drive
from drive import load_queries, run_slots, shareaza_magnet, shell_quote, windows_cue


class FakeClock:
    """A wall clock that only moves when `sleep` is called.

    `factor` scales how far a sleep advances it (0.95 is a sleep that runs
    fast against the wall clock); `on_sleep` may step it, e.g. back.
    """

    def __init__(self, factor=1.0, on_sleep=None):
        self.ms = 1_000_000
        self.factor = factor
        self.on_sleep = on_sleep
        self.sleeps = []

    def now_ms(self):
        return self.ms

    def sleep(self, seconds):
        self.sleeps.append(seconds)
        # Always moves by at least 1 ms, so a pacing loop cannot spin forever.
        self.ms += max(1, round(seconds * 1000 * self.factor))
        if self.on_sleep:
            self.on_sleep(self)


class SlotsTest(unittest.TestCase):
    def test_slots(self):
        clock = FakeClock()
        gtkg, shareaza = [], []
        slots = run_slots(["a", "b", "c"], 10, gtkg.append, shareaza.append,
                          clock.now_ms, clock.sleep)
        self.assertEqual(gtkg, ["a", "b", "c"])
        self.assertEqual(shareaza, ["a", "b", "c"])
        self.assertEqual([s["query"] for s in slots], ["a", "b", "c"])
        for s in slots:
            self.assertEqual(s["end_ms"] - s["start_ms"], 10_000)
        self.assertEqual([s["start_ms"] for s in slots],
                         [1_000_000, 1_010_000, 1_020_000])


class PacingTest(unittest.TestCase):
    def run_it(self, clock, count=4, spacing=100, starter=None):
        return run_slots(["q%d" % i for i in range(count)], spacing,
                         starter or (lambda q: None), lambda q: None,
                         clock.now_ms, clock.sleep)

    def test_fast_sleep_still_gives_full_spacing(self):
        slots = self.run_it(FakeClock(factor=0.95))
        starts = [s["start_ms"] for s in slots]
        self.assertEqual([b - a for a, b in zip(starts, starts[1:])], [100_000] * 3)
        for s in slots:
            self.assertGreaterEqual(s["end_ms"] - s["start_ms"], 100_000)

    def test_clock_stepping_back_still_gives_full_spacing(self):
        def step_back(clock):
            if len(clock.sleeps) == 3:
                clock.ms -= 2000
        slots = self.run_it(FakeClock(on_sleep=step_back), count=2)
        self.assertGreaterEqual(slots[0]["end_ms"] - slots[0]["start_ms"], 100_000)
        self.assertGreaterEqual(slots[1]["start_ms"] - slots[0]["start_ms"], 100_000)

    def test_clock_stepping_forward_ends_the_wait_sooner(self):
        def step_forward(clock):
            if len(clock.sleeps) == 3:
                clock.ms += 2000
        clock = FakeClock(on_sleep=step_forward)
        slots = self.run_it(clock, count=1)
        self.assertEqual(slots[0]["end_ms"] - slots[0]["start_ms"], 100_000)
        self.assertAlmostEqual(sum(clock.sleeps), 98)

    def test_slow_starter_makes_next_slot_start_at_once(self):
        clock = FakeClock()
        def starter(q):
            if q == "q0":
                clock.ms += 130_000  # simulated --manual typing
        slots = self.run_it(clock, count=3, starter=starter)
        self.assertEqual(slots[1]["start_ms"], slots[0]["start_ms"] + 130_000)
        self.assertEqual(slots[2]["start_ms"], slots[1]["start_ms"] + 100_000)

    def test_sleep_is_positive_and_bounded(self):
        clock = FakeClock(factor=0.95)
        self.run_it(clock, spacing=62)
        self.assertTrue(clock.sleeps)
        for n in clock.sleeps:
            self.assertGreater(n, 0)
            self.assertLessEqual(n, drive.STEP)


class CueTest(unittest.TestCase):
    def run_it(self, clock, cue, count=3, spacing=100, cue_at=80, starter=None):
        return run_slots(["q%d" % i for i in range(count)], spacing,
                         starter or (lambda q: None), lambda q: None,
                         clock.now_ms, clock.sleep, cue=cue, cue_at=cue_at)

    def test_cue_fires_once_per_slot_at_cue_time(self):
        clock = FakeClock(factor=0.95)
        fired = []
        slots = self.run_it(clock, lambda q: fired.append((q, clock.now_ms())))
        self.assertEqual([q for q, _ in fired], ["q0", "q1", "q2"])
        for (_, at), slot in zip(fired, slots):
            self.assertGreaterEqual(at - slot["start_ms"], 80_000)
            self.assertLess(at - slot["start_ms"], 85_000)

    def test_cue_time_is_exact_on_a_true_clock(self):
        clock = FakeClock()
        fired = []
        slots = self.run_it(clock, lambda q: fired.append(clock.now_ms()))
        self.assertEqual(fired, [s["start_ms"] + 80_000 for s in slots])

    def test_spacing_and_sleeps_are_kept_with_a_cue(self):
        clock = FakeClock(factor=0.95)
        slots = self.run_it(clock, lambda q: None)
        starts = [s["start_ms"] for s in slots]
        self.assertEqual([b - a for a, b in zip(starts, starts[1:])], [100_000] * 2)
        self.assertTrue(clock.sleeps)
        for s in clock.sleeps:
            self.assertGreater(s, 0)
            self.assertLessEqual(s, drive.STEP)

    def test_slow_starter_makes_the_cue_fire_at_once(self):
        clock = FakeClock()
        fired = []
        def starter(q):
            if q == "q0":
                clock.ms += 90_000
        slots = self.run_it(clock, lambda q: fired.append(clock.now_ms()), count=1,
                            starter=starter)
        self.assertEqual(fired, [slots[0]["start_ms"] + 90_000])


class WindowsCueTest(unittest.TestCase):
    def test_prints_and_launches_without_stdio(self):
        calls = []
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            windows_cue(lambda *a, **kw: calls.append((a, kw)))("find me")
        self.assertEqual(out.getvalue(), "CLOSE NOW: find me\n")
        self.assertEqual(len(calls), 1)
        argv, kw = calls[0]
        self.assertEqual(argv[0][0], "powershell.exe")
        for name in ("stdin", "stdout", "stderr"):
            self.assertEqual(kw[name], drive.subprocess.DEVNULL)

    def test_launch_failure_warns_and_goes_on(self):
        def launch(*a, **kw):
            raise FileNotFoundError("no powershell")
        out, err = io.StringIO(), io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
            windows_cue(launch)("q")
        self.assertIn("CLOSE NOW: q", out.getvalue())
        self.assertIn("no powershell", err.getvalue())


class OrderTest(unittest.TestCase):
    def test_both_starters_run_before_the_sleep(self):
        clock = FakeClock()
        events = []
        run_slots(["a", "b"], 10, lambda q: events.append(("g", q)),
                  lambda q: events.append(("s", q)), clock.now_ms,
                  lambda n: (events.append(("sleep", n)), clock.sleep(n)))
        self.assertEqual(events, [("g", "a"), ("s", "a"), ("sleep", drive.STEP),
                                  ("sleep", drive.STEP),
                                  ("g", "b"), ("s", "b"), ("sleep", drive.STEP),
                                  ("sleep", drive.STEP)])

    def test_completed_slots_survive_a_failure(self):
        clock = FakeClock()
        def boom(q):
            if q == "b":
                raise OSError("x")
        slots = []
        with self.assertRaises(OSError):
            run_slots(["a", "b"], 10, boom, lambda q: None, clock.now_ms, clock.sleep, slots)
        self.assertEqual([s["query"] for s in slots], ["a"])


class QuoteTest(unittest.TestCase):
    def test_plain_query_is_quoted(self):
        self.assertEqual(shell_quote("live concert"), '"live concert"')

    def test_quote_backslash_and_semicolon(self):
        self.assertEqual(shell_quote('a"b\\c;d'), '"a\\"b\\\\c;d"')

    def test_gtkg_command_string(self):
        calls = []
        orig = drive.run_shell
        drive.run_shell = lambda g, d, c: calls.append((g, d, c))
        try:
            drive._gtkg_starter("BIN", "DIR")('live concert')
        finally:
            drive.run_shell = orig
        self.assertEqual(calls, [("BIN", "DIR", 'search add "live concert"')])


class ExeStarterTest(unittest.TestCase):
    def test_argv(self):
        calls = []
        drive._exe_starter("X.exe", lambda argv, **kw: calls.append(argv))("a b")
        self.assertEqual(calls, [["X.exe", "magnet:?kt=a%20b"]])


class HelpersTest(unittest.TestCase):
    def test_load_queries_skips_comments_and_blanks(self):
        import os
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "q.txt")
            with open(path, "w", encoding="utf-8") as f:
                f.write("# c\n\nlinux iso\n  debian  \n")
            self.assertEqual(load_queries(path), ["linux iso", "debian"])

    def test_load_queries_rejects_duplicate_word_set(self):
        import os
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "q.txt")
            with open(path, "w", encoding="utf-8") as f:
                f.write("linux iso\ndebian\nISO  Linux\n")
            with self.assertRaisesRegex(ValueError, "same words"):
                load_queries(path)

    def test_magnet_encodes_reserved_and_non_ascii(self):
        self.assertEqual(shareaza_magnet("a&b#c+d"), "magnet:?kt=a%26b%23c%2Bd")
        self.assertEqual(shareaza_magnet("caf\u00e9"), "magnet:?kt=caf%C3%A9")

    def test_magnet_url_encodes(self):
        self.assertEqual(shareaza_magnet("linux iso"), "magnet:?kt=linux%20iso")


class MainTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)
        self.queries = os.path.join(self.dir.name, "q.txt")
        with open(self.queries, "w") as f:
            f.write("a\nb\n")
        self.out = os.path.join(self.dir.name, "sub", "slots.json")
        self.real = drive.run_slots
        self.addCleanup(setattr, drive, "run_slots", self.real)

    def main(self, run, *extra):
        drive.run_slots = run
        err = io.StringIO()
        with contextlib.redirect_stderr(err):
            rc = drive.main(["--queries", self.queries, "--spacing", "60", "--gtkg", "g",
                             "--config-dir", "c", "--manual", "--out", self.out, *extra])
        return rc, err.getvalue()

    @staticmethod
    def completing(count, then=None):
        def run(queries, spacing, g, s, now, sleep, slots, cue, cue_at):
            slots.extend({"query": q, "start_ms": 1, "end_ms": 2} for q in queries[:count])
            if then:
                raise then
        return run

    def test_existing_out_is_refused_before_any_query(self):
        os.makedirs(os.path.dirname(self.out))
        with open(self.out, "w") as f:
            f.write("keep")
        ran = []
        rc, err = self.main(lambda *a: ran.append(1))
        self.assertEqual((rc, ran), (2, []))
        self.assertIn("already exists", err)
        with open(self.out) as f:
            self.assertEqual(f.read(), "keep")

    def test_bad_close_cue_is_refused_before_anything_starts(self):
        for value in ("0", "60", "90", "-5"):
            ran = []
            rc, err = self.main(lambda *a: ran.append(1), "--close-cue", value)
            self.assertEqual(rc, 2, value)
            self.assertEqual(ran, [])
            self.assertIn("--close-cue", err)
            self.assertFalse(os.path.exists(self.out))

    def test_close_cue_reaches_the_run(self):
        seen = {}
        def run(queries, spacing, g, s, now, sleep, slots, cue, cue_at):
            seen.update(cue=cue, cue_at=cue_at)
        rc, _ = self.main(run, "--close-cue", "30")
        self.assertEqual(rc, 0)
        self.assertTrue(callable(seen["cue"]))
        self.assertEqual(seen["cue_at"], 30)

    def test_no_close_cue_means_no_cue(self):
        seen = {}
        def run(queries, spacing, g, s, now, sleep, slots, cue, cue_at):
            seen.update(cue=cue, cue_at=cue_at)
        rc, _ = self.main(run)
        self.assertEqual((rc, seen), (0, {"cue": None, "cue_at": None}))

    def test_duplicate_queries_fail_cleanly(self):
        with open(self.queries, "w") as f:
            f.write("linux iso\niso linux\n")
        ran = []
        rc, err = self.main(lambda *a: ran.append(1))
        self.assertEqual((rc, ran), (1, []))
        self.assertIn("same words", err)
        self.assertNotIn("Traceback", err)

    def test_parent_directory_is_created(self):
        rc, _ = self.main(self.completing(2))
        self.assertEqual(rc, 0)
        with open(self.out) as f:
            self.assertEqual(len(json.load(f)), 2)

    def test_no_completed_slot_writes_nothing(self):
        rc, _ = self.main(self.completing(0, KeyboardInterrupt()))
        self.assertEqual(rc, 130)
        self.assertFalse(os.path.exists(self.out))

    def test_end_of_input_stops_like_ctrl_c(self):
        rc, err = self.main(self.completing(1, EOFError()))
        self.assertNotEqual(rc, 0)
        self.assertNotIn("Traceback", err)
        with open(self.out) as f:
            self.assertEqual(len(json.load(f)), 1)

    def test_write_error_is_reported_and_nonzero(self):
        def run(queries, spacing, g, s, now, sleep, slots, cue, cue_at):
            slots.append({"query": "a", "start_ms": 1, "end_ms": 2})
            os.makedirs(self.out)    # the slots file can no longer be created
        rc, err = self.main(run)
        self.assertNotEqual(rc, 0)
        self.assertIn("slots.json", err)
        self.assertNotIn("Traceback", err)


class QueriesFileTest(unittest.TestCase):
    def test_queries_are_plain_ascii_without_short_numbers(self):
        here = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
        for q in load_queries(os.path.join(here, "queries.txt")):
            self.assertTrue(q.isascii(), q)
            for word in q.split():
                self.assertTrue(word.isalnum(), q)
                self.assertFalse(word.isdigit() and len(word) <= 3, q)


if __name__ == "__main__":
    unittest.main()
