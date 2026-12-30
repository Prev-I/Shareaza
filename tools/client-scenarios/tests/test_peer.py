import socket
import time
import unittest

from peer import Peer, PeerError, query
from tests.fake_client import SHA1, FakeClient, hit, message

GUID = bytes(range(16))
PING = bytes(16) + b"\x00\x01\x00" + bytes(4)


class QueryTest(unittest.TestCase):
    def test_is_a_gnutella_query_with_the_text_in_utf8(self):
        # Header: GUID, type 0x80, TTL 1, hops 0, length 7; then the flags, whose mark is the high bit
        # of the first byte, and "ü" as C3 BC.
        self.assertEqual(query("ab\u00fc", GUID).hex(),
                         "000102030405060708090a0b0c0d0e0f" + "80" + "01" + "00" + "07000000"
                         + "8000" + "6162c3bc" + "00")


class PeerTest(unittest.TestCase):
    def setUp(self):
        self.peer = Peer(0)
        self.addCleanup(self.peer.close)

    def client(self, **kw):
        c = FakeClient(self.peer.port, **kw)
        self.addCleanup(c.join)
        self.addCleanup(self.peer.close)        # runs before join
        return c

    def connected(self, **kw):
        c = self.client(**kw)
        self.peer.accept(3)
        return c

    def test_takes_the_client_as_an_ultrapeer_takes_a_leaf(self):
        c = self.connected(answer=lambda guid, text: [hit(guid)])
        self.assertIsNotNone(self.peer.next_hit(self.peer.send_query("x"), 3))
        lines = c.reply.split(b"\r\n")
        self.assertEqual(lines[0], b"GNUTELLA/0.6 200 OK")
        self.assertIn(b"X-Ultrapeer: True", lines)
        self.assertEqual(c.queries, [b"x"])

    def test_a_refusal_is_reported_with_its_reason(self):
        self.client(status="GNUTELLA/0.6 503 Need an Ultrapeer")
        with self.assertRaisesRegex(PeerError, "503 Need an Ultrapeer"):
            self.peer.accept(3)

    def test_something_else_than_a_handshake_is_reported(self):
        self.client(first="GET / HTTP/1.1")
        with self.assertRaisesRegex(PeerError, "GET / HTTP/1.1"):
            self.peer.accept(3)

    def test_nobody_connecting_is_reported_in_time(self):
        start = time.monotonic()
        with self.assertRaises(PeerError):
            self.peer.accept(0.2)
        self.assertLess(time.monotonic() - start, 2)

    def test_a_client_that_says_nothing_is_reported_in_time(self):
        with socket.create_connection(("127.0.0.1", self.peer.port)):
            start = time.monotonic()
            with self.assertRaises(PeerError):
                self.peer.accept(0.2)
            self.assertLess(time.monotonic() - start, 2)

    def test_a_port_in_use_is_reported(self):
        with self.assertRaises(PeerError):
            Peer(self.peer.port)

    def test_returns_the_hit_for_its_query(self):
        self.connected(answer=lambda guid, text: [hit(guid)])
        found = self.peer.next_hit(self.peer.send_query("a"), 3)
        self.assertEqual([r.sha1 for r in found.results], [SHA1])

    def test_skips_other_messages_and_hits_for_other_queries(self):
        self.connected(answer=lambda guid, text: [PING, hit(bytes(16), "A" * 32), hit(guid)], greeting=PING)
        found = self.peer.next_hit(self.peer.send_query("a"), 3)
        self.assertEqual([r.sha1 for r in found.results], [SHA1])

    def test_no_hit_in_time_is_none(self):
        self.connected()
        self.assertIsNone(self.peer.next_hit(self.peer.send_query("a"), 0.2))

    def test_messages_that_never_stop_do_not_extend_the_wait(self):
        def pings(guid, text):
            for _ in range(300):
                time.sleep(0.01)
                yield PING

        self.connected(answer=pings)
        start = time.monotonic()
        self.assertIsNone(self.peer.next_hit(self.peer.send_query("a"), 0.2))
        self.assertLess(time.monotonic() - start, 1)

    def test_a_hit_that_cannot_be_read_is_reported(self):
        self.connected(answer=lambda guid, text: [message(guid, b"\x01\x00")])
        with self.assertRaisesRegex(PeerError, "hit"):
            self.peer.next_hit(self.peer.send_query("a"), 3)

    def test_a_closed_connection_is_reported(self):
        self.connected(answer=lambda guid, text: None)
        with self.assertRaisesRegex(PeerError, "closed"):
            self.peer.next_hit(self.peer.send_query("a"), 3)


if __name__ == "__main__":
    unittest.main()
