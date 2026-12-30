"""Reader and writer of the client's saved host cache, Data/HostCache.dat, version 21.

The layout is CHostCache::Serialize in shareaza/HostCache.cpp, stored through an MFC CArchive:
int32 version, a count of records, and for each record its int32 protocol, a count of hosts and
the hosts. Integers are little-endian. A count is a WORD, or 0xFFFF and a DWORD. A string is FF FE
FF, its length as a BYTE, or as 0xFF and a WORD, then UTF-16LE text.
"""

import ipaddress
import struct
from dataclasses import dataclass

VERSION = 21

# PROTOCOLID in shareaza/StdAfx.h
G1, G2, ED2K, HTTP, FTP, BT, KAD, DC = range(1, 9)


class HostCacheError(Exception):
    pass


@dataclass
class Host:
    address: str
    port: int
    udp_port: int = 0
    added: int = 0
    seen: int = 0
    vendor: str = ""
    name: str = ""
    country: str = ""
    user_count: int = 0
    user_limit: int = 0
    key: int = 0


class _Reader:
    def __init__(self, data):
        self._data = data
        self._pos = 0

    def take(self, size):
        end = self._pos + size
        if end > len(self._data):
            raise HostCacheError("the file ends at byte %d, inside a value" % len(self._data))
        part = self._data[self._pos:end]
        self._pos = end
        return part

    def number(self, form="<I"):
        return struct.unpack(form, self.take(struct.calcsize(form)))[0]

    def count(self):
        n = self.number("<H")
        return n if n != 0xFFFF else self.number()

    def string(self):
        start = self._pos
        if self.take(3) != b"\xff\xfe\xff":
            raise HostCacheError("no Unicode string at byte %d" % start)
        n = self.number("<B")
        if n == 0xFF:
            n = self.number("<H")
            if n == 0xFFFF:
                raise HostCacheError("a string of 65,534 characters or more at byte %d" % start)
        return self.take(2 * n).decode("utf-16-le", errors="replace")

    def left(self):
        return len(self._data) - self._pos


def _read_host(r):
    v6, v4 = r.take(16), r.take(4)
    address = str(ipaddress.IPv4Address(v4) if any(v4) or not any(v6) else ipaddress.IPv6Address(v6))
    host = Host(address, r.number("<H"))
    host.added, host.seen, _ = r.number(), r.number(), r.number()
    first = r.take(1)
    if first != b"\0":
        host.vendor = (first + r.take(3)).decode("latin-1")
    host.name = r.string()
    if host.name:
        r.string()      # description
    host.user_count, host.user_limit = r.number(), r.number()
    r.take(5 * 4)       # five values not used here
    host.key = r.number()
    if host.key:
        r.take(4 + 4 + 16)      # three values not used here
    r.take(4 * 4)       # four values not used here
    host.country = r.string()
    r.take(4 + 20)      # DHT, BitTorrent GUID
    host.udp_port = r.number("<H")
    r.take(16 + 1 + 4)  # GUID, Kademlia version, connect time
    for _ in range(3):  # user, password, unresolved address
        r.string()
    return host


def read(data):
    """Returns [(protocol, [Host])], one entry for each record, in file order."""
    r = _Reader(data)
    version = r.number()
    if version != VERSION:
        raise HostCacheError("version %d, not %d" % (version, VERSION))
    records = []
    for _ in range(r.count()):
        protocol = r.number("<i")
        records.append((protocol, [_read_host(r) for _ in range(r.count())]))
    if r.left():
        raise HostCacheError("%d bytes after the last record" % r.left())
    return records


def _string(text):
    data = text.encode("utf-16-le")
    if len(data) // 2 >= 0xFF:
        raise ValueError("a string of %d characters is not supported" % (len(data) // 2))
    return b"\xff\xfe\xff" + bytes([len(data) // 2]) + data


def _count(items):
    if len(items) >= 0xFFFF:
        raise ValueError("%d entries are not supported" % len(items))
    return struct.pack("<H", len(items))


def _write_host(h):
    ip = ipaddress.ip_address(h.address)
    out = ip.packed + bytes(4) if ip.version == 6 else bytes(16) + ip.packed
    out += struct.pack("<HIII", h.port, h.added, h.seen, 0)
    if len(h.vendor) not in (0, 4):
        raise ValueError("a vendor code has 4 letters, not %r" % h.vendor)
    out += h.vendor.encode("latin-1") if h.vendor else b"\0"
    out += _string(h.name)
    if h.name:
        out += _string("")
    out += struct.pack("<II", h.user_count, h.user_limit) + bytes(5 * 4)
    out += struct.pack("<I", h.key)
    if h.key:
        out += bytes(4 + 4 + 16)
    return out + bytes(4 * 4) + _string(h.country) + bytes(4 + 20) + struct.pack("<H", h.udp_port) \
        + bytes(16 + 1 + 4) + _string("") * 3


def write(records):
    """The bytes of a file with these records: [(protocol, [Host])]."""
    out = struct.pack("<i", VERSION) + _count(records)
    for protocol, hosts in records:
        out += struct.pack("<i", protocol) + _count(hosts) + b"".join(map(_write_host, hosts))
    return out
