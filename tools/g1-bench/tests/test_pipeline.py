"""report.py then compare.py on the same sessions (issue #217).

The rule: the hosts and files ratios the session report prints are the ratios the paired
comparison uses, in hundredths rounded half up, so a change at the -0.15 tolerance gets the same
verdict from both. 1 host in 8 is 0.125, which is 0.13 half up; 7 in 25 is 0.28 exactly.
"""

import json
import os
import tempfile
import unittest

import benchfmt
import compare
import report
from tests.test_report import T0, hit, query

SPACING_MS = 100_000
SLOT_MS = 60_000
QUERIES = ["q%d bench" % i for i in range(compare.MIN_PAIRED)]
SLOTS = [{"query": q, "start_ms": T0 + i * SPACING_MS, "end_ms": T0 + i * SPACING_MS + SLOT_MS}
         for i, q in enumerate(QUERIES)]


def session_trace(path, client, version, hosts, first_muid):
    """A complete trace in which the client sends each slot's query over TCP and gets hits from
    `hosts` distinct hosts, one distinct file each."""
    recs = [benchfmt.encode_annotation(T0 - 20_000, "start\t%s\t%s" % (client, version))]
    for i, slot in enumerate(SLOTS):
        n = first_muid + i
        msgs = [query(slot["start_ms"] + 100, slot["query"], n)]
        msgs += [hit(slot["start_ms"] + 1_000 + h, n, [("f%d" % h, 5, None)], host=h)
                 for h in range(1, hosts + 1)]
        recs += [benchfmt.encode_message(m.time_ms, m.outgoing, m.udp, m.addr, m.port, m.raw)
                 for m in msgs]
    recs.append(benchfmt.encode_annotation(SLOTS[-1]["end_ms"] + 1_000, "stop\t0\t0"))
    with open(path, "wb") as f:
        f.write(benchfmt.MAGIC + b"".join(recs))
    return path


def run_report(d, name, sh_hosts, gt_hosts):
    """Writes one session's traces and runs report.py on them. Returns (Markdown, JSON path)."""
    sh = session_trace(os.path.join(d, name + "-sh.bin"), "Shareaza", "2.7.11.10", sh_hosts, 1)
    gt = session_trace(os.path.join(d, name + "-gt.bin"), "gtk-gnutella", "1.3.2", gt_hosts, 101)
    slots = os.path.join(d, name + "-slots.json")
    with open(slots, "w", encoding="utf-8") as f:
        json.dump(SLOTS, f)
    out, data = os.path.join(d, name + ".md"), os.path.join(d, name + ".json")
    rc = report.main(["--shareaza", sh, "--gtkg", gt, "--slots", slots, "--out", out,
                      "--json", data, "--setting", "both firewalled"])
    if rc != 0:
        raise AssertionError("report.py failed for %s" % name)
    with open(out, encoding="utf-8") as f:
        return f.read(), data


def ratio_cells(text, key):
    """The Shareaza / gtk-gnutella ratio the report prints for each query, in slot order."""
    label = "| ratio %s (Shareaza / gtk-gnutella) |" % key
    return [line[len(label):].split("|")[0].strip()
            for line in text.splitlines() if line.startswith(label)]


class PipelineTest(unittest.TestCase):
    def test_a_change_at_the_tolerance_gets_one_verdict_from_both_scripts(self):
        # Baseline 7 / 25 = 0.28, candidate 1 / 8 = 0.125: the change is 0.13 - 0.28 = -0.15.
        with tempfile.TemporaryDirectory() as d:
            base_text, base_json = run_report(d, "base", 7, 25)
            cand_text, cand_json = run_report(d, "cand", 1, 8)
            out = os.path.join(d, "compare.md")
            rc = compare.main(["--baseline", base_json, "--candidate", cand_json, "--out", out])
            self.assertEqual(rc, 0)
            with open(out, encoding="utf-8") as f:
                comparison = f.read()

        for key in ("hosts", "files"):
            self.assertEqual(ratio_cells(base_text, key), ["0.28"] * len(QUERIES))
            self.assertEqual(ratio_cells(cand_text, key), ["0.13"] * len(QUERIES))
            for q in QUERIES:
                self.assertIn("| %s | 7 / 25 | 1 / 8 | 0.28 | 0.13 | -0.15 |" % q, comparison)
        self.assertIn("Verdict: **pass**", comparison)
        self.assertIn("| hosts ratio (decides) | 8 | -0.15 |", comparison)


if __name__ == "__main__":
    unittest.main()
