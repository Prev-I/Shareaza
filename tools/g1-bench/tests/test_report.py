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
        self.assertEqual(cell_row(text, "hit messages"), ["2", "1"])
        self.assertEqual(cell_row(text, "hits by transport (TCP / UDP)"), ["1 / 1", "1 / 0"])
        self.assertEqual(cell_row(text, "time to first hit (s)"), ["1.0", "0.5"])
        self.assertEqual(cell_row(text, "hits per 10 s window"), ["2", "1"])

    def test_unmatched(self):
        sha_only = benchfmt.Message(
            T0 + 200, benchfmt.TO | benchfmt.TCP | benchfmt.IPV4, PEER, 6346,
            msg_raw(g.QUERY, b"\0\0\\\0urn:sha1:" + SHA_A.encode() + b"\0", muid(2)))
        sh = trace(query(T0 + 100, "linux iso", 1), sha_only)
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "unmatched queries"), ["1", "0"])
        self.assertEqual(cell_row(text, "sends"), ["1", "0"])

    def test_query_outside_slot_ignored(self):
        two = SLOT + [{"query": "other words", "start_ms": T0 + 60_000, "end_ms": T0 + 120_000}]
        sh = trace(query(T0 - 10_001, "linux iso", 1), query(T0 + 60_000, "linux iso", 2),
                   query(T0 + 60_000, "linux iso", 3))
        text = report.build_report(sh, trace(), two, [])
        self.assertEqual(cell_row(text, "sends"), ["0", "0"])
        self.assertEqual(cell_row(text, "unmatched queries"), ["0", "0"])
        self.assertEqual(text.count("| unmatched queries | 2 | 0 |"), 1)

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

    def test_ratio_rounds_half_up_to_the_hundredth(self):
        # Issue #217: 1 / 8 = 0.125 falls on a half hundredth.
        sh = trace(query(T0, "linux iso", 1), hit(T0 + 10, 1, [("a", 5, SHA_A)]))
        gt = trace(query(T0, "linux iso", 2),
                   *[hit(T0 + 10, 2, [("a", 5, SHA_A)], host=h) for h in range(1, 9)])
        text = report.build_report(sh, gt, SLOT, [])
        self.assertEqual(cell_row(text, "ratio hosts (Shareaza / gtk-gnutella)")[0], "0.13")

    def test_malformed_counted(self):
        bad = hit(T0 + 5, 1, None, payload=hit_payload([("a", 5, None)], (192, 0, 2, 1))[:20])
        sh = trace(query(T0, "linux iso", 1), bad, hit(T0 + 10, 1, [("b", 6, SHA_A)]))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "hit messages"), ["1", "0"])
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
                   benchfmt.Annotation(T0 + 60_000, "stop\t0\t0"))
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
        self.assertIsNone(re.search(r"192\.0\.2\.|198\.51\.100\.|2001:db8", text))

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
        self.assertEqual(cell_row(text, "LIME 5 v1"), ["2", "0", "unanswered"])
        self.assertEqual(cell_row(text, "RAZA (hit)"), ["1", "0"])


class HundredthsTest(unittest.TestCase):
    """report.hundredths is the one rounding of a ratio that report.py prints and compare.py
    decides on (issue #217): a / b in hundredths, half up, None when b is 0."""

    def test_half_hundredths_round_up(self):
        self.assertEqual([report.hundredths(a, 8) for a in (1, 3, 5, 7, 9)],
                         [13, 38, 63, 88, 113])

    def test_exact_and_below_half(self):
        self.assertEqual((report.hundredths(7, 25), report.hundredths(1, 3),
                          report.hundredths(2, 3), report.hundredths(0, 4)), (28, 33, 67, 0))

    def test_zero_denominator_has_no_ratio(self):
        self.assertIsNone(report.hundredths(3, 0))


class FixRoundTest(unittest.TestCase):
    def test_minutes_share_one_origin_and_keep_early_records(self):
        sh = trace(query(T0 + 61_000, "linux iso", 1, peer="198.51.100.2"),
                   query(T0 - 5, "linux iso", 2, peer="198.51.100.3"))
        gt = trace(query(T0 + 70_000, "linux iso", 3, peer="198.51.100.4"))
        text = report.build_report(sh, gt, SLOT, [])
        self.assertEqual(cell_row(text, "minute 0"), ["1", "0"])
        self.assertEqual(cell_row(text, "minute 1"), ["1", "1"])

    def test_minutes_without_slots_use_earliest_message_over_files(self):
        sh = trace(query(T0 + 61_000, "x", 1), query(T0, "x", 2, peer="198.51.100.2"))
        gt = trace(query(T0 + 1_000, "x", 3))
        text = report.build_report(sh, gt, [], [])
        self.assertEqual(cell_row(text, "minute 0"), ["1", "1"])
        self.assertEqual(cell_row(text, "minute 1"), ["1", "0"])

    def test_nated_hosts_with_same_address_stay_distinct(self):
        def pushed(n, guid):
            p = hit_payload([("a", 5, None)], (192, 0, 2, 1), push=True)[:-16] + guid
            return hit(T0 + 10 * n, 1, None, payload=p)
        sh = trace(query(T0, "linux iso", 1), pushed(1, b"\x01" * 16), pushed(2, b"\x02" * 16))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "distinct hosts"), ["2", "0"])
        self.assertEqual(cell_row(text, "firewalled hosts"), ["2", "0"])

    def test_unanswered_vendor_messages(self):
        def vmsg(t, out, peer, sel, mtype=g.VENDOR):
            flags = benchfmt.TCP | benchfmt.IPV4 | (benchfmt.TO if out else 0)
            return benchfmt.Message(t, flags, peer, 6346, msg_raw(
                mtype, b"LIME" + struct.pack("<HH", sel, 1), muid(9)))
        sh = trace(vmsg(T0, False, PEER, 1), vmsg(T0 + 100, False, PEER, 2),
                   vmsg(T0 + 3000, True, PEER, 9, g.VENDOR_STD),
                   vmsg(T0 + 3100, True, "198.51.100.9", 9))
        gt = trace(vmsg(T0, False, PEER, 1))
        text = report.build_report(sh, gt, SLOT, [])
        self.assertEqual(cell_row(text, "LIME 1 v1"), ["1", "1", "answered"])
        self.assertEqual(cell_row(text, "LIME 2 v1"), ["1", "0", "answered"])
        sh = trace(vmsg(T0, False, PEER, 1), vmsg(T0 + 6000, True, PEER, 9),
                   vmsg(T0 + 100, False, PEER, 2), vmsg(T0 + 100, True, "198.51.100.9", 9))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "LIME 1 v1")[2], "unanswered")
        self.assertEqual(cell_row(text, "LIME 2 v1")[2], "unanswered")
        self.assertIn("Heuristic", text)

    def test_one_answered_one_unanswered(self):
        def vmsg(t, out, sel):
            flags = benchfmt.TCP | benchfmt.IPV4 | (benchfmt.TO if out else 0)
            return benchfmt.Message(t, flags, PEER, 6346, msg_raw(
                g.VENDOR, b"LIME" + struct.pack("<HH", sel, 1), muid(9)))
        sh = trace(vmsg(T0, False, 1), vmsg(T0 + 10_000, False, 2), vmsg(T0 + 12_000, True, 9))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "LIME 1 v1")[2], "unanswered")
        self.assertEqual(cell_row(text, "LIME 2 v1")[2], "answered")

    def test_first_hit_uses_earliest_send_of_the_muid_and_is_not_negative(self):
        sh = trace(query(T0 - 2_000, "linux iso", 2), query(T0 + 500, "linux iso", 2),
                   hit(T0 - 1_000, 2, [("a", 5, None)]))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "time to first hit (s)"), ["1.0", "n/a"])
        sh = trace(query(T0 + 500, "linux iso", 2), hit(T0 - 1_000, 2, [("a", 5, None)]))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "time to first hit (s)"), ["0.0", "n/a"])

    def test_sha1_case_insensitive(self):
        sh = trace(query(T0, "linux iso", 1), hit(T0 + 1, 1, [("a", 5, SHA_A)]),
                   hit(T0 + 2, 1, [("b", 6, SHA_A.lower())]))
        self.assertEqual(cell_row(report.build_report(sh, trace(), SLOT, []),
                                  "distinct files"), ["1", "0"])

    def test_dropped_bytes_alone_flag_incomplete(self):
        sh = trace(benchfmt.Annotation(T0, "stop\t0\t12"))
        self.assertIn("incomplete", report.build_report(sh, trace(), SLOT, []))

    def test_versions_deduplicated(self):
        sh = trace(benchfmt.Annotation(T0, "start\tShareaza\t1.2"),
                   benchfmt.Annotation(T0, "start\tShareaza\t1.2"))
        self.assertEqual(cell_row(report.build_report(sh, trace(), SLOT, []),
                                  "client version"), ["1.2", "unknown"])

    def test_window_gap_and_boundary(self):
        sh = trace(query(T0, "linux iso", 1), hit(T0 + 9_999, 1, [("a", 5, None)]),
                   hit(T0 + 20_000, 1, [("b", 5, None)]))
        self.assertEqual(cell_row(report.build_report(sh, trace(), SLOT, []),
                                  "hits per 10 s window")[0], "1, 0, 1")
        sh = trace(query(T0, "linux iso", 1), hit(T0 + 10_000, 1, [("a", 5, None)]))
        self.assertEqual(cell_row(report.build_report(sh, trace(), SLOT, []),
                                  "hits per 10 s window")[0], "0, 1")


class AttributionTest(unittest.TestCase):
    def test_send_before_start_counts(self):
        sh = trace(query(T0 - 3_000, "linux iso", 1))
        self.assertEqual(cell_row(report.build_report(sh, trace(), SLOT, []), "sends")[0], "1")

    def test_send_after_end_counts_until_next_slot(self):
        two = SLOT + [{"query": "other", "start_ms": T0 + 120_000, "end_ms": T0 + 180_000}]
        sh = trace(query(T0 + 90_000, "linux iso", 1), query(T0 + 119_999, "linux iso", 2),
                   query(T0 + 120_000, "linux iso", 3))
        text = report.build_report(sh, trace(), two, [])
        self.assertEqual(cell_row(text, "sends")[0], "2")

    def test_zero_sends_is_a_condition_and_ratios_are_na(self):
        sh = trace(query(T0, "linux iso", 1), hit(T0 + 10, 1, [("a", 5, SHA_A)]))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertIn("- no sends from gtk-gnutella for query 1", text)
        self.assertNotIn("no sends from Shareaza", text)
        self.assertEqual(cell_row(text, "ratio files (Shareaza / gtk-gnutella)")[0], "n/a")
        text = report.build_report(trace(), trace(query(T0, "linux iso", 1)), SLOT, [])
        self.assertIn("- no sends from Shareaza for query 1", text)
        self.assertEqual(cell_row(text, "ratio hosts (Shareaza / gtk-gnutella)")[0], "n/a")

    def test_reprobe_of_earlier_search_is_not_unmatched(self):
        two = SLOT + [{"query": "other", "start_ms": T0 + 60_000, "end_ms": T0 + 120_000}]
        sh = trace(query(T0, "linux iso", 1), query(T0 + 60_000, "other", 2),
                   query(T0 + 70_000, "linux iso", 1), query(T0 + 80_000, "stray", 9))
        text = report.build_report(sh, trace(), two, [])
        self.assertEqual(cell_row(text, "unmatched queries"), ["0", "0"])
        self.assertEqual(text.count("| unmatched queries | 1 | 0 |"), 1)


class HitWindowTest(unittest.TestCase):
    def test_hit_after_the_window_is_counted_apart(self):
        sh = trace(query(T0 + 1_000, "linux iso", 1),
                   hit(T0 + 2_000, 1, [("a", 5, SHA_A), ("b", 6, None)], host=1),
                   hit(T0 + 61_001, 1, [("c", 7, None)], host=2))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "hit messages"), ["1", "0"])
        self.assertEqual(cell_row(text, "hits after the slot"), ["1", "0"])
        self.assertEqual(cell_row(text, "results"), ["2", "0"])
        self.assertEqual(cell_row(text, "distinct files"), ["2", "0"])
        self.assertEqual(cell_row(text, "distinct hosts"), ["1", "0"])
        self.assertEqual(cell_row(text, "hits per 10 s window"), ["1", "none"])

    def test_window_is_relative_to_the_clients_first_send(self):
        sh = trace(query(T0 + 1_000, "linux iso", 1), hit(T0 + 60_999, 1, [("a", 5, None)]),
                   hit(T0 + 61_000, 1, [("b", 5, None)]))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertEqual(cell_row(text, "hit messages")[0], "1")
        self.assertEqual(cell_row(text, "hits after the slot")[0], "1")

    def test_dispositions_are_labelled_results(self):
        text = report.build_report(trace(), trace(), SLOT, [])
        self.assertIn("| disposition | results |", text)


class EarlyEndTest(unittest.TestCase):
    def test_last_start_without_stop_is_flagged(self):
        sh = trace(benchfmt.Annotation(T0, "start\tShareaza\t1"),
                   benchfmt.Annotation(T0 + 1, "stop\t0\t0"),
                   benchfmt.Annotation(T0 + 2, "start\tShareaza\t1"),
                   benchfmt.Annotation(T0 + 70_000, "x"))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertIn("Shareaza capture is incomplete: ended without stop: "
                      "client killed or capture aborted", text)

    def test_stop_after_last_start_is_clean(self):
        sh = trace(benchfmt.Annotation(T0, "start\tShareaza\t1"),
                   benchfmt.Annotation(T0 + 70_000, "stop\t0\t0"))
        self.assertNotIn("without stop", report.build_report(sh, trace(), SLOT, []))

    def test_trace_ending_before_the_last_slot_is_flagged(self):
        sh = trace(benchfmt.Annotation(T0, "start\tShareaza\t1"),
                   benchfmt.Annotation(T0 + 59_999, "stop\t0\t0"))
        text = report.build_report(sh, trace(), SLOT, [])
        self.assertIn("trace ends before the last query's slot", text)

    def test_disabled_cause_is_shown(self):
        gt = trace(benchfmt.Annotation(T0, "dump-disabled\trx\tout-of-step"),
                   benchfmt.Annotation(T0, "dump-disabled\tcapture-error"))
        text = report.build_report(trace(), gt, SLOT, [])
        self.assertEqual(cell_row(text, "dump disabled")[1], "capture-error, rx (out-of-step)")


QK = b"\xc3\x82QK\x44\x01\x02\x03\x04"
QK_PING = b"\xc3\x82QK\x40"


def guess_query(t, text, n, udp=True, ext=QK):
    payload = b"\x80\x00" + text.encode() + b"\0" + ext
    flags = (benchfmt.UDP if udp else benchfmt.TCP) | benchfmt.TO | benchfmt.IPV4
    return benchfmt.Message(t, flags, PEER, 6346, msg_raw(g.QUERY, payload, muid(n)))


def key_ping(t, n, udp=True, ext=QK_PING):
    flags = (benchfmt.UDP if udp else benchfmt.TCP) | benchfmt.TO | benchfmt.IPV4
    return benchfmt.Message(t, flags, PEER, 6346, msg_raw(g.PING, ext, muid(n)))


GUESS_LABEL = "GUESS (key pings / keyed queries / GUESS hits)"
TOTAL_LABEL = "GUESS in the whole trace (key pings / keyed queries / GUESS hits)"


class GuessRowTest(unittest.TestCase):
    def gtk(self):
        return trace(
            key_ping(T0 + 29_000, 20), key_ping(T0 + 30_000, 21),
            guess_query(T0 + 31_000, "linux iso", 30), guess_query(T0 + 32_000, "linux iso", 31),
            guess_query(T0 + 33_000, "linux iso", 32),
            hit(T0 + 35_000, 30, [("a", 5, SHA_A)], udp=True),
            hit(T0 + 36_000, 31, [("b", 6, None)], host=2, udp=True))

    def test_counts_per_slot_and_client(self):
        text = report.build_report(trace(query(T0 + 100, "linux iso", 1)), self.gtk(), SLOT, [])
        self.assertEqual(cell_row(text, GUESS_LABEL), ["0 / 0 / 0", "2 / 3 / 2"])

    def test_keyed_queries_are_also_sends(self):
        text = report.build_report(trace(), self.gtk(), SLOT, [])
        self.assertEqual(cell_row(text, "sends"), ["0", "3"])

    def test_only_udp_traffic_counts(self):
        gt = trace(guess_query(T0 + 1_000, "linux iso", 30, udp=False),
                   key_ping(T0 + 2_000, 20, udp=False),
                   hit(T0 + 3_000, 30, [("a", 5, SHA_A)], udp=False))
        text = report.build_report(trace(), gt, SLOT, [])
        self.assertEqual(cell_row(text, GUESS_LABEL), ["0 / 0 / 0", "0 / 0 / 0"])

    def test_a_malformed_udp_query_counts_as_malformed_only(self):
        flags = benchfmt.UDP | benchfmt.TO | benchfmt.IPV4
        bad = benchfmt.Message(T0 + 1_000, flags, PEER, 6346,
                               msg_raw(g.QUERY, b"\x80\x00linux iso", muid(30)))
        text = report.build_report(trace(), trace(bad), SLOT, [])
        self.assertEqual(cell_row(text, GUESS_LABEL), ["0 / 0 / 0", "0 / 0 / 0"])
        self.assertEqual(cell_row(text, "malformed messages"), ["0", "1"])

    def test_unkeyed_traffic_does_not_count(self):
        gt = trace(guess_query(T0 + 1_000, "linux iso", 30, ext=b""),
                   key_ping(T0 + 2_000, 20, ext=b""),
                   key_ping(T0 + 3_000, 21, ext=b"\xc3\x82QK\x42\x01\x02"),
                   hit(T0 + 4_000, 30, [("a", 5, SHA_A)], udp=True))
        text = report.build_report(trace(), gt, SLOT, [])
        self.assertEqual(cell_row(text, GUESS_LABEL)[1], "0 / 0 / 0")

    def test_a_udp_hit_for_an_unkeyed_guid_is_not_a_guess_hit(self):
        gt = trace(guess_query(T0 + 1_000, "linux iso", 30),
                   query(T0 + 1_500, "linux iso", 40),
                   hit(T0 + 2_000, 40, [("a", 5, SHA_A)], udp=True),
                   hit(T0 + 3_000, 30, [("b", 6, None)], host=2, udp=False))
        text = report.build_report(trace(), gt, SLOT, [])
        self.assertEqual(cell_row(text, GUESS_LABEL)[1], "0 / 1 / 0")

    def test_a_guess_hit_after_the_window_is_not_in_the_row(self):
        gt = trace(guess_query(T0 + 1_000, "linux iso", 30),
                   hit(T0 + 61_001, 30, [("a", 5, SHA_A)], udp=True))
        text = report.build_report(trace(), gt, SLOT, [])
        self.assertEqual(cell_row(text, GUESS_LABEL)[1], "0 / 1 / 0")
        self.assertEqual(cell_row(text, TOTAL_LABEL)[1], "0 / 1 / 1")

    def test_key_pings_belong_to_a_slot_by_time(self):
        two = SLOT + [{"query": "other", "start_ms": T0 + 120_000, "end_ms": T0 + 180_000}]
        gt = trace(key_ping(T0 - 10_001, 1), key_ping(T0 - 10_000, 2),
                   key_ping(T0 + 119_999, 3), key_ping(T0 + 120_000, 4),
                   guess_query(T0 + 1_000, "linux iso", 30),
                   guess_query(T0 + 121_000, "other", 31))
        text = report.build_report(trace(), gt, two, [])
        rows = [line for line in text.splitlines() if line.startswith("| %s |" % GUESS_LABEL)]
        self.assertEqual([r.split("|")[3].strip() for r in rows], ["2 / 1 / 0", "1 / 1 / 0"])
        self.assertEqual(cell_row(text, TOTAL_LABEL)[1], "4 / 2 / 0")

    def test_whole_trace_totals_include_unattributed_sends(self):
        gt = trace(key_ping(T0 - 50_000, 1), guess_query(T0 + 500_000, "stray", 30),
                   hit(T0 + 500_100, 30, [("a", 5, SHA_A)], udp=True))
        text = report.build_report(trace(), gt, SLOT, [])
        self.assertEqual(cell_row(text, GUESS_LABEL)[1], "0 / 0 / 0")
        self.assertEqual(cell_row(text, TOTAL_LABEL), ["0 / 0 / 0", "1 / 1 / 1"])


PUSH_LABEL = "GUESS results in the whole trace (all / from firewalled hosts found only through GUESS)"


def host_hit(t, n, results, servent, udp=True, push=True, address=None):
    """A hit with this many results from the host with this servent GUID byte, at 192.0.2.<address>."""
    payload = hit_payload([("f%d" % i, i, None) for i in range(results)],
                          (192, 0, 2, address or servent), push=push)
    return hit(t, n, None, udp=udp, payload=payload[:-16] + muid(servent))


class GuessOnlyFirewalledTest(unittest.TestCase):
    def counts(self, *hits):
        gt = trace(guess_query(T0 + 1_000, "linux iso", 30), query(T0 + 1_500, "linux iso", 40), *hits)
        return cell_row(report.build_report(trace(), gt, SLOT, []), PUSH_LABEL)

    def test_counts_the_results_of_a_firewalled_host_found_only_through_guess(self):
        self.assertEqual(self.counts(host_hit(T0 + 2_000, 30, 3, 1), host_hit(T0 + 2_100, 30, 2, 2, push=False)),
                         ["0 / 0", "5 / 3"])

    def test_a_hit_that_does_not_say_whether_its_host_is_firewalled_does_not_count(self):
        payload = hit_payload([("f", 1, None)], (192, 0, 2, 1))
        no_flags = payload[:-19] + bytes([2, 0, 0]) + payload[-16:]
        self.assertEqual(self.counts(hit(T0 + 2_000, 30, None, udp=True, payload=no_flags)), ["0 / 0", "1 / 0"])

    def test_a_host_that_also_answered_through_an_ultrapeer_does_not_count(self):
        self.assertEqual(self.counts(host_hit(T0 + 2_000, 30, 3, 1), host_hit(T0 + 9_000, 40, 1, 1, udp=False)),
                         ["0 / 0", "3 / 0"])

    def test_another_host_through_an_ultrapeer_makes_no_difference(self):
        self.assertEqual(self.counts(host_hit(T0 + 2_000, 30, 3, 1), host_hit(T0 + 9_000, 40, 1, 2, udp=False)),
                         ["0 / 0", "3 / 3"])

    def test_a_host_is_known_by_its_servent_guid_and_not_by_its_address(self):
        guess = host_hit(T0 + 2_000, 30, 3, 1, address=7)
        self.assertEqual(self.counts(guess, host_hit(T0 + 9_000, 40, 1, 2, udp=False, address=7)), ["0 / 0", "3 / 3"])
        self.assertEqual(self.counts(guess, host_hit(T0 + 9_000, 40, 1, 1, udp=False, address=8)), ["0 / 0", "3 / 0"])

    def test_only_a_hit_through_an_ultrapeer_is_a_way_to_the_host(self):
        self.assertEqual(self.counts(host_hit(T0 + 2_000, 30, 3, 1), host_hit(T0 + 9_000, 40, 1, 1)),
                         ["0 / 0", "3 / 3"])


class LoadSlotsTest(unittest.TestCase):
    def load(self, slots):
        with tempfile.TemporaryDirectory() as d:
            path = os.path.join(d, "slots.json")
            with open(path, "w") as f:
                json.dump(slots, f)
            return report._load_slots(path)

    def slot(self, query, start, end):
        return {"query": query, "start_ms": start, "end_ms": end}

    def test_accepts_ordered_slots(self):
        slots = [self.slot("a b", 100, 200), self.slot("c", 200, 300)]
        self.assertEqual(self.load(slots), slots)

    def test_rejects_duplicate_word_set(self):
        with self.assertRaisesRegex(ValueError, "same words"):
            self.load([self.slot("Linux iso", 100, 200), self.slot("iso LINUX", 300, 400)])

    def test_rejects_unsorted_slots(self):
        with self.assertRaisesRegex(ValueError, "sorted"):
            self.load([self.slot("a", 300, 400), self.slot("b", 100, 200)])

    def test_rejects_equal_start_times(self):
        with self.assertRaisesRegex(ValueError, "sorted"):
            self.load([self.slot("a", 100, 200), self.slot("b", 100, 300)])

    def test_rejects_end_before_start(self):
        with self.assertRaisesRegex(ValueError, "before its start"):
            self.load([self.slot("a", 300, 200)])


FOUR = [{"query": q, "start_ms": T0 + i * 100_000, "end_ms": T0 + i * 100_000 + 60_000}
        for i, q in enumerate(("alpha one", "beta two", "gamma three", "delta four"))]


def at(slot, ms):
    return FOUR[slot]["start_ms"] + ms


class SummaryTest(unittest.TestCase):
    """Issue #155: per client, the median time to first hit over the searches that had one,
    with its sample size, and the share of the searches sent that found nothing."""

    def test_mixed_sessions(self):
        # Shareaza: hits at 1.0 s and 3.0 s, one search with none, one never sent.
        sh = trace(query(at(0, 0), "alpha one", 1), hit(at(0, 1_000), 1, [("a", 5, None)]),
                   query(at(1, 0), "beta two", 2), hit(at(1, 3_000), 2, [("b", 5, None)]),
                   query(at(2, 0), "gamma three", 3))
        # gtk-gnutella: hits at 0.5 s, 4.0 s and 2.0 s, the fourth search finds nothing.
        gt = trace(query(at(0, 0), "alpha one", 11), hit(at(0, 500), 11, [("a", 5, None)]),
                   query(at(1, 0), "beta two", 12), hit(at(1, 4_000), 12, [("b", 5, None)]),
                   query(at(2, 0), "gamma three", 13), hit(at(2, 2_000), 13, [("c", 5, None)]),
                   query(at(3, 0), "delta four", 14))
        text = report.build_report(sh, gt, FOUR, [])
        self.assertEqual(cell_row(text, "searches sent"), ["3", "4"])
        self.assertEqual(cell_row(text, "median time to first hit (s)"),
                         ["2.0 (n = 2)", "2.0 (n = 3)"])
        self.assertEqual(cell_row(text, "searches with no results"),
                         ["1 of 3 (33%)", "1 of 4 (25%)"])

    def test_all_empty_session(self):
        # Two searches sent, neither with a hit inside its slot; one hit arrives after it.
        two = FOUR[:2]
        sh = trace(query(at(0, 0), "alpha one", 1), query(at(1, 0), "beta two", 2),
                   hit(at(1, 70_000), 2, [("late", 5, None)]))
        text = report.build_report(sh, trace(), two, [])
        self.assertEqual(cell_row(text, "searches sent"), ["2", "0"])
        self.assertEqual(cell_row(text, "median time to first hit (s)"),
                         ["n/a (n = 0)", "n/a (n = 0)"])
        self.assertEqual(cell_row(text, "searches with no results"), ["2 of 2 (100%)", "n/a"])


class SettingsTest(unittest.TestCase):
    def test_settings_are_listed_apart_from_notes(self):
        text = report.build_report(trace(), trace(), SLOT, ["session 1"], ["both firewalled"])
        self.assertIn("- session 1", text)
        self.assertIn("- setting: both firewalled", text)

    def test_one_in_eight_empty_rounds_half_up(self):
        eight = [{"query": "w%d x" % i, "start_ms": T0 + i * 100_000,
                  "end_ms": T0 + i * 100_000 + 60_000} for i in range(8)]
        sh = trace(*[r for i in range(8) for r in (
            query(T0 + i * 100_000, "w%d x" % i, i + 1),
            *([hit(T0 + i * 100_000 + 500, i + 1, [("a", 5, None)])] if i else []))])
        text = report.build_report(sh, trace(), eight, [])
        self.assertEqual(cell_row(text, "searches with no results")[0], "1 of 8 (13%)")


def tcp_ping(t, peer):
    """An incoming TCP ping: traffic from an ultrapeer that carries no query."""
    return benchfmt.Message(t, benchfmt.TCP | benchfmt.IPV4, peer, 6346, msg_raw(g.PING, b"", muid(99)))


UP = ("198.51.100.1", "198.51.100.2", "198.51.100.3")


def paced(delays, slots=None):
    """A Shareaza trace whose slot i reaches ultrapeer j's TCP query after delays[i][j] seconds;
    None means the ultrapeer has traffic in the slot but never gets the query."""
    slots = FOUR if slots is None else slots
    recs = []
    for i, row in enumerate(delays):
        start = slots[i]["start_ms"]
        for j, d in enumerate(row):
            recs.append(tcp_ping(start + 1, UP[j]))
            if d is not None:
                recs.append(query(start + int(d * 1000), slots[i]["query"], 10 * i + j + 1, peer=UP[j]))
    return trace(*recs)


class PacingTest(unittest.TestCase):
    """Issue #211: per slot, how long after the slot's start each of the slot's ultrapeers got the
    slot's TCP query; a slot is late when one got it more than 10 s after the start, or not at
    all, or when no TCP query left. The slot's ultrapeers are the peers with TCP traffic both in
    the 60 s before the deadline (the start plus 10 s) and during the slot: a neighbour that
    connects after the deadline, or was gone before the slot, is not one of them."""

    def test_on_time(self):
        text = report.build_report(paced([(0.5, 1.0, 2.0)]), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "TCP query delay per ultrapeer (s)")[0], "0.5, 1.0, 2.0")
        self.assertEqual(cell_row(text, "late slots (pacing)")[0], "0 of 1")

    def test_ten_seconds_is_on_time(self):
        text = report.build_report(paced([(1.0, 10.0, 1.0)]), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "late slots (pacing)")[0], "0 of 1")

    def test_one_ultrapeer_late(self):
        text = report.build_report(paced([(0.5, 114.0, 1.0)]), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "TCP query delay per ultrapeer (s)")[0], "0.5, 1.0, 114.0")
        self.assertEqual(cell_row(text, "late slots (pacing)")[0], "1 of 1")

    def test_every_ultrapeer_late(self):
        text = report.build_report(paced([(115.0, 115.0, 115.0)]), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "late slots (pacing)")[0], "1 of 1")

    def test_an_ultrapeer_that_never_gets_the_query(self):
        text = report.build_report(paced([(0.5, None, 1.0)]), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "TCP query delay per ultrapeer (s)")[0],
                         "0.5, 1.0, not sent")
        self.assertEqual(cell_row(text, "late slots (pacing)")[0], "1 of 1")

    def test_a_slot_with_no_tcp_query(self):
        udp_only = benchfmt.Message(T0, benchfmt.TO | benchfmt.UDP | benchfmt.IPV4, PEER, 6346,
                                    msg_raw(g.QUERY, b"\0\0alpha one\0", muid(1)))
        text = report.build_report(trace(udp_only), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "TCP query delay per ultrapeer (s)")[0], "none")
        self.assertEqual(cell_row(text, "late slots (pacing)")[0], "1 of 1")

    def test_a_send_before_the_start_is_on_time(self):
        text = report.build_report(paced([(-3.0, 0.0, 1.0)]), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "TCP query delay per ultrapeer (s)")[0], "0.0, 0.0, 1.0")

    def test_an_ultrapeer_that_connects_after_the_deadline_does_not_count(self):
        # Two ultrapeers on time; a third connects 30 s into the slot and gets the open query then.
        start = FOUR[0]["start_ms"]
        recs = [tcp_ping(start + 1, UP[0]), query(start + 500, FOUR[0]["query"], 1, peer=UP[0]),
                tcp_ping(start + 1, UP[1]), query(start + 900, FOUR[0]["query"], 2, peer=UP[1]),
                tcp_ping(start + 30_000, UP[2]),
                query(start + 30_100, FOUR[0]["query"], 3, peer=UP[2])]
        text = report.build_report(trace(*recs), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "TCP query delay per ultrapeer (s)")[0], "0.5, 0.9")
        self.assertEqual(cell_row(text, "late slots (pacing)")[0], "0 of 1")

    def test_an_ultrapeer_gone_before_the_slot_does_not_count(self):
        # Its last traffic is 20 s before the slot; it never gets the query.
        start = FOUR[0]["start_ms"]
        recs = [tcp_ping(start - 20_000, UP[2]),
                tcp_ping(start + 1, UP[0]), query(start + 500, FOUR[0]["query"], 1, peer=UP[0])]
        text = report.build_report(trace(*recs), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "TCP query delay per ultrapeer (s)")[0], "0.5")
        self.assertEqual(cell_row(text, "late slots (pacing)")[0], "0 of 1")

    def test_an_ultrapeer_back_after_the_deadline_does_not_count(self):
        # Seen 55 s before the slot, quiet until 30 s into it, then gets the open query.
        start = FOUR[0]["start_ms"]
        recs = [tcp_ping(start - 55_000, UP[2]),
                tcp_ping(start + 1, UP[0]), query(start + 500, FOUR[0]["query"], 1, peer=UP[0]),
                tcp_ping(start + 30_000, UP[2]),
                query(start + 30_100, FOUR[0]["query"], 3, peer=UP[2])]
        text = report.build_report(trace(*recs), trace(), FOUR[:1], [])
        self.assertEqual(cell_row(text, "TCP query delay per ultrapeer (s)")[0], "0.5")

    def test_three_late_slots_fail_the_pacing_check(self):
        text = report.build_report(paced([(1, 1, 1), (1, 20, 1), (1, 1, 30), (40, 1, 1)]),
                                   trace(), FOUR, [])
        self.assertEqual(cell_row(text, "late slots (pacing)")[0], "3 of 4")
        self.assertIn("- Shareaza fails the pacing check (3 late slots)", text)

    def test_two_late_slots_pass(self):
        text = report.build_report(paced([(1, 1, 1), (1, 20, 1), (1, 1, 30), (1, 1, 1)]),
                                   trace(), FOUR, [])
        self.assertNotIn("fails the pacing check", text)

    def test_december_timings(self):
        # The last ultrapeer's delay in each slot of December's sessions 4 and 5 (None: no TCP
        # query in the slot), taken from the captures; the other two ultrapeers are on time.
        s4 = [1, 115, 110, 105, 100, 95, 90, 85, 80, 75, 70, 65, 60, None, 50, None, None, 35,
              None, 145]
        s5 = [1, 0, 0, 0, 1, 1, 1, 0, 0, 0, 114, 109, 104, 99, 94, 89, 84, 79, 74, 69]
        slots = [{"query": "query%d word" % i, "start_ms": T0 + i * 125_000,
                  "end_ms": T0 + (i + 1) * 125_000} for i in range(20)]
        for last, late in ((s4, 19), (s5, 10)):
            rows = [(None, None, None) if d is None else (0, 1, d) for d in last]
            text = report.build_report(paced(rows, slots), trace(), slots, [])
            self.assertEqual(cell_row(text, "late slots (pacing)")[0], "%d of 20" % late)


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

    def test_cli_writes_json_for_compare(self):
        with tempfile.TemporaryDirectory() as d:
            def write(name, *recs):
                p = os.path.join(d, name)
                with open(p, "wb") as f:
                    f.write(benchfmt.MAGIC + b"".join(benchfmt.encode_message(
                        r.time_ms, r.outgoing, r.udp, r.addr, r.port, r.raw) for r in recs))
                return p
            sh = write("s.bin", query(T0 + 100, "linux iso", 1),
                       hit(T0 + 1100, 1, [("a.iso", 5, SHA_A)]))
            gt = write("g.bin", query(T0 + 100, "linux iso", 3))
            slots = os.path.join(d, "slots.json")
            with open(slots, "w") as f:
                json.dump(SLOT, f)
            out, data = os.path.join(d, "r.md"), os.path.join(d, "r.json")
            rc = report.main(["--shareaza", sh, "--gtkg", gt, "--slots", slots,
                              "--out", out, "--json", data, "--note", "session 1",
                              "--setting", "both firewalled"])
            self.assertEqual(rc, 0)
            with open(data, encoding="utf-8") as f:
                doc = json.load(f)
        self.assertEqual(doc["format"], "g1-bench-report/2")
        self.assertEqual(doc["notes"], ["session 1"])
        self.assertEqual(doc["settings"], ["both firewalled"])
        self.assertEqual(doc["complete"], {"Shareaza": False, "gtk-gnutella": False})
        slot = doc["slots"][0]
        self.assertEqual((slot["query"], slot["start_ms"], slot["end_ms"]),
                         ("Linux ISO", T0, T0 + 60_000))
        self.assertEqual({k: slot["Shareaza"][k] for k in ("sends", "hosts", "files", "results")},
                         {"sends": 1, "hosts": 1, "files": 1, "results": 1})
        self.assertEqual(slot["Shareaza"]["first_hit_s"], 1.0)
        self.assertEqual((slot["gtk-gnutella"]["sends"], slot["gtk-gnutella"]["hosts"]), (1, 0))
        self.assertEqual(doc["summary"]["gtk-gnutella"],
                         {"sent": 1, "first_hit_s": None, "with_hit": 0, "empty": 1,
                          "slots": 1, "late_slots": 0})

    def test_cli_bad_trace_fails(self):
        err = io.StringIO()
        with tempfile.TemporaryDirectory() as d, contextlib.redirect_stderr(err):
            rc = report.main(["--shareaza", os.path.join(d, "none"), "--gtkg", "x",
                              "--slots", "x", "--out", os.path.join(d, "o")])
        self.assertEqual(rc, 1)


if __name__ == "__main__":
    unittest.main()
