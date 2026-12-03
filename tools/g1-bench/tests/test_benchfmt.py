import os
import struct
import tempfile
import unittest

from benchfmt import (MAGIC, Annotation, Message, TraceFormatError,
                      encode_annotation, encode_message, read_trace)

RAW = bytes(range(16)) + bytes([0x00, 7, 1, 0, 0, 0, 0])


class BenchFormatTest(unittest.TestCase):
    def setUp(self):
        self.dir = tempfile.TemporaryDirectory()
        self.addCleanup(self.dir.cleanup)

    def write(self, name, data):
        path = os.path.join(self.dir.name, name)
        with open(path, "wb") as f:
            f.write(data)
        return path

    def test_round_trip_ipv4(self):
        data = MAGIC + encode_message(1700000000123, True, False, "192.0.2.10", 6346, RAW)
        t = read_trace([self.write("a.bin", data)])
        self.assertEqual(t.truncated_bytes, 0)
        self.assertEqual(t.records, [Message(1700000000123, 0x02 | 0x04 | 0x10,
                                             "192.0.2.10", 6346, RAW)])
        m = t.records[0]
        self.assertTrue(m.outgoing)
        self.assertFalse(m.udp)
        self.assertFalse(m.ipv6)

    def test_round_trip_ipv6(self):
        data = MAGIC + encode_message(5, False, True, "2001:db8::1", 6346, RAW)
        m = read_trace([self.write("a.bin", data)]).records[0]
        self.assertEqual((m.addr, m.port, m.raw), ("2001:db8::1", 6346, RAW))
        self.assertTrue(m.ipv6)
        self.assertTrue(m.udp)
        self.assertFalse(m.outgoing)

    def test_two_files_in_order(self):
        a = self.write("a.bin", MAGIC + encode_annotation(1, "start\tX\t1")
                       + encode_message(2, False, False, "192.0.2.1", 1, RAW))
        b = self.write("b.bin", MAGIC + encode_message(3, False, False, "192.0.2.2", 2, RAW)
                       + encode_annotation(4, "stop\t0\t0"))
        recs = read_trace([a, b]).records
        self.assertEqual([r.time_ms for r in recs], [1, 2, 3, 4])
        self.assertIsInstance(recs[0], Annotation)

    def test_two_sessions_one_file(self):
        data = (MAGIC + encode_annotation(1, "start\tX\t1")
                + encode_message(2, False, False, "192.0.2.1", 1, RAW)
                + encode_annotation(3, "stop\t0\t0")
                + encode_annotation(4, "start\tX\t1")
                + encode_message(5, False, False, "192.0.2.1", 1, RAW)
                + encode_annotation(6, "stop\t0\t0"))
        t = read_trace([self.write("a.bin", data)])
        self.assertEqual(len(t.records), 6)
        self.assertEqual(t.truncated_bytes, 0)

    def test_truncated_tail(self):
        full = MAGIC + encode_message(1, False, False, "192.0.2.1", 1, RAW)
        last = encode_message(2, False, False, "192.0.2.1", 1, RAW)
        t = read_trace([self.write("a.bin", full + last[:5])])
        self.assertEqual(len(t.records), 1)
        self.assertEqual(t.truncated_bytes, 5)

    def test_truncated_payload(self):
        last = encode_message(2, False, False, "192.0.2.1", 1, RAW[:19] + b"\x03\x00\x00\x00abc")
        t = read_trace([self.write("a.bin", MAGIC + last[:-1])])
        self.assertEqual(t.records, [])
        self.assertEqual(t.truncated_bytes, len(last) - 1)

    def test_bad_magic(self):
        with self.assertRaises(TraceFormatError):
            read_trace([self.write("a.bin", b"NOTABENCH" + b"\0" * 20)])
        with self.assertRaises(TraceFormatError):
            read_trace([self.write("b.bin", b"XXXXX")])

    def test_empty_file_between_good_files(self):
        rec = encode_message(1, False, False, "192.0.2.1", 1, RAW)
        a = self.write("a.bin", MAGIC + rec)
        e = self.write("e.bin", b"")
        c = self.write("c.bin", MAGIC + rec)
        t = read_trace([a, e, c])
        self.assertEqual(len(t.records), 2)
        self.assertEqual(t.truncated_bytes, 0)

    def test_magic_prefix_is_truncated(self):
        t = read_trace([self.write("a.bin", MAGIC[:5])])
        self.assertEqual(t.records, [])
        self.assertEqual(t.truncated_bytes, 5)

    def msg(self, t, flags=0x06):
        rec = bytearray(encode_message(t, False, False, "192.0.2.1", 1, RAW))
        rec[9] = flags
        return bytes(rec)

    def test_unknown_kind_resyncs(self):
        a = encode_message(1, False, False, "192.0.2.1", 1, RAW)
        b = encode_message(2, False, False, "192.0.2.2", 2, RAW)
        garbage = bytes([7, 1, 2, 3, 4])
        start = encode_annotation(3, "start\tX\t1")
        c = encode_message(4, False, False, "192.0.2.3", 3, RAW)
        t = read_trace([self.write("a.bin", MAGIC + a + b + garbage + start + c)])
        self.assertEqual([r.time_ms for r in t.records], [1, 2, 3, 4])
        self.assertEqual(t.damaged_bytes, 5)
        self.assertEqual(t.damaged_spans, 1)
        self.assertEqual(t.truncated_bytes, 0)

    def test_bad_flags_resyncs(self):
        bad = self.msg(1, 0x03 | 0x04)
        data = (MAGIC + bad + encode_annotation(2, "start\tX\t1")
                + encode_message(3, False, False, "192.0.2.1", 1, RAW))
        t = read_trace([self.write("a.bin", data)])
        self.assertEqual([r.time_ms for r in t.records], [2, 3])
        self.assertEqual(t.damaged_bytes, len(bad))
        self.assertEqual(t.damaged_spans, 1)
        for flags in (0x06 | 0x40, 0x02, 0x06 | 0x08):
            data = (MAGIC + self.msg(1, flags) + encode_annotation(2, "start\tX\t1"))
            t = read_trace([self.write("b.bin", data)])
            self.assertEqual(t.damaged_spans, 1)
            self.assertEqual(len(t.records), 1)

    def test_oversize_payload_resyncs(self):
        bad = bytearray(encode_message(1, False, False, "192.0.2.1", 1, RAW))
        bad[9 + 19 + 19:9 + 19 + 23] = struct.pack("<I", 0x00200000)
        data = (MAGIC + bytes(bad) + encode_annotation(2, "start\tX\t1")
                + encode_message(3, False, False, "192.0.2.1", 1, RAW))
        t = read_trace([self.write("a.bin", data)])
        self.assertEqual([r.time_ms for r in t.records], [2, 3])
        self.assertEqual(t.damaged_bytes, len(bad))
        self.assertEqual(t.damaged_spans, 1)

    def test_damage_without_start(self):
        good = encode_message(1, False, False, "192.0.2.1", 1, RAW)
        data = MAGIC + good + bytes([9]) * 40
        t = read_trace([self.write("a.bin", data)])
        self.assertEqual(len(t.records), 1)
        self.assertEqual(t.damaged_bytes, 40)
        self.assertEqual(t.damaged_spans, 1)
        self.assertEqual(t.truncated_bytes, 0)

    def test_torn_tail_then_restart(self):
        one = (encode_annotation(1, "start\tX\t1")
               + encode_message(2, False, False, "192.0.2.1", 1, RAW))
        torn = encode_message(3, False, False, "192.0.2.1", 1, RAW)[:9]
        two = (encode_annotation(0x100, "start\tX\t1")
               + encode_message(0x101, False, False, "192.0.2.1", 1, RAW)
               + encode_annotation(0x102, "stop\t0\t0"))
        t = read_trace([self.write("a.bin", MAGIC + one + torn + two)])
        self.assertEqual([r.time_ms for r in t.records], [1, 2, 0x100, 0x101, 0x102])
        self.assertEqual(t.damaged_bytes, len(torn))
        self.assertEqual(t.damaged_spans, 1)

    def test_candidate_must_fit_and_decode(self):
        good = encode_message(1, False, False, "192.0.2.1", 1, RAW)
        overrun = struct.pack("<QBH", 2, 1, 500) + b"start\tX\t1"
        notutf8 = struct.pack("<QBH", 3, 1, 8) + b"start\t\xff\xfe"
        real = encode_annotation(4, "start\tX\t1")
        data = MAGIC + good + bytes([7]) + overrun + notutf8 + real
        t = read_trace([self.write("a.bin", data)])
        self.assertEqual([r.time_ms for r in t.records], [1, 4])
        self.assertEqual(t.damaged_bytes, 1 + len(overrun) + len(notutf8))

    def test_candidate_overrunning_the_file_is_not_a_candidate(self):
        good = encode_message(1, False, False, "192.0.2.1", 1, RAW)
        overrun = struct.pack("<QBH", 2, 1, 500) + b"start\tX\t1"
        t = read_trace([self.write("a.bin", MAGIC + good + bytes([7]) + overrun)])
        self.assertEqual(len(t.records), 1)
        self.assertEqual(t.damaged_bytes, 1 + len(overrun))
        self.assertEqual(t.damaged_spans, 1)
        self.assertEqual(t.truncated_bytes, 0)

    def test_torn_real_time_then_restart(self):
        t1, t2 = 1_796_000_000_000, 1_796_000_005_000
        one = (encode_annotation(t1, "start\tX\t1")
               + encode_message(t1 + 1, False, False, "192.0.2.1", 1, RAW))
        two = (encode_annotation(t2, "start\tX\t1")
               + encode_message(t2 + 1, False, False, "192.0.2.1", 1, RAW)
               + encode_annotation(t2 + 2, "stop\t0\t0"))
        torn = encode_message(t1 + 2, False, False, "192.0.2.1", 1, RAW)
        # Cuts after the flags byte may take session 2's bytes as a length (see the
        # module docstring); these are the cuts this fixture recovers from.
        caught = (set(range(1, 10)) | set(range(17, 22)) | set(range(25, 40))
                  | {41, 42} | set(range(45, len(torn))))
        for cut in range(1, len(torn)):
            with self.subTest(cut=cut):
                t = read_trace([self.write("a.bin", MAGIC + one + torn[:cut] + two)])
                self.assertEqual([r.time_ms for r in t.records[:2]], [t1, t1 + 1])
                if cut in caught:
                    self.assertEqual([r.time_ms for r in t.records],
                                     [t1, t1 + 1, t2, t2 + 1, t2 + 2])
                    self.assertEqual((t.damaged_bytes, t.damaged_spans), (cut, 1))
                    self.assertEqual(t.truncated_bytes, 0)

    def test_payload_length_boundary(self):
        def msg(plen):
            raw = bytearray(RAW)
            raw[19:23] = struct.pack("<I", plen)
            return encode_message(1, False, False, "192.0.2.1", 1, bytes(raw) + bytes(plen))
        ok = self.write("a.bin", MAGIC + msg(1 << 20))
        t = read_trace([ok])
        self.assertEqual((len(t.records), t.damaged_spans), (1, 0))
        bad = MAGIC + msg((1 << 20) + 1) + encode_annotation(2, "start\tX\t1")
        t = read_trace([self.write("b.bin", bad)])
        self.assertEqual((len(t.records), t.damaged_spans), (1, 1))

    def test_damage_does_not_spill_into_next_file(self):
        rec = encode_message(1, False, False, "192.0.2.1", 1, RAW)
        a = self.write("a.bin", MAGIC + rec + bytes([9]) * 40)
        b = self.write("b.bin", MAGIC + rec)
        t = read_trace([a, b])
        self.assertEqual(len(t.records), 2)
        self.assertEqual((t.damaged_bytes, t.damaged_spans), (40, 1))

    def test_clean_file_has_no_damage(self):
        t = read_trace([self.write("a.bin", MAGIC)])
        self.assertEqual((t.damaged_bytes, t.damaged_spans), (0, 0))


if __name__ == "__main__":
    unittest.main()
