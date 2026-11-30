import os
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


if __name__ == "__main__":
    unittest.main()
