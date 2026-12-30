import struct
import unittest

import hostcache as hc

# One record of protocol 2 with one host, written out field by field from the version list in
# shareaza/HostCache.h and MFC's archive format: little-endian integers, a WORD count, and a
# Unicode string as FF FE FF, a length byte and UTF-16LE text.
IPV6_NONE = "00" * 16
HOST = (
    IPV6_NONE               # IPv6 address
    + "c0000207" + "ca18"   # 192.0.2.7, TCP port 6346
    + "01000000" + "00000000" + "00000000"      # added, seen, one value
    + "52415a43"            # vendor RAZC
    + "fffeff02" + "68006900"                   # name "hi"
    + "fffeff00"            # description, present because the name is not empty
    + "05000000" + "06000000" + "00000000"      # user count, user limit, one value
    + "00000000" * 4        # four values
    + "00000000"            # none of the optional fields
    + "00000000" * 4        # four values
    + "fffeff02" + "49005400"                   # country "IT"
    + "00000000" + "00" * 20                    # DHT, BitTorrent GUID
    + "cb18" + "00" * 16 + "00"                 # UDP port 6347, GUID, Kademlia version
    + "00000000"            # connect time
    + "fffeff00" * 3        # user, password, unresolved address
)
FILE = bytes.fromhex("15000000" + "0100" + "02000000" + "0100" + HOST)


class ReadTest(unittest.TestCase):
    def test_reads_a_host(self):
        (protocol, hosts), = hc.read(FILE)
        self.assertEqual(protocol, 2)
        host, = hosts
        self.assertEqual((host.address, host.port, host.udp_port), ("192.0.2.7", 6346, 6347))
        self.assertEqual((host.vendor, host.name, host.country), ("RAZC", "hi", "IT"))
        self.assertEqual((host.user_count, host.user_limit), (5, 6))

    def test_reads_a_record_with_every_optional_field(self):
        keyed = HOST.replace("00000000" * 5 + "00000000" * 4 + "fffeff02" + "49005400",
                             "00000000" * 4 + "2a000000" + "07000000" + "c0000208" + IPV6_NONE
                             + "00000000" * 4 + "fffeff02" + "49005400")
        self.assertNotEqual(keyed, HOST)
        (_, (host,)), = hc.read(bytes.fromhex("15000000" + "0100" + "02000000" + "0100" + keyed))
        self.assertEqual((host.key, host.country, host.udp_port), (42, "IT", 6347))

    def test_reads_a_host_with_no_vendor_and_no_name(self):
        plain = HOST.replace("52415a43" + "fffeff02" + "68006900" + "fffeff00", "00" + "fffeff00")
        (_, (host,)), = hc.read(bytes.fromhex("15000000" + "0100" + "02000000" + "0100" + plain))
        self.assertEqual((host.vendor, host.name, host.user_count), ("", "", 5))

    def test_reads_an_ipv6_host(self):
        v6 = "20010db8" + "00" * 11 + "07" + "00000000" + HOST[40:]
        (_, (host,)), = hc.read(bytes.fromhex("15000000" + "0100" + "02000000" + "0100" + v6))
        self.assertEqual(host.address, "2001:db8::7")

    def test_reads_the_records_in_order(self):
        two = "15000000" + "0300" + "01000000" + "0000" + "02000000" + "0100" + HOST + "01000000" + "0000"
        self.assertEqual([(p, len(h)) for p, h in hc.read(bytes.fromhex(two))], [(1, 0), (2, 1), (1, 0)])

    def test_reads_long_counts_and_strings(self):
        long_name = "a" * 300
        name = "fffeffff" + struct.pack("<H", 300).hex() + long_name.encode("utf-16-le").hex()
        data = bytes.fromhex("15000000" + "ffff01000000" + "02000000" + "0100"
                             + HOST.replace("fffeff02" + "68006900", name))
        (_, (host,)), = hc.read(data)
        self.assertEqual(host.name, long_name)

    def test_refuses_damage(self):
        for name, data in (("empty", b""), ("cut", FILE[:-1]), ("bytes left over", FILE + b"\0"),
                           ("another version", b"\x14" + FILE[1:]),
                           ("a string with a 32-bit length",
                            FILE.replace(bytes.fromhex("fffeff02" + "68006900"), bytes.fromhex("fffeffff" + "ffff")))):
            with self.subTest(name), self.assertRaises(hc.HostCacheError):
                hc.read(data)


class WriteTest(unittest.TestCase):
    def test_writes_the_same_bytes(self):
        host = hc.Host("192.0.2.7", 6346, udp_port=6347, added=1, vendor="RAZC", name="hi", country="IT",
                       user_count=5, user_limit=6)
        self.assertEqual(hc.write([(2, [host])]).hex(), FILE.hex())

    def test_writes_an_ipv6_host(self):
        data = hc.write([(1, [hc.Host("2001:db8::7", 6346)])])
        self.assertEqual(data[12:32].hex(), "20010db8" + "00" * 11 + "07" + "00000000")

    def test_counts_a_strings_utf16_units(self):
        # U+1F600 is two units, D83D DE00.
        data = hc.write([(1, [hc.Host("192.0.2.7", 6346, name="\U0001f600")])])
        self.assertIn(bytes.fromhex("fffeff02" + "3dd800de"), data)

    def test_refuses_what_it_cannot_write(self):
        for name, fields in (("vendor", {"vendor": "RAZ"}), ("name", {"name": "a" * 255})):
            with self.subTest(name), self.assertRaises(ValueError):
                hc.write([(1, [hc.Host("192.0.2.7", 6346, **fields)])])


if __name__ == "__main__":
    unittest.main()
