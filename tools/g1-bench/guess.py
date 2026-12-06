"""GUESS 0.2 packets: how to recognize them and what a Shareaza GUESS packet must look like.

A key ping is a ping with an empty GGEP QK; a keyed query is a query with a QK. The check
functions apply the rules of docs/g1/2026-12-06-guess-design.md, "Packet checks", and return the
list of violated rules, empty for a valid packet.
"""

import gnutella

KEY_PING = "key ping"
KEYED_QUERY = "keyed query"

QK_MIN = 4
QK_MAX = 16
LEAF = b"\x00"
_FLAGS_MARK = 0x80
_FLAGS_OOB = 0x04


def _split(raw):
    header = gnutella.parse_header(raw)
    end = gnutella.HEADER_SIZE + header.length
    if len(raw) < end:
        raise gnutella.MalformedMessage("truncated payload")
    return header, raw[gnutella.HEADER_SIZE:end]


def _items(header, payload, strict=False):
    if header.type == gnutella.PING:
        return gnutella.ext_ggep(payload, strict)
    return gnutella.query_ggep(payload, strict)


def _values(items, ident):
    return [value for name, value in items if name == ident]


def kind(header, payload):
    """KEY_PING, KEYED_QUERY or None for a message already split into header and payload."""
    if header.type not in (gnutella.PING, gnutella.QUERY):
        return None
    try:
        keys = _values(_items(header, payload), "QK")
    except gnutella.MalformedMessage:
        return None
    if header.type == gnutella.QUERY:
        return KEYED_QUERY if keys else None
    return KEY_PING if b"" in keys else None


def _check(raw, expected_type, label, rules):
    try:
        header, payload = _split(raw)
        if header.type != expected_type:
            return ["not a %s" % label]
        items = _items(header, payload, strict=True)
    except gnutella.MalformedMessage as e:
        return ["malformed: %s" % e]
    return rules(header, payload, items)


def check_key_ping(raw):
    """Violations of the key ping rules: TTL 1, hops 0, exactly one QK and it is empty, no SCP."""

    def rules(header, _payload, items):
        problems = []
        if header.ttl != 1:
            problems.append("TTL is %d, not 1" % header.ttl)
        if header.hops != 0:
            problems.append("hops is %d, not 0" % header.hops)
        keys = _values(items, "QK")
        if len(keys) != 1:
            problems.append("%d QK items, not 1" % len(keys))
        elif keys[0]:
            problems.append("QK is not empty")
        if _values(items, "SCP"):
            problems.append("SCP item is present")
        return problems

    return _check(raw, gnutella.PING, "ping", rules)


def check_keyed_query(raw):
    """Violations of the keyed query rules: TTL 1, one QK of 4 to 16 bytes, one SCP equal to
    the single byte 0x00, no OOB flag, no SO item, no Z item."""

    def rules(header, payload, items):
        problems = []
        if header.ttl != 1:
            problems.append("TTL is %d, not 1" % header.ttl)
        keys = _values(items, "QK")
        if len(keys) != 1:
            problems.append("%d QK items, not 1" % len(keys))
        elif not QK_MIN <= len(keys[0]) <= QK_MAX:
            problems.append("QK is %d bytes, not %d to %d" % (len(keys[0]), QK_MIN, QK_MAX))
        scp = _values(items, "SCP")
        if len(scp) != 1:
            problems.append("%d SCP items, not 1" % len(scp))
        elif scp[0] != LEAF:
            problems.append("SCP is not the single byte 0x00")
        if payload[0] & _FLAGS_MARK and payload[0] & _FLAGS_OOB:
            problems.append("OOB flag is set")
        if _values(items, "SO"):
            problems.append("SO item is present")
        if _values(items, "Z"):
            problems.append("Z item is present")
        return problems

    return _check(raw, gnutella.QUERY, "query", rules)
