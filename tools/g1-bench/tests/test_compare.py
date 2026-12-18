"""compare.py: a baseline session and a candidate session, each run beside gtk-gnutella.

The rules, from issues #151 and #152 and the acceptance criteria in the README (section 8):
  1. Queries are matched by word set; a query in one session only is listed, not paired.
  2. A query has a ratio in a session only when both clients sent it and gtk-gnutella's
     count is above zero; Shareaza's zero beside gtk-gnutella's count is a ratio of 0.
  3. A query's change is the candidate's ratio less the baseline's, both to two decimals, and
     exists only when both ratios do.
  4. A different spacing, different --setting lines or a different gtk-gnutella version is an
     incompatible setting, and the verdict is inconclusive. The --note lines are not compared.
  5. An incomplete capture in either session makes the verdict inconclusive.
  6. Fewer than 8 queries with a hosts ratio in both sessions make the verdict inconclusive.
  7. Otherwise a median hosts change below -0.15 is a regression, and anything else a pass.
     The files ratio is reported beside it and does not decide.
  8. Each client's summary is shown for both sessions.
  9. A session where Shareaza has more than 2 late slots fails the pacing check, and the
     verdict is inconclusive (issue #211).
"""

import contextlib
import io
import json
import os
import tempfile
import unittest

import compare

SH, GT = "Shareaza", "gtk-gnutella"
QUERIES = ["q%d word" % i for i in range(10)]


def client(sends=3, hosts=4, files=None, results=None, first_hit_s=1.0):
    files = hosts if files is None else files
    results = files if results is None else results
    return {"sends": sends, "hosts": hosts, "files": files, "results": results,
            "first_hit_s": first_hit_s if results else None}


def session(pairs, spacing=125, settings=("both firewalled",), gtk_version="1.3.2",
            complete=True, gtk_complete=True, queries=None, notes=(), late_slots=0):
    """A report.py --json document. `pairs` holds (Shareaza, gtk-gnutella) client metrics."""
    queries = QUERIES if queries is None else queries
    slots = []
    for i, (sh, gt) in enumerate(pairs):
        start = 1_000_000 + i * spacing * 1000
        slots.append({"query": queries[i], "start_ms": start, "end_ms": start + spacing * 1000,
                      SH: sh, GT: gt})
    return {"format": compare.FORMAT, "notes": list(notes), "settings": list(settings),
            "versions": {SH: ["2.7.11.10"], GT: [gtk_version]},
            "complete": {SH: complete, GT: gtk_complete}, "slots": slots,
            "summary": {SH: {"sent": len(pairs), "first_hit_s": 1.0, "with_hit": len(pairs),
                             "empty": 0, "slots": len(pairs), "late_slots": late_slots},
                        GT: {"sent": len(pairs), "first_hit_s": 2.0, "with_hit": len(pairs),
                             "empty": 0, "slots": len(pairs), "late_slots": 0}}}


def hosts(*pairs):
    """Sessions whose queries have these (Shareaza, gtk-gnutella) host counts."""
    return [(client(hosts=s), client(hosts=g)) for s, g in pairs]


def row(result, query):
    for r in result["queries"]:
        if r["query"] == query:
            return r
    raise AssertionError("no row for %r" % query)


class MatchingTest(unittest.TestCase):
    def test_queries_match_by_word_set(self):
        base = session(hosts((4, 4)), queries=["linux iso"])
        cand = session(hosts((4, 4)), queries=["ISO  Linux"])
        result = compare.compare(base, cand)
        self.assertEqual(len(result["queries"]), 1)
        self.assertEqual(row(result, "linux iso")["hosts_change"], 0.0)

    def test_query_in_one_session_only_is_listed_not_paired(self):
        base = session(hosts((4, 4)), queries=["alpha"])
        cand = session(hosts((4, 4), (2, 4)), queries=["alpha", "beta"])
        result = compare.compare(base, cand)
        self.assertEqual([r["query"] for r in result["queries"]], ["alpha"])
        self.assertIn("query only in the candidate: beta", result["conditions"])


class RatioTest(unittest.TestCase):
    def test_zero_denominator_has_no_ratio(self):
        result = compare.compare(session(hosts((3, 0))), session(hosts((3, 4))))
        r = row(result, QUERIES[0])
        self.assertIsNone(r["hosts"]["baseline"])
        self.assertEqual(r["hosts"]["candidate"], 0.75)
        self.assertIsNone(r["hosts_change"])

    def test_shareaza_zero_is_a_ratio_of_zero(self):
        result = compare.compare(session(hosts((0, 4))), session(hosts((2, 4))))
        self.assertEqual(row(result, QUERIES[0])["hosts"]["baseline"], 0.0)
        self.assertEqual(row(result, QUERIES[0])["hosts_change"], 0.5)

    def test_a_query_a_client_did_not_send_is_an_invalid_slot(self):
        base = session([(client(sends=0, hosts=0), client(hosts=4))])
        result = compare.compare(base, session(hosts((4, 4))))
        self.assertIsNone(row(result, QUERIES[0])["hosts"]["baseline"])
        self.assertIn("baseline: Shareaza sent nothing for %s" % QUERIES[0], result["conditions"])

    def test_missing_gtkg_send_is_an_invalid_slot(self):
        cand = session([(client(hosts=4), client(sends=0, hosts=0))])
        result = compare.compare(session(hosts((4, 4))), cand)
        self.assertIsNone(row(result, QUERIES[0])["hosts"]["candidate"])
        self.assertIn("candidate: gtk-gnutella sent nothing for %s" % QUERIES[0],
                      result["conditions"])

    def test_files_ratio_is_reported_apart(self):
        base = session([(client(hosts=4, files=10), client(hosts=4, files=20))])
        cand = session([(client(hosts=4, files=30), client(hosts=4, files=20))])
        r = row(compare.compare(base, cand), QUERIES[0])
        self.assertEqual((r["files"]["baseline"], r["files"]["candidate"]), (0.5, 1.5))
        self.assertEqual(r["files_change"], 1.0)


class VerdictTest(unittest.TestCase):
    EIGHT = [(4, 4)] * 8

    def test_pass(self):
        result = compare.compare(session(hosts(*self.EIGHT)), session(hosts(*self.EIGHT)))
        self.assertEqual((result["verdict"], result["paired"]), ("pass", 8))

    def test_a_drop_of_exactly_the_tolerance_passes(self):
        base = session(hosts(*[(20, 20)] * 8))
        cand = session(hosts(*[(17, 20)] * 8))
        result = compare.compare(base, cand)
        self.assertEqual(result["median_hosts_change"], -0.15)
        self.assertEqual(result["verdict"], "pass")

    def test_a_larger_drop_is_a_regression(self):
        base = session(hosts(*[(100, 100)] * 8))
        cand = session(hosts(*[(84, 100)] * 8))
        result = compare.compare(base, cand)
        self.assertEqual(result["median_hosts_change"], -0.16)
        self.assertEqual(result["verdict"], "regression")

    def test_a_median_between_hundredths_keeps_its_third_decimal(self):
        # Four queries lose 0.15 and four lose 0.16: the median, -0.155, is below -0.15.
        base = session(hosts(*[(100, 100)] * 8))
        cand = session(hosts(*([(85, 100)] * 4 + [(84, 100)] * 4)))
        result = compare.compare(base, cand)
        self.assertEqual(result["median_hosts_change"], -0.155)
        self.assertEqual(result["verdict"], "regression")
        self.assertIn("| hosts ratio (decides) | 8 | -0.155 |", compare.render(result))

    def test_a_median_of_exactly_the_tolerance_from_two_changes_passes(self):
        # Four queries lose 0.14 and four lose 0.16: the median is -0.15.
        base = session(hosts(*[(100, 100)] * 8))
        cand = session(hosts(*([(86, 100)] * 4 + [(84, 100)] * 4)))
        result = compare.compare(base, cand)
        self.assertEqual(result["median_hosts_change"], -0.15)
        self.assertEqual(result["verdict"], "pass")

    def test_the_median_decides_not_the_mean(self):
        # Five queries unchanged and three that lost everything: the median is 0.
        base = session(hosts(*[(4, 4)] * 8))
        cand = session(hosts(*([(4, 4)] * 5 + [(0, 4)] * 3)))
        self.assertEqual(compare.compare(base, cand)["verdict"], "pass")

    def test_files_do_not_decide(self):
        pairs = [(client(hosts=4, files=1), client(hosts=4, files=10))] * 8
        base = session([(client(hosts=4, files=10), client(hosts=4, files=10))] * 8)
        result = compare.compare(base, session(pairs))
        self.assertEqual(result["median_files_change"], -0.9)
        self.assertEqual(result["verdict"], "pass")

    def test_seven_paired_queries_are_inconclusive(self):
        seven = hosts(*[(4, 4)] * 7 + [(4, 0)])
        result = compare.compare(session(hosts(*self.EIGHT)), session(seven))
        self.assertEqual((result["verdict"], result["paired"]), ("inconclusive", 7))
        self.assertIn("7 queries with a hosts ratio in both sessions, 8 needed",
                      result["reasons"])

    def test_incompatible_spacing(self):
        result = compare.compare(session(hosts(*self.EIGHT)),
                                 session(hosts(*self.EIGHT), spacing=130))
        self.assertEqual(result["verdict"], "inconclusive")
        self.assertIn("spacing differs: 125 s against 130 s", result["reasons"])

    def test_incompatible_settings(self):
        result = compare.compare(session(hosts(*self.EIGHT)),
                                 session(hosts(*self.EIGHT), settings=["both reachable"]))
        self.assertEqual(result["verdict"], "inconclusive")
        self.assertIn("settings differ: both firewalled against both reachable", result["reasons"])

    def test_notes_are_not_compared(self):
        result = compare.compare(session(hosts(*self.EIGHT), notes=["session 1, evening"]),
                                 session(hosts(*self.EIGHT), notes=["session 2, an incident"]))
        self.assertEqual(result["verdict"], "pass")

    def test_incompatible_gtkg_version(self):
        result = compare.compare(session(hosts(*self.EIGHT)),
                                 session(hosts(*self.EIGHT), gtk_version="1.3.3"))
        self.assertEqual(result["verdict"], "inconclusive")
        self.assertIn("gtk-gnutella version differs: 1.3.2 against 1.3.3", result["reasons"])

    def test_incomplete_capture(self):
        result = compare.compare(session(hosts(*self.EIGHT), complete=False),
                                 session(hosts(*self.EIGHT)))
        self.assertEqual(result["verdict"], "inconclusive")
        self.assertIn("baseline: the Shareaza capture is incomplete", result["reasons"])

    def test_three_late_slots_fail_the_pacing_check(self):
        result = compare.compare(session(hosts(*self.EIGHT)),
                                 session(hosts(*self.EIGHT), late_slots=3))
        self.assertEqual(result["verdict"], "inconclusive")
        self.assertIn("candidate: Shareaza fails the pacing check (3 late slots)",
                      result["reasons"])

    def test_two_late_slots_pass_the_pacing_check(self):
        result = compare.compare(session(hosts(*self.EIGHT), late_slots=2),
                                 session(hosts(*self.EIGHT), late_slots=2))
        self.assertEqual(result["verdict"], "pass")

    def test_incomplete_gtkg_capture(self):
        result = compare.compare(session(hosts(*self.EIGHT)),
                                 session(hosts(*self.EIGHT), gtk_complete=False))
        self.assertEqual(result["verdict"], "inconclusive")
        self.assertIn("candidate: the gtk-gnutella capture is incomplete", result["reasons"])


class RenderTest(unittest.TestCase):
    def test_report_shows_verdict_rows_and_summaries(self):
        base = session(hosts(*[(4, 4)] * 8))
        cand = session(hosts(*([(4, 4)] * 7 + [(2, 4)])))
        text = compare.render(compare.compare(base, cand))
        self.assertIn("Verdict: **pass**", text)
        self.assertIn("| %s | 4 / 4 | 2 / 4 | 1.00 | 0.50 | -0.50 |" % QUERIES[7], text)
        self.assertIn("| median time to first hit (s) | 1.0 (n = 8) | 1.0 (n = 8) "
                      "| 2.0 (n = 8) | 2.0 (n = 8) |", text)

    def test_missing_values_show_as_na(self):
        text = compare.render(compare.compare(session(hosts((3, 0))), session(hosts((3, 4)))))
        self.assertIn("| %s | 3 / 0 | 3 / 4 | n/a | 0.75 | n/a |" % QUERIES[0], text)


class CliTest(unittest.TestCase):
    def test_cli_writes_the_comparison(self):
        with tempfile.TemporaryDirectory() as d:
            paths = []
            for name in ("base.json", "cand.json"):
                paths.append(os.path.join(d, name))
                with open(paths[-1], "w", encoding="utf-8") as f:
                    json.dump(session(hosts(*[(4, 4)] * 8)), f)
            out = os.path.join(d, "compare.md")
            rc = compare.main(["--baseline", paths[0], "--candidate", paths[1], "--out", out])
            self.assertEqual(rc, 0)
            with open(out, encoding="utf-8") as f:
                self.assertIn("Verdict: **pass**", f.read())

    def test_cli_names_the_file_of_a_malformed_session(self):
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stderr(err):
            good, bad = os.path.join(d, "good.json"), os.path.join(d, "bad.json")
            with open(good, "w", encoding="utf-8") as f:
                json.dump(session(hosts(*[(4, 4)] * 8)), f)
            broken = session(hosts(*[(4, 4)] * 8))
            del broken["summary"]
            with open(bad, "w", encoding="utf-8") as f:
                json.dump(broken, f)
            rc = compare.main(["--baseline", good, "--candidate", bad,
                               "--out", os.path.join(d, "o.md")])
        self.assertEqual(rc, 1)
        self.assertIn("bad.json", err.getvalue())

    def test_cli_names_the_file_of_invalid_json(self):
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stderr(err):
            bad = os.path.join(d, "cut.json")
            with open(bad, "w", encoding="utf-8") as f:
                f.write('{"format": ')
            rc = compare.main(["--baseline", bad, "--candidate", bad,
                               "--out", os.path.join(d, "o.md")])
        self.assertEqual(rc, 1)
        self.assertIn("cut.json", err.getvalue())

    def test_cli_names_the_file_of_an_incomplete_summary(self):
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stderr(err):
            good, bad = os.path.join(d, "good.json"), os.path.join(d, "short.json")
            doc = session(hosts(*[(4, 4)] * 8))
            with open(good, "w", encoding="utf-8") as f:
                json.dump(doc, f)
            del doc["summary"][GT]["with_hit"]
            with open(bad, "w", encoding="utf-8") as f:
                json.dump(doc, f)
            rc = compare.main(["--baseline", good, "--candidate", bad,
                               "--out", os.path.join(d, "o.md")])
        self.assertEqual(rc, 1)
        self.assertIn("short.json", err.getvalue())

    def test_cli_rejects_a_report_without_pacing(self):
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stderr(err):
            path = os.path.join(d, "v1.json")
            doc = session(hosts(*[(4, 4)] * 8))
            doc["format"] = "g1-bench-report/1"
            with open(path, "w", encoding="utf-8") as f:
                json.dump(doc, f)
            rc = compare.main(["--baseline", path, "--candidate", path,
                               "--out", os.path.join(d, "o.md")])
        self.assertEqual(rc, 1)
        self.assertIn("v1.json", err.getvalue())

    def test_cli_rejects_another_format(self):
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stderr(err):
            path = os.path.join(d, "x.json")
            with open(path, "w", encoding="utf-8") as f:
                json.dump({"format": "other"}, f)
            rc = compare.main(["--baseline", path, "--candidate", path,
                               "--out", os.path.join(d, "o.md")])
        self.assertEqual(rc, 1)
        self.assertIn("not a report.py --json file", err.getvalue())


if __name__ == "__main__":
    unittest.main()
