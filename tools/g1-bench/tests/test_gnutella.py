import struct
import unittest
import zlib

import gnutella as g


def header(mtype, payload, ttl=1, hops=0):
    return bytes(range(16)) + bytes([mtype, ttl, hops]) + struct.pack("<I", len(payload))


def hit_payload(results, trailer=b"", guid=b"\xaa" * 16, ip=(192, 0, 2, 7), port=6346):
    body = b""
    for idx, (name, size, ext) in enumerate(results):
        body += struct.pack("<II", idx, size) + name + b"\0" + ext + b"\0"
    return (bytes([len(results)]) + struct.pack("<H", port) + bytes(ip)
            + struct.pack("<I", 100) + body + trailer + guid)


def cobs_encode(data):
    out = bytearray()
    block = bytearray()
    for b in data:
        if b == 0:
            out.append(len(block) + 1)
            out += block
            block = bytearray()
        else:
            block.append(b)
            if len(block) == 254:
                out.append(255)
                out += block
                block = bytearray()
    out.append(len(block) + 1)
    out += block
    return bytes(out)


def ggep_item(ident, value, flags=0, last=False):
    """One GGEP item with a one-byte length (value under 64 bytes)."""
    return (bytes([flags | (0x80 if last else 0) | len(ident)]) + ident
            + bytes([0x40 | len(value)]) + value)


class GnutellaTest(unittest.TestCase):
    def test_header(self):
        h = g.parse_header(header(g.QUERY, b"abc"))
        self.assertEqual((h.type, h.ttl, h.hops, h.length), (0x80, 1, 0, 3))
        self.assertEqual(h.guid, bytes(range(16)))

    def test_hit_decode(self):
        sha = b"urn:sha1:PLSTHIPQGSSZTS5FJUPAKUZWUGYQYPFB"
        trailer = b"RAZA" + bytes([2, 0x01, 0x01]) + b""
        p = hit_payload([(b"one.txt", 10, b""), ("café.iso".encode(), 2048, sha)], trailer)
        h = g.parse_hit(p)
        self.assertEqual((h.ip, h.port), ("192.0.2.7", 6346))
        self.assertEqual([(r.name, r.size, r.sha1) for r in h.results],
                         [("one.txt", 10, None),
                          ("café.iso", 2048, "PLSTHIPQGSSZTS5FJUPAKUZWUGYQYPFB")])
        self.assertEqual(h.vendor, "RAZA")
        self.assertIs(h.push, True)
        self.assertEqual(h.servent_guid, b"\xaa" * 16)

    def test_hit_push_unknown_and_clear(self):
        t = b"RAZA" + bytes([2, 0x00, 0x00])
        self.assertIsNone(g.parse_hit(hit_payload([(b"a", 1, b"")], t)).push)
        t = b"RAZA" + bytes([2, 0x00, 0x01])
        self.assertIs(g.parse_hit(hit_payload([(b"a", 1, b"")], t)).push, False)

    def test_hit_vendor_only_trailer(self):
        h = g.parse_hit(hit_payload([(b"a", 1, b"")], b"RAZA"))
        self.assertEqual(h.vendor, "RAZA")
        self.assertIsNone(h.push)
        h = g.parse_hit(hit_payload([(b"a", 1, b"")], b"RA"))
        self.assertIsNone(h.vendor)

    def test_hit_zero_count(self):
        p = hit_payload([])
        with self.assertRaises(g.MalformedMessage):
            g.parse_hit(p)

    def test_hit_ggep_h(self):
        sha = bytes(range(1, 21))
        import base64
        want = base64.b32encode(sha).decode()
        self.assertEqual(len(want), 32)

        def ggep(value):
            return b"\xc3" + bytes([0x80 | 1]) + b"H" + bytes([0x40 | len(value)]) + value

        def cobs_ggep(value):
            enc = cobs_encode(value)
            self.assertNotIn(0, enc)
            return b"\xc3" + bytes([0x80 | 0x40 | 1]) + b"H" + bytes([0x40 | len(enc)]) + enc

        def sha_of(ext):
            return g.parse_hit(hit_payload([(b"a", 1, ext)])).results[0].sha1

        self.assertEqual(sha_of(ggep(b"\x01" + sha)), want)
        self.assertEqual(sha_of(ggep(b"\x02" + sha + b"\x07" * 24)), want)
        nul = b"\x01\x00\x03" + bytes(range(4, 21))
        self.assertEqual(sha_of(cobs_ggep(b"\x01" + nul)), base64.b32encode(nul).decode())
        self.assertEqual(sha_of(cobs_ggep(b"\x02" + nul + bytes(24))),
                         base64.b32encode(nul).decode())
        self.assertEqual(sha_of(ggep(b"\x01" + sha[:5])), None)
        comp = b"\xc3" + bytes([0x80 | 0x20 | 1]) + b"H" + bytes([0x40 | 21]) + b"\x01" + sha
        self.assertIsNone(sha_of(comp))
        self.assertEqual(sha_of(b"urn:sha1:TEXTFORM\x1c" + ggep(b"\x01" + sha)), "TEXTFORM")

    def test_hit_bitprint(self):
        # The bitprint URN is the SHA-1, a dot and the Tiger tree root, both in base32.
        def sha_of(ext):
            return g.parse_hit(hit_payload([(b"a", 1, ext)])).results[0].sha1

        sha, tiger = b"PLSTHIPQGSSZTS5FJUPAKUZWUGYQYPFB", b"LWPNACQDBZRYXW3VHJVCJ64QBZNGHOHHHZWCLNQ"
        self.assertEqual(sha_of(b"urn:bitprint:" + sha + b"." + tiger + b"\x1curn:ed2k:" + b"0" * 32), sha.decode())
        for bad in (sha[:31] + b"." + tiger, sha, sha + b"." + tiger[:38], sha[:31] + b"1." + tiger):
            self.assertEqual(sha_of(b"urn:bitprint:" + bad + b"\x1curn:sha1:" + sha), sha.decode())
            self.assertIsNone(sha_of(b"urn:bitprint:" + bad))

    def test_hit_bad_utf8_name(self):
        h = g.parse_hit(hit_payload([(b"bad\xff.bin", 1, b"")]))
        self.assertIn("bad", h.results[0].name)

    def test_hit_without_trailer(self):
        h = g.parse_hit(hit_payload([(b"a", 1, b"")]))
        self.assertIsNone(h.push)
        self.assertIsNone(h.vendor)
        self.assertEqual(len(h.results), 1)

    def test_hit_truncated(self):
        p = hit_payload([(b"a", 1, b""), (b"b", 2, b"")])
        for cut in (5, 20, len(p) - 20, len(p) - 1):
            with self.assertRaises(g.MalformedMessage):
                g.parse_hit(p[:cut])

    def test_query_text(self):
        q = g.parse_query(b"\x00\x00" + b"linux iso\0")
        self.assertEqual(q.text, "linux iso")
        self.assertEqual(q.urns, [])

    def test_query_urn(self):
        q = g.parse_query(b"\x00\x00" + b"\0" + b"urn:sha1:ABCD\x1c\xc3\x80\x01Xs\x00")
        self.assertEqual(q.text, "")
        self.assertEqual(q.urns, ["urn:sha1:ABCD"])

    def test_query_xq_holds_the_full_text(self):
        ext = b"\xc3" + ggep_item(b"XQ", b"gnutella protocol specification", last=True)
        q = g.parse_query(b"\x00\x00" + b"gnutella protocol\0" + ext)
        self.assertEqual(q.text, "gnutella protocol specification")

    def test_query_without_xq_keeps_its_text(self):
        ext = b"\xc3" + ggep_item(b"XS", b"", last=True)
        self.assertEqual(g.parse_query(b"\x00\x00" + b"gnutella protocol\0" + ext).text,
                         "gnutella protocol")
        empty = b"\xc3" + ggep_item(b"XQ", b"", last=True)
        self.assertEqual(g.parse_query(b"\x00\x00" + b"gnutella protocol\0" + empty).text,
                         "gnutella protocol")

    def test_query_cobs_xq(self):
        enc = cobs_encode("café del mar remix".encode("utf-8"))
        ext = b"\xc3" + ggep_item(b"XQ", enc, flags=0x40, last=True)
        q = g.parse_query(b"\x00\x00" + b"cafe del mar\0" + ext)
        self.assertEqual(q.text, "café del mar remix")

    def test_query_deflated_xq_is_inflated(self):
        full = b"the best of the best of the best of the best of the best hits"
        ext = b"\xc3" + ggep_item(b"XQ", cobs_encode(zlib.compress(full)), flags=0x60,
                                  last=True)
        q = g.parse_query(b"\x00\x00" + b"best hits\0" + ext)
        self.assertEqual(q.text, full.decode("ascii"))

    def test_query_undecodable_xq_falls_back_to_the_text(self):
        for flags, value in ((0x20, b"not zlib data"),
                             (0x20, zlib.compress(b"x" * 5000)),
                             (0x20, zlib.compress(b"gnutella protocol specification")[:-4]),
                             (0x40, b"\x05ab")):
            ext = b"\xc3" + ggep_item(b"XQ", value, flags=flags, last=True)
            q = g.parse_query(b"\x00\x00" + b"gnutella protocol\0" + ext)
            self.assertEqual(q.text, "gnutella protocol", (flags, value))

    def test_query_xq_beside_urn_and_h(self):
        h = ggep_item(b"H", b"\x01" + bytes(range(1, 21)), last=True)
        ext = (b"urn:sha1:ABCD\x1c" + b"\xc3"
               + ggep_item(b"XQ", b"gnutella protocol specification") + h)
        q = g.parse_query(b"\x00\x00" + b"gnutella protocol\0" + ext)
        self.assertEqual(q.text, "gnutella protocol specification")
        self.assertEqual(q.urns, ["urn:sha1:ABCD"])

    def test_urn_after_non_ascii_xml(self):
        sha = "A" * 32
        ext = "<a b='é'/>".encode("utf-8") + b"\x1c" + b"urn:sha1:" + sha.encode()
        self.assertIn(b"\xc3", ext)
        self.assertEqual(g.parse_hit(hit_payload([(b"a", 1, ext)])).results[0].sha1, sha)

    def test_urn_after_ggep(self):
        sha = "B" * 32
        ggep = b"\xc3" + bytes([0x80 | 1]) + b"X" + bytes([0x40 | 4]) + b"\xc3\x1c\x41\x42"
        ext = ggep + b"\x1c" + b"urn:sha1:" + sha.encode()
        self.assertEqual(g.parse_hit(hit_payload([(b"a", 1, ext)])).results[0].sha1, sha)
        q = g.parse_query(b"\x00\x00" + b"\0" + ext)
        self.assertEqual(q.urns, ["urn:sha1:" + sha])

    def test_ggep_h_after_xml_with_c3(self):
        import base64
        sha = bytes(range(1, 21))
        ggep = b"\xc3" + bytes([0x80 | 1]) + b"H" + bytes([0x40 | 21]) + b"\x01" + sha
        ext = "<a b='é'/>".encode("utf-8") + b"\x1c" + ggep
        want = base64.b32encode(sha).decode()
        self.assertEqual(g.parse_hit(hit_payload([(b"a", 1, ext)])).results[0].sha1, want)

    def test_malformed_ggep_ends_the_walk(self):
        bad = b"\xc3" + bytes([0x80 | 1]) + b"X" + bytes([0x40 | 60]) + b"ab"
        ext = b"urn:sha1:CCCC\x1c" + bad + b"\x1curn:sha1:DDDD"
        q = g.parse_query(b"\x00\x00" + b"\0" + ext)
        self.assertEqual(q.urns, ["urn:sha1:CCCC"])

    def test_malformed_ggep_block_is_dropped_whole(self):
        sha = bytes(range(1, 21))
        h = bytes([1]) + b"H" + bytes([0x40 | 21]) + b"\x01" + sha
        corrupt = bytes([0x80 | 1]) + b"X" + bytes([0x40 | 60]) + b"ab"
        ext = b"\xc3" + h + corrupt
        self.assertIsNone(g.parse_hit(hit_payload([(b"a", 1, ext)])).results[0].sha1)

    def test_cobs_decode(self):
        for data in (b"", b"\x00", b"a\x00b", b"\x00\x00", bytes(range(1, 255)) * 2, b"x" * 254 + b"\x00"):
            self.assertEqual(g.cobs_decode(cobs_encode(data)), data)
        self.assertIsNone(g.cobs_decode(b"\x05ab"))

    def test_pong_vc(self):
        ggep = b"\xc3" + bytes([0x80 | 0x02]) + b"VC" + bytes([0x40 | 5]) + b"GTKG" + b"\x31"
        pong = struct.pack("<H", 6346) + bytes([192, 0, 2, 1]) + struct.pack("<II", 0, 0) + ggep
        self.assertEqual(g.pong_vendor(pong), "GTKG")
        self.assertIsNone(g.pong_vendor(pong[:14]))

    def test_ggep_items(self):
        data = (b"\xc3" + bytes([0x02]) + b"AA" + bytes([0x40 | 1]) + b"x"
                + bytes([0x80 | 0x02]) + b"BB" + bytes([0x40 | 0])
                )
        self.assertEqual(g.ggep_items(data), [("AA", b"x"), ("BB", b"")])

    def test_vendor(self):
        self.assertEqual(g.parse_vendor(b"LIME" + struct.pack("<HH", 4, 1)), ("LIME", 4, 1))
        with self.assertRaises(g.MalformedMessage):
            g.parse_vendor(b"LIME")


if __name__ == "__main__":
    unittest.main()
