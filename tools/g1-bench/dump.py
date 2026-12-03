"""Prints a G1 bench trace, one line per record."""

import sys
from datetime import datetime, timezone

import benchfmt
import gnutella

_NAMES = {gnutella.PING: "PING", gnutella.PONG: "PONG", gnutella.BYE: "BYE",
          gnutella.QRP: "QRP", gnutella.VENDOR: "VENDOR",
          gnutella.VENDOR_STD: "VENDOR_STD", gnutella.PUSH: "PUSH",
          gnutella.QUERY: "QUERY", gnutella.HIT: "HIT"}


def summarize(raw):
    try:
        h = gnutella.parse_header(raw)
        payload = raw[gnutella.HEADER_SIZE:gnutella.HEADER_SIZE + h.length]
        name = _NAMES.get(h.type, "0x%02x" % h.type)
        head = "%s ttl=%d hops=%d len=%d" % (name, h.ttl, h.hops, h.length)
        if h.type == gnutella.QUERY:
            q = gnutella.parse_query(payload)
            return "%s text=%r urns=%d" % (head, q.text, len(q.urns))
        if h.type == gnutella.HIT:
            x = gnutella.parse_hit(payload)
            return "%s results=%d vendor=%s push=%s" % (head, len(x.results), x.vendor, x.push)
        if h.type in (gnutella.VENDOR, gnutella.VENDOR_STD):
            v, s, ver = gnutella.parse_vendor(payload)
            return "%s %s sel=%d ver=%d" % (head, v, s, ver)
        if h.type == gnutella.PONG:
            return "%s vendor=%s" % (head, gnutella.pong_vendor(payload))
        return head
    except gnutella.MalformedMessage as e:
        return "MALFORMED (%s)" % e


def format_record(r):
    stamp = datetime.fromtimestamp(r.time_ms / 1000, timezone.utc).strftime("%H:%M:%S.%f")[:-3]
    if isinstance(r, benchfmt.Annotation):
        return "%s NOTE %s" % (stamp, r.text)
    addr = "[%s]" % r.addr if r.ipv6 else r.addr
    return "%s %s %s %s:%d %s" % (stamp, "out" if r.outgoing else "in",
                                  "udp" if r.udp else "tcp", addr, r.port,
                                  summarize(r.raw))


def main(argv):
    if not argv:
        sys.stderr.write("usage: dump.py FILE...\n")
        return 2
    try:
        trace = benchfmt.read_trace(argv)
    except (benchfmt.TraceFormatError, OSError) as e:
        sys.stderr.write("dump.py: %s\n" % e)
        return 1
    for r in trace.records:
        print(format_record(r))
    print("truncated tail: %d bytes" % trace.truncated_bytes)
    print("damaged: %d bytes in %d spans" % (trace.damaged_bytes, trace.damaged_spans))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
