"""A local Gnutella peer: an ultrapeer the client connects to. Sends queries and reads the hits."""

import os
import socket
import struct
import sys
import time

sys.path.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "g1-bench"))
import gnutella  # noqa: E402

HOST = "127.0.0.1"
MAX_PAYLOAD = 1 << 20
MAX_HEADERS = 1 << 14

SEND_TIMEOUT = 5

# In a query's first two bytes, the bit that says they hold flags and not a minimum speed: the high
# bit of the first byte.
QUERY_FLAGS = b"\x80\x00"


class PeerError(Exception):
    pass


def query(text, guid):
    """A query message with this text, for the next host only."""
    payload = QUERY_FLAGS + text.encode("utf-8") + b"\0"
    return guid + struct.pack("<BBBI", gnutella.QUERY, 1, 0, len(payload)) + payload


class Peer:
    """An ultrapeer on the local machine. It listens on this port, 0 for any free one, and the client
    connects to it as a leaf."""

    def __init__(self, port):
        self._buffer = b""
        self._deadline = 0
        self._socket = None
        try:
            self._listener = socket.create_server((HOST, port))
        except OSError as e:
            raise PeerError("port %d cannot be used: %s" % (port, e)) from e
        self.port = self._listener.getsockname()[1]

    def accept(self, timeout):
        """Waits for the client and shakes hands with it, within timeout seconds in all."""
        self._deadline = time.monotonic() + timeout
        self._listener.settimeout(timeout)
        try:
            self._socket, _ = self._listener.accept()
        except socket.timeout as e:
            raise PeerError("nobody connected in time") from e
        first = self._headers()
        if first != "GNUTELLA CONNECT/0.6":
            raise PeerError("not a Gnutella handshake: " + first)
        self._send(b"GNUTELLA/0.6 200 OK\r\nUser-Agent: ScenarioPeer/1.0\r\nX-Ultrapeer: True\r\n\r\n")
        status = self._headers()
        if status != "GNUTELLA/0.6 200 OK":
            raise PeerError("the client refused the connection: " + status)

    def _headers(self):
        """Takes one block of headers from the buffer and returns its first line."""
        while b"\r\n\r\n" not in self._buffer:
            if len(self._buffer) > MAX_HEADERS:
                raise PeerError("the handshake does not end")
            if not self._receive():
                raise PeerError("no handshake in time")
        headers, self._buffer = self._buffer.split(b"\r\n\r\n", 1)
        return headers.split(b"\r\n")[0].decode("latin-1")

    def _send(self, data):
        self._socket.settimeout(SEND_TIMEOUT)
        try:
            self._socket.sendall(data)
        except OSError as e:
            raise PeerError("the connection failed: %s" % e) from e

    def _receive(self):
        """Adds what arrives to the buffer. False when the deadline passes first."""
        left = self._deadline - time.monotonic()
        if left <= 0:
            return False
        self._socket.settimeout(left)
        try:
            data = self._socket.recv(65536)
        except socket.timeout:
            return False
        except OSError as e:
            raise PeerError("the connection failed: %s" % e) from e
        if not data:
            raise PeerError("the client closed the connection")
        self._buffer += data
        return True

    def _message(self):
        """The next message as (header, payload), or None when the deadline passes first."""
        while True:
            if len(self._buffer) >= gnutella.HEADER_SIZE:
                header = gnutella.parse_header(self._buffer)
                if header.length > MAX_PAYLOAD:
                    raise PeerError("a message of %d bytes" % header.length)
                end = gnutella.HEADER_SIZE + header.length
                if len(self._buffer) >= end:
                    payload = self._buffer[gnutella.HEADER_SIZE:end]
                    self._buffer = self._buffer[end:]
                    return header, payload
            if not self._receive():
                return None

    def send_query(self, text):
        """Sends a query and returns the GUID its hits will carry."""
        guid = bytearray(os.urandom(16))
        guid[8], guid[15] = 0xFF, 0     # as the 0.6 specification marks a modern servent's GUID
        self._send(query(text, bytes(guid)))
        return bytes(guid)

    def next_hit(self, guid, timeout):
        """The next hit for this query, or None when none arrives within timeout seconds. Other
        messages are read and dropped."""
        self._deadline = time.monotonic() + timeout
        while time.monotonic() < self._deadline:
            message = self._message()
            if message is None:
                return None
            header, payload = message
            if header.type == gnutella.HIT and header.guid == guid:
                try:
                    return gnutella.parse_hit(payload)
                except gnutella.MalformedMessage as e:
                    raise PeerError("a hit that cannot be read: %s" % e) from e
        return None

    def close(self):
        self._listener.close()
        if self._socket is not None:
            self._socket.close()
