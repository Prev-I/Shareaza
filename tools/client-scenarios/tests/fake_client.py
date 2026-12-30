"""A Gnutella leaf on 127.0.0.1 that plays the client in the tests of the local peer."""

import socket
import threading

# A hit for one 3-byte file, field by field from the Gnutella 0.6 specification: count, port 6346,
# address 127.0.0.1, speed, then index, size, name and NUL, extensions and NUL, then vendor, two
# bytes of open data (length, flags, controls), and the servent GUID. The client names a file it has
# hashed by its bitprint, the SHA-1, a dot and the Tiger tree root, with other URNs after it.
SHA1 = "PLSTHIPQGSSZTS5FJUPAKUZWUGYQYPFB"
TIGER = "LWPNACQDBZRYXW3VHJVCJ64QBZNGHOHHHZWCLNQ"


def message(guid, payload):
    return guid + b"\x81\x01\x00" + len(payload).to_bytes(4, "little") + payload


def hit(guid, sha1=SHA1, name=b"a.txt"):
    urns = "urn:bitprint:%s.%s\x1curn:ed2khash:%s" % (sha1, TIGER, "0" * 32)
    return message(guid, b"\x01" + bytes.fromhex("ca18") + bytes([127, 0, 0, 1]) + bytes(4)
                   + bytes.fromhex("01000000" + "03000000") + name + b"\0" + urns.encode() + b"\0"
                   + b"RAZC" + b"\x02\x00\x00" + bytes(16))


class FakeClient:
    """Connects to a peer: first is its request line, status its last reply line. answer(guid, text)
    returns the chunks to send, one after the other, or None to close the connection."""

    def __init__(self, port, answer=lambda guid, text: (), first="GNUTELLA CONNECT/0.6",
                 status="GNUTELLA/0.6 200 OK", greeting=b""):
        self.answer, self.first, self.status, self.greeting = answer, first, status, greeting
        self.reply = b""
        self.queries = []
        self._socket = socket.create_connection(("127.0.0.1", port), 5)
        self._thread = threading.Thread(target=self._run, daemon=True)
        self._thread.start()

    def _run(self):
        try:
            with self._socket as s, s.makefile("rb") as f:
                s.sendall(self.first.encode() + b"\r\nUser-Agent: Fake\r\nX-Ultrapeer: False\r\n\r\n")
                while not self.reply.endswith(b"\r\n\r\n"):
                    line = f.readline()
                    if not line:
                        return
                    self.reply += line
                s.sendall(self.status.encode() + b"\r\n\r\n" + self.greeting)
                while True:
                    header = f.read(23)
                    if len(header) < 23:
                        return
                    payload = f.read(int.from_bytes(header[19:23], "little"))
                    text = payload[2:payload.index(b"\0", 2)]
                    self.queries.append(text)
                    chunks = self.answer(header[:16], text)
                    if chunks is None:
                        return
                    for chunk in chunks:
                        s.sendall(chunk)
        except (OSError, ValueError):
            pass        # the peer closed first

    def join(self):
        """Waits for the end of the connection. The peer closes it."""
        self._thread.join(5)
