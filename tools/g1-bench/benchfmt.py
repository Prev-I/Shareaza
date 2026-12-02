"""Reader and encoder for the G1 bench trace, format version 1.

File: the 8-byte magic, then records. Record: u64 LE Unix time in ms, u8 kind
(0 message, 1 annotation). Message: u8 flags, 16 address bytes, u16 BE port,
then a Gnutella message (23-byte header, payload). Annotation: u16 LE length,
then that many bytes of UTF-8.

Damage. A record is invalid when its time is 2**42 ms or more (a real time is
below 2**41, so a record torn inside its time field reads as invalid), when its kind is neither 0 nor 1, when a message's
flags have bits outside 0x3F or are not exactly one of UDP/TCP and exactly one
of IPV4/IPV6, or when a message's payload length is above 1 MiB. On an invalid
record the reader resynchronises: it scans forward byte by byte for the next
offset where a `start` annotation begins (kind 1, a length that fits in the
file, UTF-8 text beginning with "start<TAB>") and carries on from there. The
skipped bytes are `damaged_bytes`, each skipped run counts once in
`damaged_spans`; with no `start` ahead, the rest of the file is damage. Each
file resynchronises on its own. Bad magic is an error, and a short tail is
`truncated_bytes`.

The format has no sync marker: a damaged span that holds a payload containing
`start<TAB>...` bytes can resynchronise there, yielding a spurious annotation
and usually a second damaged span.

Known limit: the reader notices a tear only when the bytes after it form an
invalid record. A message torn after its flags byte, or an annotation torn after
its kind byte, takes its length (or, if the length was written, its payload)
from the next session's bytes. Unless that length is above 1 MiB, the next
session's `start` is consumed as part of the torn record. That session is then
lost as damage or as a truncated tail. Whether a given tear is caught depends
on the bytes that follow. Start each session without an existing trace file.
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
MAX_TIME_MS = 1 << 42    # about year 2109; real times are below 2**41
MAX_PAYLOAD = 1 << 20    # the capture helper's sanity cap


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
    damaged_bytes: int = 0
    damaged_spans: int = 0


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


def _valid_start(data, pos, end):
    """True when a `start` annotation begins at pos and fits in the file."""
    if end - pos < 11 or data[pos + 8] != 1:
        return False
    if struct.unpack_from("<Q", data, pos)[0] >= MAX_TIME_MS:
        return False
    n = struct.unpack_from("<H", data, pos + 9)[0]
    if n < 6 or end - pos - 11 < n or not data.startswith(b"start\t", pos + 11):
        return False
    try:
        data[pos + 11:pos + 11 + n].decode("utf-8")
    except UnicodeDecodeError:
        return False
    return True


def _next_start(data, pos, end):
    """The offset of the first valid `start` annotation at or after pos, or end."""
    i = data.find(b"start\t", pos + 11)
    while i >= 0:
        if _valid_start(data, i - 11, end):
            return i - 11
        i = data.find(b"start\t", i + 1)
    return end


def valid_flags(flags):
    """True when a message's flags have only bits in 0x3F, exactly one of
    UDP/TCP and exactly one of IPV4/IPV6."""
    return (not flags & ~0x3F
            and bin(flags & (UDP | TCP)).count("1") == 1
            and bin(flags & (IPV4 | IPV6)).count("1") == 1)


def _bad_message(data, body, end):
    """True when a message's flags or payload length are invalid."""
    if not valid_flags(data[body]):
        return True
    if end - body >= 19 + _GNUTELLA_HEADER:
        return struct.unpack_from("<I", data, body + 19 + 19)[0] > MAX_PAYLOAD
    return False


def _read_file(path, records):
    """Appends the file's records; returns (truncated bytes, damaged bytes,
    damaged spans)."""
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < len(MAGIC):
        if MAGIC.startswith(data):
            return len(data), 0, 0    # empty, or cut inside the magic
        raise TraceFormatError("%s: not a G1 bench trace (bad magic)" % path)
    if data[:len(MAGIC)] != MAGIC:
        raise TraceFormatError("%s: not a G1 bench trace (bad magic)" % path)
    pos = len(MAGIC)
    end = len(data)
    damaged = 0
    spans = 0
    while pos < end:
        if end - pos < 9:
            return end - pos, damaged, spans
        time_ms, kind = struct.unpack_from("<QB", data, pos)
        body = pos + 9
        if (kind > 1 or time_ms >= MAX_TIME_MS
                or kind == 0 and end - body >= 1 and _bad_message(data, body, end)):
            nxt = _next_start(data, pos + 1, end)
            damaged += nxt - pos
            spans += 1
            pos = nxt
            continue
        if kind == 0:
            if end - body < 19 + _GNUTELLA_HEADER:
                return end - pos, damaged, spans
            flags = data[body]
            addr = data[body + 1:body + 17]
            port = struct.unpack_from(">H", data, body + 17)[0]
            plen = struct.unpack_from("<I", data, body + 19 + 19)[0]
            total = 19 + _GNUTELLA_HEADER + plen
            if end - body < total:
                return end - pos, damaged, spans
            if flags & IPV6:
                text = str(ipaddress.IPv6Address(addr))
            else:
                text = str(ipaddress.IPv4Address(addr[:4]))
            records.append(Message(time_ms, flags, text, port,
                                   data[body + 19:body + total]))
            pos = body + total
        else:
            if end - body < 2:
                return end - pos, damaged, spans
            n = struct.unpack_from("<H", data, body)[0]
            if end - body - 2 < n:
                return end - pos, damaged, spans
            records.append(Annotation(
                time_ms, data[body + 2:body + 2 + n].decode("utf-8", errors="replace")))
            pos = body + 2 + n
    return 0, damaged, spans


def read_trace(paths):
    records = []
    truncated = damaged = spans = 0
    for path in paths:
        t, d, s = _read_file(path, records)
        truncated += t
        damaged += d
        spans += s
    return TraceRead(records, truncated, damaged, spans)
