import contextlib
import io
import json
import os
import re
import struct
import tempfile
import unittest

import benchfmt
import gnutella as g
import report

PEER = "198.51.100.1"
T0 = 1_000_000


def muid(n):
    return bytes([n]) * 16


def msg_raw(mtype, payload, guid):
    return guid + bytes([mtype, 1, 0]) + struct.pack("<I", len(payload)) + payload


def query(t, text, n, peer=PEER):
    payload = b"\0\0" + text.encode() + b"\0"
    return benchfmt.Message(t, benchfmt.TO | benchfmt.TCP | benchfmt.IPV4, peer, 6346,
                            msg_raw(g.QUERY, payload, muid(n)))


def hit_payload(results, host, port=6346, push=False, vendor=b"RAZA"):
    body = b""
    for idx, (name, size, sha) in enumerate(results):
        ext = b"urn:sha1:" + sha.encode() if sha else b""
        body += struct.pack("<II", idx, size) + name.encode() + b"\0" + ext + b"\0"
    trailer = vendor + bytes([2, 1 if push else 0, 1])
    return (bytes([len(results)]) + struct.pack("<H", port) + bytes(host)
            + struct.pack("<I", 100) + body + trailer + b"\xaa" * 16)


def hit(t, n, results, host=1, udp=False, push=False, payload=None):
    if payload is None:
        payload = hit_payload(results, (192, 0, 2, host), push=push)
    flags = (benchfmt.UDP if udp else benchfmt.TCP) | benchfmt.IPV4
    return benchfmt.Message(t, flags, PEER, 6346, msg_raw(g.HIT, payload, muid(n)))


def trace(*records, truncated=0, damaged=0, spans=0):
    return benchfmt.TraceRead(list(records), truncated, damaged, spans)


SLOT = [{"query": "Linux ISO", "start_ms": T0, "end_ms": T0 + 60_000}]
SHA_A = "A" * 32


def cell_row(text, label):
    for line in text.splitlines():
        if line.startswith("| %s |" % label):
            return [c.strip() for c in line.strip("|").split("|")][1:]
    raise AssertionError("no row %r in report" % label)


class ReportTest(unittest.TestCase):
    def test_grouping(self):
        sh = trace(query(T0 + 100, "linux iso", 1), query(T0 + 200, "LINUX  ISO", 2),
                   hit(T0 + 1100, 1, [("a.iso", 5, SHA_A)]),
                   hit(T0 + 2100, 2, [("b.iso", 6, None)], host=2, udp=True))
        gt = trace(query(T0 + 100, "linux iso", 3), hit(T0 + 600, 3, [("a.iso", 5, SHA_A)]))
        text = report.build_report(sh, gt, SLOT, [])
        self.assertEqual(cell_row(text, "sends"), ["2", "1"])
        self.assertEqual(cell_row(text, "hits"), ["2", "1"])
        self.assertEqual(cell_row(text, "hits by transport (TCP / UDP)"), ["1 / 1", "1 / 0"])
        self.assertEqual(cell_row(text, "time to first hit (s)"), ["1.0", "0.5"])
        self.assertEqual(cell_row(text, "hits per 10 s window"), ["2", "1"])

    def test_unmatched(self):
        sh = trace(query(T0 + 100, "linux iso", 1), query(T0 + 200, "", 2))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "unmatched queries"), ["1", "0"])
        self.assertEqual(cell_row(text, "sends"), ["1", "0"])

    def test_query_outside_slot_ignored(self):
        sh = trace(query(T0 - 1, "linux iso", 1), query(T0 + 60_000, "linux iso", 2))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "sends"), ["0", "0"])
        self.assertEqual(cell_row(text, "unmatched queries"), ["0", "0"])

    def test_distinct_files(self):
        sh = trace(query(T0, "linux iso", 1),
                   hit(T0 + 10, 1, [("a.iso", 5, SHA_A)], host=1),
                   hit(T0 + 20, 1, [("A.ISO", 5, SHA_A)], host=2, push=True))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "distinct files"), ["1", "0"])
        self.assertEqual(cell_row(text, "distinct hosts"), ["2", "0"])
        self.assertEqual(cell_row(text, "firewalled hosts"), ["1", "0"])

    def test_files_without_sha1_by_name_and_size(self):
        sh = trace(query(T0, "linux iso", 1),
                   hit(T0 + 10, 1, [("A.iso", 5, None), ("a.ISO", 5, None), ("a.iso", 6, None)]))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "distinct files"), ["2", "0"])

    def test_ratio_na(self):
        sh = trace(query(T0, "linux iso", 1), hit(T0 + 10, 1, [("a", 5, SHA_A)]))
        gt = trace(query(T0, "linux iso", 2))
        text = report.build_report(sh, gt, SLOT, [])
        self.assertEqual(cell_row(text, "ratio files (Shareaza / gtk-gnutella)")[0], "n/a")
        self.assertEqual(cell_row(text, "ratio hosts (Shareaza / gtk-gnutella)")[0], "n/a")
        self.assertEqual(cell_row(text, "time to first hit (s)"), ["0.0", "n/a"])

    def test_ratio_value(self):
        sh = trace(query(T0, "linux iso", 1),
                   hit(T0 + 10, 1, [("a", 5, SHA_A), ("b", 6, None)]))
        gt = trace(query(T0, "linux iso", 2), hit(T0 + 10, 2, [("a", 5, SHA_A)]))
        text = report.build_report(sh, gt, SLOT, [])
        self.assertEqual(cell_row(text, "ratio files (Shareaza / gtk-gnutella)")[0], "2.00")

    def test_malformed_counted(self):
        bad = hit(T0 + 5, 1, None, payload=hit_payload([("a", 5, None)], (192, 0, 2, 1))[:20])
        sh = trace(query(T0, "linux iso", 1), bad, hit(T0 + 10, 1, [("b", 6, SHA_A)]))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "hits"), ["1", "0"])
        self.assertEqual(cell_row(text, "malformed messages"), ["1", "0"])

    def test_session_integrity_fields(self):
        sh = trace(benchfmt.Annotation(T0, "start\tShareaza\t2.7.11.7"),
                   benchfmt.Annotation(T0 + 1, "stop\t3\t300"),
                   benchfmt.Annotation(T0 + 2, "start\tShareaza\t2.7.11.7"),
                   benchfmt.Annotation(T0 + 3, "stop\t4\t50"),
                   truncated=7, damaged=40, spans=2)
        gt = trace(benchfmt.Annotation(T0, "dump-disabled\trx"),
                   benchfmt.Annotation(T0, "dump-disabled"))
        text = report.build_report(sh, gt, SLOT, [])
        self.assertEqual(cell_row(text, "truncated bytes"), ["7", "0"])
        self.assertEqual(cell_row(text, "damaged bytes (spans)"), ["40 (2)", "0 (0)"])
        self.assertEqual(cell_row(text, "dropped records / bytes"), ["7 / 350", "0 / 0"])
        self.assertEqual(cell_row(text, "dump disabled"), ["none", "rx, unknown"])
        self.assertIn("incomplete", text.lower())

    def test_complete_capture_not_flagged(self):
        sh = trace(benchfmt.Annotation(T0, "start\tShareaza\t1"),
                   benchfmt.Annotation(T0 + 1, "stop\t0\t0"))
        self.assertNotIn("incomplete", report.build_report(sh, trace(), SLOT, []).lower())

    def test_no_addresses(self):
        ann = "hit\t%s\t192.0.2.9:6346\t-\tshown\t-\tx" % ("ab" * 16)
        sh = trace(query(T0, "linux iso", 1), hit(T0 + 10, 1, [("a", 5, SHA_A)], host=33),
                   benchfmt.Annotation(T0 + 11, ann),
                   benchfmt.Annotation(T0 + 12, "dump-disabled\ttx"))
        gt = trace(query(T0, "linux iso", 2, peer="2001:db8::5"),
                   hit(T0 + 10, 2, [("a", 5, SHA_A)], host=34))
        text = report.build_report(sh, gt, SLOT, ["note"])
        for s in (PEER, "192.0.2.33", "192.0.2.34", "192.0.2.9", "2001:db8", "ab" * 16):
            self.assertNotIn(s, text)
        self.assertIsNone(re.search(r"[0-9a-fA-F]{32}", text))
        self.assertIsNone(re.search(r"\d+\.\d+\.\d+\.\d+", text))

    def test_dispositions(self):
        def ann(d):
            return benchfmt.Annotation(T0, "hit\t%s\t192.0.2.9:1\t-\t%s\t-\tn" % ("00" * 16, d))
        sh = trace(ann("shown"), ann("shown"), ann("shown"), ann("bogus"))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "shown"), ["3"])
        self.assertEqual(cell_row(text, "bogus"), ["1"])
        self.assertEqual(cell_row(text, "filtered"), ["0"])

    def test_notes_first_under_conditions(self):
        text = report.build_report(trace(), trace(), SLOT, ["first", "second"])
        lines = text.splitlines()
        i = lines.index("## Conditions")
        self.assertEqual(lines[i + 2:i + 4], ["- first", "- second"])

    def test_ultrapeers_and_vendors(self):
        vendor_msg = benchfmt.Message(
            T0 + 1, benchfmt.TCP | benchfmt.IPV4, PEER, 6346,
            msg_raw(g.VENDOR, b"LIME" + struct.pack("<HH", 5, 1), muid(7)))
        sh = trace(query(T0, "linux iso", 1, peer="198.51.100.1"),
                   query(T0 + 10, "linux iso", 2, peer="198.51.100.2"),
                   query(T0 + 61_000, "linux iso", 3, peer="198.51.100.1"),
                   vendor_msg, vendor_msg,
                   hit(T0 + 20, 1, [("a", 5, None)]))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "minute 0"), ["2", "0"])
        self.assertEqual(cell_row(text, "minute 1"), ["1", "0"])
        self.assertEqual(cell_row(text, "LIME 5 v1"), ["2", "0"])
        self.assertEqual(cell_row(text, "RAZA (hit)"), ["1", "0"])


class CliTest(unittest.TestCase):
    def test_cli_writes_report(self):
        with tempfile.TemporaryDirectory() as d:
            def write(name, *recs):
                p = os.path.join(d, name)
                with open(p, "wb") as f:
                    f.write(benchfmt.MAGIC + b"".join(recs))
                return p
            sh = write("s.bin", benchfmt.encode_annotation(T0, "start\tShareaza\t1"))
            gt = write("g.bin", benchfmt.encode_annotation(T0, "start\tgtk-gnutella\t1"))
            slots = os.path.join(d, "slots.json")
            with open(slots, "w") as f:
                json.dump(SLOT, f)
            out = os.path.join(d, "r.md")
            rc = report.main(["--shareaza", sh, "--gtkg", gt, "--slots", slots,
                              "--out", out, "--note", "hello"])
            self.assertEqual(rc, 0)
            with open(out, encoding="utf-8") as f:
                self.assertIn("- hello", f.read())

    def test_cli_bad_trace_fails(self):
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stderr(err):
            rc = report.main(["--shareaza", os.path.join(d, "none"), "--gtkg", "x",
                              "--slots", "x", "--out", os.path.join(d, "o")])
        self.assertEqual(rc, 1)


if __name__ == "__main__":
    unittest.main()
