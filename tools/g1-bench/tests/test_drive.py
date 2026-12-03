import contextlib
import io
import json
import os
import tempfile
import unittest

import drive
from drive import load_queries, run_slots, shareaza_magnet, shell_quote


class FakeClock:
    def __init__(self):
        self.ms = 1_000_000

    def now_ms(self):
        return self.ms

    def sleep(self, seconds):
        self.ms += int(seconds * 1000)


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


class OrderTest(unittest.TestCase):
    def test_both_starters_run_before_the_sleep(self):
        clock = FakeClock()
        events = []
        run_slots(["a", "b"], 10, lambda q: events.append(("g", q)),
                  lambda q: events.append(("s", q)), clock.now_ms,
                  lambda n: (events.append(("sleep", n)), clock.sleep(n)))
        self.assertEqual(events, [("g", "a"), ("s", "a"), ("sleep", 10),
                                  ("g", "b"), ("s", "b"), ("sleep", 10)])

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
        def run(queries, spacing, g, s, now, sleep, slots):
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
        def run(queries, spacing, g, s, now, sleep, slots):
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
