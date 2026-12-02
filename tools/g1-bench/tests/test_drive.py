import unittest

from drive import load_queries, run_slots, shareaza_magnet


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


class HelpersTest(unittest.TestCase):
    def test_load_queries_skips_comments_and_blanks(self):
        import os
        import tempfile
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "q.txt")
            with open(path, "w", encoding="utf-8") as f:
                f.write("# c\n\nlinux iso\n  debian  \n")
            self.assertEqual(load_queries(path), ["linux iso", "debian"])

    def test_magnet_url_encodes(self):
        self.assertEqual(shareaza_magnet("linux iso"), "magnet:?kt=linux%20iso")


if __name__ == "__main__":
    unittest.main()
