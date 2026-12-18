import struct
import unittest

import gnutella as g
import guess

PING_TYPE = 0x00
PONG_TYPE = 0x01
QUERY_TYPE = 0x80

QK_EMPTY = b"\xc3\x82QK\x40"
KEY_PING = (b"\x03" * 16 + b"\x00\x01\x00" + struct.pack("<I", len(QK_EMPTY)) + QK_EMPTY)

KEYED_PAYLOAD = (b"\x80\x00linux iso\x00" + b"\xc3\x02QK\x44\x01\x02\x03\x04"
                 + b"\xc3SCP\x42\x01\x01")
KEYED_QUERY = (b"\x03" * 16 + b"\x80\x01\x00" + struct.pack("<I", len(KEYED_PAYLOAD))
               + KEYED_PAYLOAD)


def item(ident, value, cobs=False):
    """A GGEP item with a one-byte length, value under 64 bytes, not yet marked last."""
    return (bytes([(0x40 if cobs else 0) | len(ident)]) + ident.encode()
            + bytes([0x40 | len(value)]) + value)


def ggep(*items):
    if not items:
        return b""
    *head, last = items
    return b"\xc3" + b"".join(head) + bytes([last[0] | 0x80]) + last[1:]


def packet(mtype, payload, ttl=1, hops=0):
    return (b"\x03" * 16 + bytes([mtype, ttl, hops]) + struct.pack("<I", len(payload))
            + payload)


def ping(*items, ttl=1, hops=0):
    return packet(PING_TYPE, ggep(*items), ttl, hops)


def keyed(qk=b"\x01\x02\x03\x04", scp=b"\x01\x01", flags=0x80, extra=(), ttl=1):
    items = ([item("QK", qk)] if qk is not None else [])
    items += [item("SCP", scp, cobs=True)] if scp is not None else []
    items += list(extra)
    return packet(QUERY_TYPE, bytes([flags, 0]) + b"linux iso\0" + ggep(*items), ttl)


def qk_items(count):
    return [item("QK", b"")] * count


class FixtureTest(unittest.TestCase):
    def test_helpers_match_the_literal_fixtures(self):
        self.assertEqual(ping(item("QK", b"")), KEY_PING)
        self.assertEqual(keyed(), KEYED_QUERY)

    def test_literal_fixtures_decode(self):
        header = g.parse_header(KEY_PING)
        self.assertEqual((header.type, header.ttl, header.hops), (g.PING, 1, 0))
        self.assertEqual(g.ext_ggep(KEY_PING[g.HEADER_SIZE:]), [("QK", b"")])
        self.assertEqual(g.query_ggep(KEYED_PAYLOAD),
                         [("QK", b"\x01\x02\x03\x04"), ("SCP", b"\x00")])


# One key ping and one keyed query that Shareaza sent in the short live probe, cut from its G1
# trace. The GUID is replaced with 0x03 bytes and the query key with 01 02 03 04; every other
# byte is as sent.
PROBE_KEY_PING = bytes.fromhex("03" * 16 + "00010005000000" + "c382514b40")
PROBE_KEYED_QUERY = bytes.fromhex(
    "03" * 16 + "80010023000000"
    + "b800" + b"documentary".hex() + "00"
    + "c302514b4401020304" + "4353435042" + "0101" + "8250524000")


class ProbeFixtureTest(unittest.TestCase):
    def test_shareaza_packets_pass_the_checks(self):
        self.assertEqual(guess.check_key_ping(PROBE_KEY_PING), [])
        self.assertEqual(guess.check_keyed_query(PROBE_KEYED_QUERY), [])

    def test_shareaza_packets_are_recognised(self):
        for raw, expected in ((PROBE_KEY_PING, guess.KEY_PING),
                              (PROBE_KEYED_QUERY, guess.KEYED_QUERY)):
            header = g.parse_header(raw)
            self.assertEqual(guess.kind(header, raw[g.HEADER_SIZE:]), expected)

    def test_a_shareaza_key_ping_with_ttl_2_fails(self):
        raw = PROBE_KEY_PING[:17] + b"\x02" + PROBE_KEY_PING[18:]
        self.assertEqual(guess.check_key_ping(raw), ["TTL is 2, not 1"])


class KindTest(unittest.TestCase):
    def kind(self, raw):
        header = g.parse_header(raw)
        return guess.kind(header, raw[g.HEADER_SIZE:])

    def test_key_ping_and_keyed_query(self):
        self.assertEqual(self.kind(KEY_PING), guess.KEY_PING)
        self.assertEqual(self.kind(KEYED_QUERY), guess.KEYED_QUERY)

    def test_plain_packets_are_neither(self):
        self.assertIsNone(self.kind(packet(PING_TYPE, b"")))
        self.assertIsNone(self.kind(ping(item("SCP", b"\x01\x01", cobs=True))))
        self.assertIsNone(self.kind(ping(item("QK", b"\x01\x02\x03\x04"))))
        self.assertIsNone(self.kind(packet(QUERY_TYPE, b"\x00\x00linux iso\0")))
        self.assertIsNone(self.kind(packet(PONG_TYPE, b"\0" * 14 + QK_EMPTY)))

    def test_a_query_with_any_qk_is_keyed(self):
        self.assertEqual(self.kind(keyed(qk=b"\x01")), guess.KEYED_QUERY)

    def test_malformed_ggep_is_neither(self):
        raw = packet(QUERY_TYPE, b"\x00\x00linux iso\0\xc3\x82QK")
        self.assertIsNone(self.kind(raw))

    def test_unterminated_query_text_is_neither(self):
        self.assertIsNone(self.kind(packet(QUERY_TYPE, b"\x80\x00linux iso")))


class KeyPingCheckTest(unittest.TestCase):
    def test_valid(self):
        self.assertEqual(guess.check_key_ping(KEY_PING), [])

    def test_valid_when_the_empty_qk_is_cobs(self):
        self.assertEqual(guess.check_key_ping(packet(PING_TYPE, b"\xc3\xc2QK\x41\x01")), [])

    def test_damaged_cobs_is_malformed(self):
        raw = packet(PING_TYPE, b"\xc3\xc2QK\x41\x05")
        self.assertEqual(guess.check_key_ping(raw), ["malformed: damaged COBS in GGEP item QK"])

    def test_ttl(self):
        self.assertEqual(guess.check_key_ping(ping(item("QK", b""), ttl=2)), ["TTL is 2, not 1"])

    def test_hops(self):
        self.assertEqual(guess.check_key_ping(ping(item("QK", b""), hops=1)),
                         ["hops is 1, not 0"])

    def test_missing_qk(self):
        self.assertEqual(guess.check_key_ping(packet(PING_TYPE, b"")), ["0 QK items, not 1"])

    def test_two_qk_items(self):
        self.assertEqual(guess.check_key_ping(ping(*qk_items(2))), ["2 QK items, not 1"])

    def test_qk_with_a_value(self):
        raw = ping(item("QK", b"\x01\x02\x03\x04"))
        self.assertEqual(guess.check_key_ping(raw), ["QK is not empty"])

    def test_scp_item(self):
        raw = ping(item("QK", b""), item("SCP", b"\x01\x01", cobs=True))
        self.assertEqual(guess.check_key_ping(raw), ["SCP item is present"])

    def test_not_a_ping(self):
        self.assertEqual(guess.check_key_ping(KEYED_QUERY), ["not a ping"])

    def test_truncated(self):
        self.assertEqual(guess.check_key_ping(KEY_PING[:-1]), ["malformed: truncated payload"])

    def test_every_violation_is_listed(self):
        raw = ping(item("QK", b"\x01"), ttl=3, hops=2)
        self.assertEqual(guess.check_key_ping(raw),
                         ["TTL is 3, not 1", "hops is 2, not 0", "QK is not empty"])


class KeyedQueryCheckTest(unittest.TestCase):
    def test_valid(self):
        self.assertEqual(guess.check_keyed_query(KEYED_QUERY), [])

    def test_valid_qk_bounds(self):
        self.assertEqual(guess.check_keyed_query(keyed(qk=bytes(range(1, 5)))), [])
        self.assertEqual(guess.check_keyed_query(keyed(qk=bytes(range(1, 17)))), [])

    def test_valid_when_scp_is_not_cobs(self):
        raw = packet(QUERY_TYPE, b"\x80\x00x\0\xc3\x02QK\x44\x01\x02\x03\x04\x83SCP\x41\x00")
        self.assertEqual(guess.check_keyed_query(raw), [])

    def test_ttl(self):
        self.assertEqual(guess.check_keyed_query(keyed(ttl=2)), ["TTL is 2, not 1"])

    def test_qk_too_short(self):
        self.assertEqual(guess.check_keyed_query(keyed(qk=b"\x01\x02\x03")),
                         ["QK is 3 bytes, not 4 to 16"])

    def test_qk_too_long(self):
        self.assertEqual(guess.check_keyed_query(keyed(qk=bytes(range(1, 18)))),
                         ["QK is 17 bytes, not 4 to 16"])

    def test_missing_qk(self):
        self.assertEqual(guess.check_keyed_query(keyed(qk=None)), ["0 QK items, not 1"])

    def test_two_qk_items(self):
        raw = keyed(extra=[item("QK", b"\x01\x02\x03\x04")])
        self.assertEqual(guess.check_keyed_query(raw), ["2 QK items, not 1"])

    def test_scp_wrong_value(self):
        self.assertEqual(guess.check_keyed_query(keyed(scp=b"\x02\x07")),
                         ["SCP is not the single byte 0x00"])

    def test_scp_two_bytes(self):
        self.assertEqual(guess.check_keyed_query(keyed(scp=b"\x01\x01\x01")),
                         ["SCP is not the single byte 0x00"])

    def test_scp_missing(self):
        self.assertEqual(guess.check_keyed_query(keyed(scp=None)), ["0 SCP items, not 1"])

    def test_oob_flag(self):
        self.assertEqual(guess.check_keyed_query(keyed(flags=0x84)), ["OOB flag is set"])

    def test_the_oob_bit_without_the_tag_is_a_speed(self):
        self.assertEqual(guess.check_keyed_query(keyed(flags=0x04)), [])

    def test_z_item(self):
        raw = keyed(extra=[item("Z", b"")])
        self.assertEqual(guess.check_keyed_query(raw), ["Z item is present"])

    def test_so_item(self):
        raw = keyed(extra=[item("SO", b"")])
        self.assertEqual(guess.check_keyed_query(raw), ["SO item is present"])

    def test_not_a_query(self):
        self.assertEqual(guess.check_keyed_query(KEY_PING), ["not a query"])

    def test_malformed(self):
        raw = packet(QUERY_TYPE, b"\x80\x00no terminator")
        self.assertEqual(guess.check_keyed_query(raw),
                         ["malformed: query text not terminated"])


if __name__ == "__main__":
    unittest.main()
