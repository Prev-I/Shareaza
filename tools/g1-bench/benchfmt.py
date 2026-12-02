"""Reader and encoder for the G1 bench trace, format version 1.

File: the 8-byte magic, then records. Record: u64 LE Unix time in ms, u8 kind
(0 message, 1 annotation). Message: u8 flags, 16 address bytes, u16 BE port,
then a Gnutella message (23-byte header, payload). Annotation: u16 LE length,
then that many bytes of UTF-8.
"""

import ipaddress
import struct
from dataclasses import dataclass

MAGIC = bytes([0x47, 0x31, 0x42, 0x45, 0x4E, 0x43, 0x48, 0x01])

UDP = 0x01
TCP = 0x02
IPV4 = 0x04
IPV6 = 0x08
TO = 0x10
CTRL = 0x20

_GNUTELLA_HEADER = 23


class TraceFormatError(Exception):
    pass


@dataclass
class Message:
    time_ms: int
    flags: int
    addr: str
    port: int
    raw: bytes

    @property
    def outgoing(self):
        return bool(self.flags & TO)

    @property
    def udp(self):
        return bool(self.flags & UDP)

    @property
    def ipv6(self):
        return bool(self.flags & IPV6)


@dataclass
class Annotation:
    time_ms: int
    text: str


@dataclass
class TraceRead:
    records: list
    truncated_bytes: int


def encode_message(time_ms, outgoing, udp, addr, port, raw):
    ip = ipaddress.ip_address(addr)
    flags = (UDP if udp else TCP) | (TO if outgoing else 0)
    if ip.version == 6:
        flags |= IPV6
        packed = ip.packed
    else:
        flags |= IPV4
        packed = ip.packed + bytes(12)
    return (struct.pack("<QBB", time_ms, 0, flags) + packed
            + struct.pack(">H", port) + bytes(raw))


def encode_annotation(time_ms, text):
    data = text.encode("utf-8")
    if len(data) > 65535:
        cut = 65535
        while cut > 0 and (data[cut] & 0xC0) == 0x80:
            cut -= 1
        data = data[:cut]
    return struct.pack("<QBH", time_ms, 1, len(data)) + data


def _read_file(path, records):
    """Appends the file's records; returns the number of truncated tail bytes."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < len(MAGIC):
        if MAGIC.startswith(data):
            return len(data)    # empty, or cut inside the magic
        raise TraceFormatError("%s: not a G1 bench trace (bad magic)" % path)
    if data[:len(MAGIC)] != MAGIC:
        raise TraceFormatError("%s: not a G1 bench trace (bad magic)" % path)
    pos = len(MAGIC)
    end = len(data)
    while pos < end:
        if end - pos < 9:
            return end - pos
        time_ms, kind = struct.unpack_from("<QB", data, pos)
        body = pos + 9
        if kind == 0:
            if end - body < 19 + _GNUTELLA_HEADER:
                return end - pos
            flags = data[body]
            addr = data[body + 1:body + 17]
            port = struct.unpack_from(">H", data, body + 17)[0]
            plen = struct.unpack_from("<I", data, body + 19 + 19)[0]
            total = 19 + _GNUTELLA_HEADER + plen
            if end - body < total:
                return end - pos
            if flags & IPV6:
                text = str(ipaddress.IPv6Address(addr))
            else:
                text = str(ipaddress.IPv4Address(addr[:4]))
            records.append(Message(time_ms, flags, text, port,
                                   data[body + 19:body + total]))
            pos = body + total
        elif kind == 1:
            if end - body < 2:
                return end - pos
            n = struct.unpack_from("<H", data, body)[0]
            if end - body - 2 < n:
                return end - pos
            records.append(Annotation(
                time_ms, data[body + 2:body + 2 + n].decode("utf-8", errors="replace")))
            pos = body + 2 + n
        else:
            raise TraceFormatError("%s: unknown record kind %d at offset %d" % (path, kind, pos))
    return 0


def read_trace(paths):
    records = []
    truncated = 0
    for path in paths:
        truncated += _read_file(path, records)
    return TraceRead(records, truncated)
