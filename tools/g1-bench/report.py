"""Compares a Shareaza trace with a gtk-gnutella capture, both in bench format v1.

Writes Markdown with no IP addresses and no GUIDs: it counts hosts and files,
it never names them, and the `hit` annotations are read only for their
disposition.
"""

import argparse
import json
import re
import statistics
import sys
from collections import Counter

import benchfmt
import gnutella
import guess

CLIENTS = ("Shareaza", "gtk-gnutella")
WINDOW_MS = 10_000
MINUTE_MS = 60_000
REPLY_MS = 5_000
SKEW_MS = 10_000    # a send this much before a slot's start still belongs to it
PACING_LATE_MS = 10_000     # an ultrapeer's TCP query later than this after a slot's start is late
PACING_SEEN_MS = 60_000     # a slot's ultrapeer has TCP traffic this long before its deadline
PACING_MAX_LATE_SLOTS = 2   # more late slots than this fail the pacing check (README, section 6)
DISPOSITIONS = ("shown", "bogus", "filtered", "dropped")


def _cell(value):
    """Text safe inside a table cell: no pipes, no control characters."""
    return re.sub(r"[\x00-\x1f\x7f|]", " ", str(value))


def words(text):
    """A query's word set, the key a send is matched to a slot by."""
    return frozenset(text.casefold().split())


def decode_session(trace, origin):
    """Parses a trace once. Returns a dict of the messages the report needs:
    queries (outgoing, each flagged when it is a keyed UDP query), key pings (the times of
    outgoing UDP key pings), hits (incoming), pongs and vendor messages, plus the malformed
    count. Peers are bucketed by minute from `origin`, which both clients share; a message
    before it counts in minute 0."""
    s = {"queries": [], "key_pings": [], "hits": [], "pong_vendors": Counter(),
         "vendor_msgs": Counter(), "vendor_in": [], "vendor_out": {}, "malformed": 0, "peers": {},
         "annotations": [], "tcp": [],
         "last_ms": max((r.time_ms for r in trace.records), default=None)}
    for r in trace.records:
        if isinstance(r, benchfmt.Annotation):
            s["annotations"].append(r.text)
            continue
        peer = (r.addr, r.port, r.udp)
        if not r.udp:
            minute = max(0, (r.time_ms - origin) // MINUTE_MS)
            s["peers"].setdefault(minute, set()).add(peer[:2])
            s["tcp"].append((r.time_ms, peer[:2]))
        try:
            h = gnutella.parse_header(r.raw)
            payload = r.raw[gnutella.HEADER_SIZE:gnutella.HEADER_SIZE + h.length]
            if r.outgoing:
                if h.type in (gnutella.VENDOR, gnutella.VENDOR_STD):
                    s["vendor_out"].setdefault(peer, []).append(r.time_ms)
                if h.type == gnutella.QUERY:
                    keyed = r.udp and guess.kind(h, payload) == guess.KEYED_QUERY
                    s["queries"].append((r.time_ms, h.guid, gnutella.parse_query(payload).text,
                                         keyed, peer[:2], r.udp))
                elif h.type == gnutella.PING and r.udp:
                    if guess.kind(h, payload) == guess.KEY_PING:
                        s["key_pings"].append(r.time_ms)
            elif h.type == gnutella.HIT:
                s["hits"].append((r.time_ms, h.guid, r.udp, gnutella.parse_hit(payload)))
            elif h.type == gnutella.PONG:
                vendor = gnutella.pong_vendor(payload)
                if vendor:
                    s["pong_vendors"][vendor] += 1
            elif h.type in (gnutella.VENDOR, gnutella.VENDOR_STD):
                vtype = gnutella.parse_vendor(payload)
                s["vendor_msgs"][vtype] += 1
                s["vendor_in"].append((vtype, r.time_ms, peer))
        except gnutella.MalformedMessage:
            s["malformed"] += 1
    return s


def attribute_sends(session, slots):
    """Assigns each outgoing query to a slot by its word set. A query belongs to
    the slot whose words it carries when its time is in [start_ms - SKEW_MS, next
    slot's start_ms); the last slot runs to the end of the session. Returns the
    per-slot send lists and the MUIDs attributed to any slot."""
    per_slot = []
    attributed = set()
    for i, slot in enumerate(slots):
        want = words(slot["query"])
        lo = slot["start_ms"] - SKEW_MS
        hi = slots[i + 1]["start_ms"] if i + 1 < len(slots) else None
        sends = [q for q in session["queries"]
                 if lo <= q[0] and (hi is None or q[0] < hi) and words(q[2]) == want]
        attributed.update(q[1] for q in sends)
        per_slot.append(sends)
    return per_slot, attributed


def attribute_key_pings(session, slots):
    """Assigns each key ping to a slot by time alone, since a key ping carries no words. A
    slot takes [start_ms, next slot's start_ms), the first one from start_ms - SKEW_MS, and the
    last one runs to the end of the session. The slots' SKEW_MS ranges overlap for queries, which
    their words tell apart; a key ping goes to the earlier slot there, as the GUESS phase of a
    search starts after its slot does. Returns the per-slot lists of ping times."""
    per_slot = []
    for i, slot in enumerate(slots):
        lo = slot["start_ms"] - (SKEW_MS if i == 0 else 0)
        hi = slots[i + 1]["start_ms"] if i + 1 < len(slots) else None
        per_slot.append([t for t in session["key_pings"] if lo <= t and (hi is None or t < hi)])
    return per_slot


def guess_counts(key_pings, queries, hits):
    """GUESS traffic as (key pings, keyed UDP queries, UDP hits whose GUID is one of those
    queries'). `queries` are session query tuples, `hits` session hit tuples."""
    keyed = [q for q in queries if q[3]]
    guids = {q[1] for q in keyed}
    return (len(key_pings), len(keyed), sum(1 for h in hits if h[2] and h[1] in guids))


def guess_only_firewalled(queries, hits):
    """(GUESS results, those of them from firewalled hosts found only through GUESS). A download
    from a firewalled host needs a push, which goes back along a connection the host's hits came
    through. A host is known by its servent GUID."""
    guids = {q[1] for q in queries if q[3]}
    found = [h[3] for h in hits if h[2] and h[1] in guids]
    routed = {h[3].servent_guid for h in hits if not h[2]}
    return (sum(len(hit.results) for hit in found),
            sum(len(hit.results) for hit in found
                if hit.push is True and hit.servent_guid not in routed))


def pacing(session, slot, sends, next_start):
    """How long after the slot's start each of the slot's ultrapeers got the slot's TCP query, in
    milliseconds, None for one that never got it, sorted with None last. The slot runs from its
    start to the next slot's start, or to its end for the last one. Its ultrapeers are the peers
    with TCP traffic both in the PACING_SEEN_MS before the deadline (the start plus
    PACING_LATE_MS) and during the slot, so a neighbour that connects after the deadline, or was
    gone before the slot, is not one of them."""
    lo = slot["start_ms"]
    hi = slot["end_ms"] if next_start is None else next_start
    deadline = lo + PACING_LATE_MS
    first = {}
    for q in sends:
        if not q[5]:
            first[q[4]] = min(first.get(q[4], q[0]), q[0])
    seen = {p for t, p in session["tcp"] if deadline - PACING_SEEN_MS <= t < deadline}
    during = {p for t, p in session["tcp"] if lo <= t < hi}
    delays = [max(0, first[p] - lo) if p in first else None for p in seen & during]
    return sorted(delays, key=lambda d: (d is None, d))


def is_late(delays):
    return not delays or any(d is None or d > PACING_LATE_MS for d in delays)


def group_slot(session, slot, sends, attributed, next_start=None, pings=()):
    """Per-slot metrics of one client. Returns a dict.

    `sends` are the slot's attributed sends and `pings` its key ping times. Hits count only
    inside the slot's length from the client's own first send; later hits for the slot's MUIDs
    go in `late`."""
    want = words(slot["query"])
    lo = slot["start_ms"] - SKEW_MS
    in_range = [q for q in session["queries"]
                if lo <= q[0] and (next_start is None or q[0] < next_start)]
    unmatched = [q for q in in_range if words(q[2]) != want and q[1] not in attributed]
    muids = {q[1] for q in sends}
    first_send = min((q[0] for q in sends), default=None)
    every = [h for h in session["hits"] if h[1] in muids]
    if first_send is None:
        every = []
    limit = None if first_send is None else first_send + (slot["end_ms"] - slot["start_ms"])
    hits = [h for h in every if h[0] < limit]
    files = set()
    hosts = set()
    firewalled = set()
    results = 0
    for _t, _guid, _udp, hit in hits:
        host = (hit.ip, hit.port, hit.servent_guid)
        hosts.add(host)
        if hit.push is True:
            firewalled.add(host)
        results += len(hit.results)
        for res in hit.results:
            files.add(res.sha1.upper() if res.sha1 else (res.name.casefold(), res.size))
    times = sorted(h[0] for h in hits)
    windows = []
    if hits:
        base = first_send
        for t in times:
            i = max(0, (t - base) // WINDOW_MS)
            windows.extend([0] * (i + 1 - len(windows)))
            windows[i] += 1
    delays = pacing(session, slot, sends, next_start)
    return {"sends": len(sends), "unmatched": len(unmatched), "hits": len(hits),
            "tcp_delays_ms": delays, "pacing_late": is_late(delays),
            "guess": guess_counts(pings, sends, hits),
            "late": len(every) - len(hits), "results": results,
            "files": len(files), "hosts": len(hosts), "firewalled": len(firewalled),
            "tcp": sum(1 for h in hits if not h[2]), "udp": sum(1 for h in hits if h[2]),
            "first_hit_s": max(0, times[0] - first_send) / 1000 if hits else None,
            "windows": windows}


def hundredths(a, b):
    """The ratio a / b in hundredths, rounded half up, or None when b is 0. The report prints it
    and compare.py decides on it, so both see the same value."""
    return None if b == 0 else (200 * a + b) // (2 * b)


def ratio(a, b, valid=True):
    h = hundredths(a, b)
    return "n/a" if h is None or not valid else "%d.%02d" % divmod(h, 100)


def _table(header, rows):
    out = ["| %s |" % " | ".join(header), "|%s|" % "|".join(["---"] * len(header))]
    out += ["| %s |" % " | ".join(_cell(c) for c in row) for row in rows]
    return out


def guess_cell(counts):
    return "%d / %d / %d" % counts


def render_slot(slot, sh, gt):
    seconds = lambda m: "n/a" if m["first_hit_s"] is None else "%.1f" % m["first_hit_s"]
    both = sh["sends"] > 0 and gt["sends"] > 0
    windows = lambda m: ", ".join(map(str, m["windows"])) or "none"
    delays = lambda m: ", ".join("not sent" if d is None else "%.1f" % (d / 1000)
                                 for d in m["tcp_delays_ms"]) or "none"
    rows = [
        ("sends", sh["sends"], gt["sends"]),
        ("unmatched queries", sh["unmatched"], gt["unmatched"]),
        ("hit messages", sh["hits"], gt["hits"]),
        ("hits after the slot", sh["late"], gt["late"]),
        ("results", sh["results"], gt["results"]),
        ("distinct files", sh["files"], gt["files"]),
        ("distinct hosts", sh["hosts"], gt["hosts"]),
        ("firewalled hosts", sh["firewalled"], gt["firewalled"]),
        ("hits by transport (TCP / UDP)", "%d / %d" % (sh["tcp"], sh["udp"]),
         "%d / %d" % (gt["tcp"], gt["udp"])),
        ("GUESS (key pings / keyed queries / GUESS hits)",
         *(guess_cell(m["guess"]) for m in (sh, gt))),
        ("time to first hit (s)", seconds(sh), seconds(gt)),
        ("TCP query delay per ultrapeer (s)", delays(sh), delays(gt)),
        ("hits per 10 s window", windows(sh), windows(gt)),
        ("ratio files (Shareaza / gtk-gnutella)", ratio(sh["files"], gt["files"], both), ""),
        ("ratio hosts (Shareaza / gtk-gnutella)", ratio(sh["hosts"], gt["hosts"], both), ""),
    ]
    return ["### %s" % _cell(slot["query"]), ""] + _table(("", *CLIENTS), rows) + [""]


def session_facts(session):
    """Integrity figures of one client's trace."""
    dropped = [0, 0]
    disabled = []
    versions = []
    open_session = False
    for text in session["annotations"]:
        fields = text.split("\t")
        open_session = {"start": True, "stop": False}.get(fields[0], open_session)
        try:
            if fields[0] == "stop":
                dropped[0] += int(fields[1])
                dropped[1] += int(fields[2])
            elif fields[0] == "dump-disabled":
                name = fields[1] if len(fields) > 1 and fields[1] else "unknown"
                if len(fields) > 2 and fields[2]:
                    name += " (%s)" % fields[2]
                disabled.append(name)
            elif (fields[0] == "start" and len(fields) > 2
                  and fields[2] not in versions):
                versions.append(fields[2])
        except (ValueError, IndexError):
            pass
    return {"dropped": dropped, "disabled": sorted(set(disabled)), "versions": versions,
            "no_stop": open_session}


def incomplete_reasons(name, trace, facts, last_ms=None, slots_end=None):
    reasons = []
    if facts["no_stop"]:
        reasons.append("ended without stop: client killed or capture aborted")
    if last_ms is not None and slots_end is not None and last_ms < slots_end:
        reasons.append("trace ends before the last query's slot")
    if facts["disabled"]:
        reasons.append("dump disabled (%s)" % ", ".join(facts["disabled"]))
    if any(facts["dropped"]):
        reasons.append("%d records / %d bytes dropped" % tuple(facts["dropped"]))
    if trace.damaged_bytes:
        reasons.append("%d damaged bytes" % trace.damaged_bytes)
    if trace.truncated_bytes:
        reasons.append("%d truncated bytes" % trace.truncated_bytes)
    return ["%s capture is incomplete: %s" % (name, "; ".join(reasons))] if reasons else []


def dispositions(session):
    counts = Counter()
    for text in session["annotations"]:
        fields = text.split("\t")
        if fields[0] == "hit" and len(fields) > 4:
            counts[fields[4]] += 1
    return counts


def answered_types(session):
    """Labels of the received vendor-message types with at least one instance
    followed by an outgoing vendor message to the same peer within REPLY_MS."""
    out = set()
    for vtype, t, peer in session["vendor_in"]:
        if any(t <= o <= t + REPLY_MS for o in session["vendor_out"].get(peer, ())):
            out.add("%s %d v%d" % vtype)
    return out


def render_session(traces, sessions, facts):
    out = ["## Per session", ""]
    per = lambda f: tuple(f(i) for i in range(2))
    rows = [
        ("client version", *per(lambda i: ", ".join(facts[i]["versions"]) or "unknown")),
        ("truncated bytes", *per(lambda i: traces[i].truncated_bytes)),
        ("damaged bytes (spans)", *per(
            lambda i: "%d (%d)" % (traces[i].damaged_bytes, traces[i].damaged_spans))),
        ("malformed messages", *per(lambda i: sessions[i]["malformed"])),
        ("dropped records / bytes", *per(lambda i: "%d / %d" % tuple(facts[i]["dropped"]))),
        ("GUESS in the whole trace (key pings / keyed queries / GUESS hits)",
         *per(lambda i: guess_cell(guess_counts(
             sessions[i]["key_pings"], sessions[i]["queries"], sessions[i]["hits"])))),
        ("GUESS results in the whole trace (all / from firewalled hosts found only through GUESS)",
         *per(lambda i: "%d / %d" % guess_only_firewalled(
             sessions[i]["queries"], sessions[i]["hits"]))),
        ("dump disabled", *per(lambda i: ", ".join(facts[i]["disabled"]) or "none")),
    ]
    out += _table(("", *CLIENTS), rows) + [""]

    minutes = max([k + 1 for s in sessions for k in s["peers"]], default=0)
    rows = [("minute %d" % m, *per(lambda i: len(sessions[i]["peers"].get(m, ()))))
            for m in range(minutes)]
    out += ["### Ultrapeers with traffic, per minute", ""]
    out += _table(("", *CLIENTS), rows) + [""]

    vendors = [Counter({"%s (pong)" % k: v for k, v in s["pong_vendors"].items()})
               + Counter({"%s (hit)" % k: v
                          for k, v in Counter(h[3].vendor for h in s["hits"]
                                              if h[3].vendor).items()})
               for s in sessions]
    out += ["### Vendor codes", ""]
    out += _table(("", *CLIENTS), [(k, vendors[0][k], vendors[1][k])
                                   for k in sorted(set(vendors[0]) | set(vendors[1]))]) + [""]

    msgs = [Counter({"%s %d v%d" % k: v for k, v in s["vendor_msgs"].items()})
            for s in sessions]
    answered = answered_types(sessions[0])
    out += ["### Vendor messages received", ""]
    out += _table(("", *CLIENTS, "Shareaza reply"), [
        (k, msgs[0][k], msgs[1][k],
         ("answered" if k in answered else "unanswered") if msgs[0][k] else "")
        for k in sorted(set(msgs[0]) | set(msgs[1]))])
    out += ["", "Heuristic: a type is answered when a received message of it was followed by "
            "an outgoing vendor message to the same peer within %d s." % (REPLY_MS // 1000), ""]

    counts = dispositions(sessions[0])
    names = list(DISPOSITIONS) + sorted(set(counts) - set(DISPOSITIONS))
    out += ["### Result dispositions (Shareaza)", ""]
    out += _table(("disposition", "results"), [(n, counts[n]) for n in names]) + [""]
    return out


def summarise(metrics):
    """A client's searches over the session, from its per-slot metrics. A search counts only
    when the client sent it. The median time to first hit is over the searches with a hit
    inside their slot, never counting a missing hit as zero; `empty` counts the searches sent
    whose slot brought no result."""
    sent = [m for m in metrics if m["sends"]]
    times = [m["first_hit_s"] for m in sent if m["first_hit_s"] is not None]
    return {"sent": len(sent), "first_hit_s": statistics.median(times) if times else None,
            "with_hit": len(times), "empty": sum(1 for m in sent if not m["results"]),
            "slots": len(metrics), "late_slots": sum(1 for m in metrics if m["pacing_late"])}


def summary_rows(summaries):
    """Table rows of client summaries, one column each."""
    def first_hit(m):
        value = "n/a" if m["first_hit_s"] is None else "%.1f" % m["first_hit_s"]
        return "%s (n = %d)" % (value, m["with_hit"])

    def empty(m):
        if not m["sent"]:
            return "n/a"
        percent = (200 * m["empty"] + m["sent"]) // (2 * m["sent"])     # half up
        return "%d of %d (%d%%)" % (m["empty"], m["sent"], percent)

    return [("searches sent", *(m["sent"] for m in summaries)),
            ("median time to first hit (s)", *(first_hit(m) for m in summaries)),
            ("searches with no results", *(empty(m) for m in summaries)),
            ("late slots (pacing)", *("%d of %d" % (m["late_slots"], m["slots"])
                                      for m in summaries))]


def render_summary(summaries):
    return ["## Summary per client", ""] + _table(("", *CLIENTS), summary_rows(summaries)) + [""]


FORMAT = "g1-bench-report/2"


def build_report(shareaza, gtkg, slots, notes, settings=()):
    return build(shareaza, gtkg, slots, notes, settings)[0]


def build(shareaza, gtkg, slots, notes, settings=()):
    """The report's Markdown and the data `compare.py` reads, as (text, data)."""
    traces = (shareaza, gtkg)
    # One minute origin for both clients, so a "minute N" row is the same wall-clock minute.
    times = [r.time_ms for t in traces for r in t.records if isinstance(r, benchfmt.Message)]
    origin = slots[0]["start_ms"] if slots else min(times, default=0)
    sessions = tuple(decode_session(t, origin) for t in traces)
    facts = tuple(session_facts(s) for s in sessions)
    conditions = list(notes) + ["setting: %s" % t for t in settings]
    slots_end = slots[-1]["end_ms"] if slots else None
    attribution = [attribute_sends(s, slots) for s in sessions]
    ping_slots = [attribute_key_pings(s, slots) for s in sessions]
    for i, slot in enumerate(slots):
        for name, (per_slot, _) in zip(CLIENTS, attribution):
            if not per_slot[i]:
                conditions.append("no sends from %s for query %d" % (name, i + 1))
    complete = {}
    for name, t, f, s in zip(CLIENTS, traces, facts, sessions):
        reasons = incomplete_reasons(name, t, f, s["last_ms"], slots_end)
        complete[name] = not reasons
        conditions += reasons
    metrics = []
    for i, slot in enumerate(slots):
        next_start = slots[i + 1]["start_ms"] if i + 1 < len(slots) else None
        metrics.append(tuple(group_slot(s, slot, a[0][i], a[1], next_start, p[i])
                             for s, a, p in zip(sessions, attribution, ping_slots)))
    summaries = [summarise([m[c] for m in metrics]) for c in range(2)]
    if summaries[0]["late_slots"] > PACING_MAX_LATE_SLOTS:
        conditions.append("Shareaza fails the pacing check (%d late slots)"
                          % summaries[0]["late_slots"])
    out = ["# G1 search comparison", "", "## Conditions", ""]
    out += ["- %s" % _cell(n) for n in conditions] or ["none"]
    out += [""] + render_summary(summaries)
    out += ["## Per query", ""]
    for slot, pair in zip(slots, metrics):
        out += render_slot(slot, *pair)
    out += render_session(traces, sessions, facts)
    data = {"format": FORMAT, "notes": list(notes), "settings": list(settings),
            "complete": complete,
            "versions": {c: f["versions"] for c, f in zip(CLIENTS, facts)},
            "slots": [dict(slot, **dict(zip(CLIENTS, pair))) for slot, pair in zip(slots, metrics)],
            "summary": dict(zip(CLIENTS, summaries))}
    return "\n".join(out) + "\n", data


def _load_slots(path):
    with open(path, encoding="utf-8") as f:
        slots = json.load(f)
    for s in slots:
        if not (isinstance(s, dict) and isinstance(s.get("query"), str)
                and isinstance(s.get("start_ms"), int) and isinstance(s.get("end_ms"), int)):
            raise ValueError("%s: each slot needs query, start_ms and end_ms" % path)
    seen = {}
    for i, s in enumerate(slots):
        if s["end_ms"] < s["start_ms"]:
            raise ValueError("%s: slot %d ends before its start" % (path, i + 1))
        if i and s["start_ms"] <= slots[i - 1]["start_ms"]:
            raise ValueError("%s: slots must be sorted by increasing start_ms (slot %d is out of order)"
                             % (path, i + 1))
        key = words(s["query"])
        if key in seen:
            raise ValueError("%s: slots %d and %d have the same words; a send could not be "
                             "told apart" % (path, seen[key], i + 1))
        seen[key] = i + 1
    return slots


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--shareaza", nargs="+", required=True, metavar="FILE")
    p.add_argument("--gtkg", nargs="+", required=True, metavar="FILE")
    p.add_argument("--slots", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--note", action="append", default=[], metavar="TEXT")
    p.add_argument("--setting", action="append", default=[], metavar="TEXT")
    p.add_argument("--json", metavar="FILE")
    args = p.parse_args(argv)
    try:
        text, data = build(benchfmt.read_trace(args.shareaza), benchfmt.read_trace(args.gtkg),
                           _load_slots(args.slots), args.note, args.setting)
        with open(args.out, "w", encoding="utf-8") as f:
            f.write(text)
        if args.json:
            with open(args.json, "w", encoding="utf-8") as f:
                json.dump(data, f, indent=1)
    except (benchfmt.TraceFormatError, OSError, ValueError) as e:
        sys.stderr.write("report.py: %s\n" % e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
