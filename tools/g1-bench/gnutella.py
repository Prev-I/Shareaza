"""Decoder for the Gnutella 1 messages the bench report needs.

GGEP items are COBS-decoded; deflate-compressed items are returned raw, except a
query's XQ, which parse_query inflates.
"""

import base64
import re
import struct
import zlib
from collections import namedtuple

PING = 0x00
PONG = 0x01
BYE = 0x02
QRP = 0x30
VENDOR = 0x31
VENDOR_STD = 0x32
PUSH = 0x40
QUERY = 0x80
HIT = 0x81

HEADER_SIZE = 23

Header = namedtuple("Header", "guid type ttl hops length")
Query = namedtuple("Query", "text urns")
Result = namedtuple("Result", "name size sha1")
Hit = namedtuple("Hit", "ip port results vendor push servent_guid")

_QHD_PUSH = 0x01


class MalformedMessage(Exception):
    pass


def _text(data):
    return data.decode("utf-8", errors="replace")


def parse_header(raw):
    if len(raw) < HEADER_SIZE:
        raise MalformedMessage("short header")
    length = struct.unpack_from("<I", raw, 19)[0]
    return Header(bytes(raw[:16]), raw[16], raw[17], raw[18], length)


def cobs_decode(data):
    """Standard COBS: a code byte n stands for n-1 data bytes, then a 0x00
    unless n is 0xFF or the input ends. Returns None on damage."""
    out = bytearray()
    pos = 0
    while pos < len(data):
        n = data[pos]
        if n == 0 or pos + n > len(data):
            return None
        out += data[pos + 1:pos + n]
        pos += n
        if n != 0xFF and pos < len(data):
            out.append(0)
    return bytes(out)


def ggep_items(data):
    """Returns [(id, value)] of a GGEP block; stops quietly at damage.
    COBS-encoded items are decoded; deflate-compressed ones stay raw."""
    return _decoded(_ggep_entries(data))


def _decoded(entries, strict=False):
    out = []
    for ident, flags, value in entries:
        if flags & 0x40 and not flags & 0x20:
            value = cobs_decode(value)
            if value is None:
                if strict:
                    raise MalformedMessage("damaged COBS in GGEP item %s" % ident)
                continue
        out.append((ident, value))
    return out


def _ggep_block(data, start):
    """Parses the GGEP block at data[start] (its 0xC3 byte).
    Returns (entries, end, ok). A malformed block yields no entries at all, as
    Shareaza's CGGEPBlock::ReadFromPacket fails the whole block."""
    items = []
    pos = start + 1
    while pos < len(data):
        flags = data[pos]
        pos += 1
        idlen = flags & 0x0F
        if idlen == 0 or pos + idlen > len(data):
            return [], len(data), False
        ident = _text(data[pos:pos + idlen])
        pos += idlen
        length = 0
        done = False
        for _ in range(3):
            if pos >= len(data):
                return [], len(data), False
            b = data[pos]
            pos += 1
            length = (length << 6) | (b & 0x3F)
            if b & 0x40:
                done = True
                break
        if not done or pos + length > len(data):
            return [], len(data), False
        items.append((ident, flags, bytes(data[pos:pos + length])))
        pos += length
        if flags & 0x80:
            return items, pos, True
    return items, pos, True


def _ggep_entries(data):
    if not data or data[0] != 0xC3:
        return []
    return _ggep_block(data, 0)[0]


def _walk_ext(ext):
    """Walks an extension block item by item, as Shareaza does. Returns
    (text items, GGEP entries). At an item boundary 0xC3 starts a GGEP block, 0x1C
    is a separator and 0x00 ends the block; any other item runs to the next 0x1C
    or 0x00. A malformed GGEP block ends the walk."""
    texts = []
    entries = []
    pos = 0
    while pos < len(ext):
        b = ext[pos]
        if b == 0x00:
            break
        if b == 0x1C:
            pos += 1
        elif b == 0xC3:
            items, pos, ok = _ggep_block(ext, pos)
            entries.extend(items)
            if not ok:
                break
        else:
            stop = pos
            while stop < len(ext) and ext[stop] not in (0x00, 0x1C):
                stop += 1
            texts.append(ext[pos:stop])
            pos = stop
    return texts, entries


def ext_ggep(ext, strict=False):
    """Returns [(id, value)] of every GGEP block in an extension block, walked as Shareaza
    does (see _walk_ext), with the decoding of ggep_items. With strict, an item whose COBS
    does not decode raises MalformedMessage instead of being skipped."""
    return _decoded(_walk_ext(ext)[1], strict)


def query_ggep(payload, strict=False):
    """The GGEP items of a query payload."""
    if len(payload) < 3:
        raise MalformedMessage("short query")
    nul = payload.find(b"\0", 2)
    if nul < 0:
        raise MalformedMessage("query text not terminated")
    return ext_ggep(payload[nul + 1:], strict)


def _urns(ext):
    return [_text(part) for part in _walk_ext(ext)[0] if part[:4].lower() == b"urn:"]


def parse_query(payload):
    """The text is a non-empty GGEP "XQ" when there is one, else the text field:
    the text field may be cut, XQ holds the full query, and gtk-gnutella reads it.
    COBS is decoded, then a deflated XQ is inflated (zlib, as Shareaza writes it); an XQ
    that does not decode is skipped."""
    if len(payload) < 3:
        raise MalformedMessage("short query")
    rest = payload[2:]
    nul = rest.find(b"\0")
    if nul < 0:
        raise MalformedMessage("query text not terminated")
    text = _text(rest[:nul])
    ext = rest[nul + 1:]
    for ident, flags, value in _walk_ext(ext)[1]:
        if ident != "XQ":
            continue
        if flags & 0x40:
            value = cobs_decode(value)
        if value and flags & 0x20:
            value = _inflate(value)
        if value:
            text = _text(value)
            break
    return Query(text, _urns(ext))


# Longest inflated GGEP value accepted, in bytes; a query is far shorter.
MAX_INFLATED = 4096


def _inflate(data):
    """zlib-inflates data, or returns None if it is damaged or inflates past MAX_INFLATED."""
    d = zlib.decompressobj()
    try:
        out = d.decompress(data, MAX_INFLATED)
    except zlib.error:
        return None
    return out if d.eof else None


# The SHA-1 and the Tiger tree root in base32.
_BITPRINT = re.compile("([A-Za-z2-7]{32})[.][A-Za-z2-7]{39}")


def _sha1(ext):
    for urn in _urns(ext):
        if urn.lower().startswith("urn:sha1:"):
            return urn[9:]
        if urn.lower().startswith("urn:bitprint:"):
            bitprint = _BITPRINT.fullmatch(urn[13:])
            if bitprint:
                return bitprint.group(1)
    # GGEP "H": type byte 1 (SHA1) or 2 (bitprint, SHA1 first). COBS is decoded, deflate
    # is not.
    for ident, flags, value in _walk_ext(ext)[1]:
        if ident != "H" or flags & 0x20:
            continue
        if flags & 0x40:
            value = cobs_decode(value)
        if not value:
            continue
        if (value[0] == 1 and len(value) == 21) or (value[0] == 2 and len(value) == 45):
            return base64.b32encode(value[1:21]).decode("ascii")
    return None


def parse_hit(payload):
    if len(payload) < 11 + 16:
        raise MalformedMessage("short hit")
    count = payload[0]
    if count == 0:
        raise MalformedMessage("zero result count")
    port = struct.unpack_from("<H", payload, 1)[0]
    ip = ".".join(str(b) for b in payload[3:7])
    guid = bytes(payload[-16:])
    body = payload[:-16]
    pos = 11
    results = []
    for _ in range(count):
        if pos + 8 > len(body):
            raise MalformedMessage("truncated result")
        _index, size = struct.unpack_from("<II", body, pos)
        pos += 8
        n1 = body.find(b"\0", pos)
        if n1 < 0:
            raise MalformedMessage("unterminated file name")
        name = _text(body[pos:n1])
        n2 = body.find(b"\0", n1 + 1)
        if n2 < 0:
            raise MalformedMessage("unterminated result extension")
        results.append(Result(name, size, _sha1(body[n1 + 1:n2])))
        pos = n2 + 1
    vendor = None
    push = None
    trailer = body[pos:]
    # As Shareaza: the vendor only when 4 bytes remain, the open-data size only
    # when one more does.
    if len(trailer) >= 4:
        vendor = _text(trailer[:4])
    if len(trailer) >= 5:
        opensize = trailer[4]
        if len(trailer) < 5 + opensize:
            raise MalformedMessage("truncated open data")
        flags = trailer[5:5 + opensize]
        # Shareaza QueryHit.cpp: the second byte says whether the push bit is
        # meaningful, the first gives its value.
        if len(flags) >= 2 and flags[1] & _QHD_PUSH:
            push = bool(flags[0] & _QHD_PUSH)
    return Hit(ip, port, results, vendor, push, guid)


def parse_vendor(payload):
    if len(payload) < 8:
        raise MalformedMessage("short vendor message")
    vendor = _text(payload[:4])
    selector, version = struct.unpack_from("<HH", payload, 4)
    return vendor, selector, version


def pong_vendor(payload):
    """The vendor code from the GGEP VC item of a pong, or None."""
    if len(payload) <= 14:
        return None
    for ident, value in ggep_items(payload[14:]):
        if ident == "VC" and len(value) >= 4:
            return _text(value[:4])
    return None
