"""Measures with gtk-gnutella what a leaf gains by asking for out-of-band (OOB) hits.

The rules are those of docs/design/2026-12-30-g1-oob-design.md, "First: measure". `run` drives a
session, `pilot` and `pick` choose its queries, and `report` judges the sessions. The report has no
addresses and no GUIDs.
"""

import argparse
import json
import signal
import statistics
import sys
import time
from collections import Counter, namedtuple
from fractions import Fraction

import benchfmt
import gnutella
import guess
from drive import _prepare_out, _wait_until, load_queries, shell_quote
from gtk_capture import ShellError, _on_sigterm, parse_property_value, run_shell
from report import SKEW_MS, _cell, words

STATES = ("on", "off", "control")
WINDOW_MS = 120_000         # how long a run is observed, from its first query
REPEAT_MS = 1_700_000       # gtk-gnutella's node_requery_threshold: an ultrapeer drops a leaf's query
                            # whose words it already had from that leaf less than this ago
ROUND_MS = 1_800_000
QUERIES = 24
MIN_HOSTS = 3               # hosts a query must find with OOB off to count
MIN_QUERIES = 16
MIN_GAIN = Fraction(15, 100)
MIN_GAINING = Fraction(70, 100)
APART_MS = 12 * 3600 * 1000  # between the starts of the two sessions
MAX_SHARED = 1              # ultrapeers that two sessions may have in common

LIME = "LIME"
ACK, REPLY_NUMBER = 11, 12
_FLAGS_MARK = 0x80
_FLAGS_FIREWALLED = 0x40
_FLAGS_OOB = 0x04

SETTING = "send_oob_queries"
# What gtk-gnutella must say before a session starts.
NEEDED = {"configured_peermode": "leaf node", "current_peermode": "leaf node", "enable_g2": "FALSE",
          "enable_guess": "FALSE", "search_reissue_timeout": "0", "search_max_results": "100000",
          "is_firewalled": "FALSE", "is_udp_firewalled": "FALSE"}

Session = namedtuple("Session", "queries offers claims hits guess malformed notes last_ms")
Run = namedtuple("Run", "hosts firewalled other unclaimed late ultrapeers valid offers first_ms gaps_ms sender_firewalled",
                 defaults=(False,))
Judgement = namedtuple("Judgement", "status reasons counted gain noise gaining rows")


def plan(queries):
    """[(round, state, query)]: three rounds over all the queries, with the states rotated."""
    return [(r, STATES[(i + r) % 3], query) for r in range(3) for i, query in enumerate(queries)]


def plan_problem(count, spacing):
    """Why a session of `count` queries every `spacing` seconds cannot be run, or None."""
    if count != QUERIES:
        return "a session has %d queries, not %d" % (QUERIES, count)
    if count * spacing * 1000 < ROUND_MS:
        return ("a round of %d queries every %d s lasts less than 30 minutes, and an ultrapeer drops a "
                "query that comes back too soon" % (count, spacing))
    return None


def decode(records):
    """The messages the measurement needs, each with its time and GUID."""
    s = Session([], [], [], [], [], [], [], max((r.time_ms for r in records), default=0))
    for r in records:
        if isinstance(r, benchfmt.Annotation):
            s.notes.append((r.time_ms, r.text.split("\t")))
            continue
        peer = (r.addr, r.port)
        try:
            h = gnutella.parse_header(r.raw)
            payload = r.raw[gnutella.HEADER_SIZE:gnutella.HEADER_SIZE + h.length]
            if h.type == gnutella.QUERY and r.outgoing:
                if r.udp:
                    if guess.kind(h, payload) == guess.KEYED_QUERY:
                        s.guess.append(r.time_ms)
                    continue
                text = gnutella.parse_query(payload).text
                flags = payload[0] if payload[0] & _FLAGS_MARK else 0
                s.queries.append((r.time_ms, h.guid, words(text), bool(flags & _FLAGS_OOB), peer,
                                  bool(flags & _FLAGS_FIREWALLED)))
            elif h.type == gnutella.HIT and not r.outgoing:
                s.hits.append((r.time_ms, h.guid, peer, r.udp, gnutella.parse_hit(payload)))
            elif h.type in (gnutella.VENDOR, gnutella.VENDOR_STD) and r.udp:
                vendor, selector, version = gnutella.parse_vendor(payload)
                if vendor == LIME and selector == REPLY_NUMBER and not r.outgoing:
                    s.offers.append((r.time_ms, h.guid, peer, version))
                elif vendor == LIME and selector == ACK and r.outgoing:
                    s.claims.append((r.time_ms, h.guid, peer, version))
        except gnutella.MalformedMessage:
            s.malformed.append(r.time_ms)
    return s


def _claim_times(claims, hits):
    """The times from each claim to its first hit, and those between its hits. A claim's hits come over
    UDP from the host it went to, for the same query, before the next claim to that host."""
    first, gaps = [], []
    for start, guid, peer, _ in claims:
        following = min((c[0] for c in claims if c[1:3] == (guid, peer) and c[0] > start), default=None)
        times = sorted(t for t, hit_guid, sender, udp, _ in hits
                       if udp and (hit_guid, sender) == (guid, peer) and t >= start
                       and (following is None or t < following))
        if times:
            first.append(times[0] - start)
            gaps += [b - a for a, b in zip(times, times[1:])]
    return first, gaps


def _sends(session, slot):
    """The queries of the slot's own search. gtk-gnutella also sends the searches of earlier rounds,
    which stay open, to an ultrapeer that connects later: their GUID is older than the slot."""
    start, text = slot["start_ms"] - SKEW_MS, words(slot["query"])
    same = [q for q in session.queries if q[2] == text]
    old = {q[1] for q in same if q[0] < start}
    return [q for q in same if start <= q[0] < slot["start_ms"] + WINDOW_MS and q[1] not in old]


def _repeated(session, send):
    """Whether the ultrapeer had these words from another search so recently that it drops the query."""
    return any(q[2] == send[2] and q[4] == send[4] and q[1] != send[1] and 0 <= send[0] - q[0] < REPEAT_MS
               for q in session.queries)


def measure_run(session, slot):
    """What one run of a query found. Hosts are told apart by servent GUID alone, because a host can
    have another address in a hit that comes over UDP than in one relayed by an ultrapeer."""
    sends = _sends(session, slot)
    guids = {q[1] for q in sends}
    end = min((q[0] for q in sends), default=slot["start_ms"]) + WINDOW_MS
    hits = [h for h in session.hits if h[1] in guids]
    late = sum(1 for h in hits if h[0] > end)
    hits = [h for h in hits if h[0] <= end]
    offers = [o for o in session.offers if o[1] in guids and o[0] <= end]
    claims = [c for c in session.claims if c[1] in guids and c[0] <= end]
    claimed_from = {c[1:3] for c in claims}
    # When each host first offered hits with a version 3 reply number that was then claimed.
    secure = {}
    for t, guid, peer, version in offers:
        if version == 3 and (guid, peer) in claimed_from:
            secure[guid, peer] = min(t, secure.get((guid, peer), t))

    reached = {h[4].servent_guid for h in hits if not h[3]}
    claimed, firewalled, other = set(), set(), set()
    for t, guid, peer, udp, hit in hits:
        if not udp or hit.servent_guid in reached:
            continue
        if t < secure.get((guid, peer), end + 1):
            other.add(hit.servent_guid)
        elif hit.push is True:
            firewalled.add(hit.servent_guid)
        else:
            claimed.add(hit.servent_guid)
    firewalled -= claimed
    other -= claimed | firewalled

    valid = (bool(sends) and all(q[3] == (slot["state"] == "on") for q in sends)
             and not any(q[5] or _repeated(session, q) for q in sends))
    first, gaps = _claim_times(claims, hits)
    return Run(len(reached | claimed), len(firewalled), len(other),
               len({o[1:3] for o in offers} - claimed_from), late, len({q[4] for q in sends}), valid,
               dict(Counter(o[3] for o in offers)), first, gaps, any(q[5] for q in sends))


def _change(value, base):
    return Fraction(value, base) - 1


def _counts(runs):
    return (all(r.valid for r in runs.values()) and len({r.ultrapeers for r in runs.values()}) == 1
            and runs["off"].hosts >= MIN_HOSTS)


def judge(queries, problems=()):
    """Judges a session. `queries` maps each query to its three runs by state, and `problems` lists
    what makes the whole session unusable."""
    rows, gains, noise = [], [], []
    for query, runs in queries.items():
        on, off, control = (runs[state].hosts for state in STATES)
        counts = _counts(runs)
        gain = _change(on, off) if off else None
        same = _change(control, off) if off else None
        if counts:
            gains.append(gain)
            noise.append(abs(same))
        rows.append((query, on, off, control, gain, same, counts))
    reasons = list(problems)
    if len(gains) < MIN_QUERIES:
        reasons.append("%d queries count, and %d are needed" % (len(gains), MIN_QUERIES))
    gain = statistics.median(gains) if gains else None
    level = statistics.median(noise) if noise else None
    gaining = Fraction(sum(1 for g in gains if g > 0), len(gains)) if gains else None
    if reasons:
        status = "inconclusive"
    elif gain >= MIN_GAIN and gain > level and gaining >= MIN_GAINING:
        status = "passed"
    else:
        status = "failed"
    return Judgement(status, reasons, len(gains), gain, level, gaining, rows)


def verdict(statuses):
    """"build", "close" or "inconclusive", from the status of each session."""
    if len(statuses) != 2 or "inconclusive" in statuses:
        return "inconclusive"
    return "build" if statuses == ["passed", "passed"] else "close"


def dependence(sessions):
    """Why two sessions, [(start, ultrapeers)], do not confirm each other, or None."""
    (start, ultrapeers), (other_start, others) = sessions
    if abs(start - other_start) < APART_MS:
        return "the sessions started less than 12 hours apart"
    shared = len(ultrapeers & others)
    if shared > MAX_SHARED:
        return "the sessions have %d ultrapeers in common" % shared
    return None


def _property(shell, name):
    return parse_property_value(shell("print " + name))


def _throttled(shell):
    """How many claims gtk-gnutella has held back since it started, to save bandwidth."""
    for line in shell("stats").splitlines():
        name, _, value = line.strip().rpartition(" ")
        if name == "oob_hits_throttled":
            return int(value)
    raise ShellError("stats has no oob_hits_throttled")


def _ready(name, value):
    # A choice is printed as "{ 0: leaf node }".
    return NEEDED[name] in value if name.endswith("peermode") else value == NEEDED[name]


def drive(steps, spacing, shell, now_ms, sleep, session):
    """Starts each search of the plan in its state, `spacing` seconds apart, and waits for the last
    one's window. Fills `session` as it goes, so that the caller keeps the searches made if a later
    one fails. The setting gets its old value back whatever happens."""
    for name, needed in NEEDED.items():
        found = _property(shell, name)
        if not _ready(name, found):
            raise ShellError("%s is %s and must be %s" % (name, found, needed))
    before = _property(shell, SETTING)
    throttled = _throttled(shell)
    slots = []
    session.update(slots=slots, throttled=None)
    try:
        for round_, state, query in steps:
            start = now_ms()
            shell("set %s %s" % (SETTING, "TRUE" if state == "on" else "FALSE"))
            shell("search add " + shell_quote(query))
            slots.append({"query": query, "round": round_, "state": state, "start_ms": start})
            _wait_until(start + spacing * 1000, now_ms, sleep)
        # The first query may leave a few seconds after the search is added.
        _wait_until(slots[-1]["start_ms"] + WINDOW_MS + SKEW_MS, now_ms, sleep)
        session["throttled"] = _throttled(shell) - throttled
    finally:
        command = "set %s %s" % (SETTING, before)
        try:
            shell(command)
        except (ShellError, OSError) as e:
            sys.stderr.write("oob.py: run `%s` in gtk-gnutella's shell: %s\n" % (command, e))


def capture_problem(trace, session, slots):
    """Why the capture cannot be used for these slots, or None."""
    reasons = []
    if trace.damaged_bytes or trace.truncated_bytes:
        reasons.append("it is damaged")
    first, end = slots[0]["start_ms"], slots[-1]["start_ms"] + WINDOW_MS
    starts = [t for t, fields in session.notes if fields[0] == "start" and t <= first]
    if not starts:
        reasons.append("it starts after the first query")
    elif any(starts[-1] < t <= end and fields[0] in ("start", "stop", "dump-disabled")
             for t, fields in session.notes):
        reasons.append("it was interrupted")
    if session.last_ms < end:
        reasons.append("it ends before the last run")
    if any(fields[0] == "stop" and set(fields[1:]) - {"0"} for _, fields in session.notes):
        reasons.append("records were dropped")
    return "the capture is incomplete: " + ", ".join(reasons) if reasons else None


def _follows_plan(slots):
    queries = [s["query"] for s in slots if s["round"] == 0]
    if len(queries) != QUERIES or [(s["round"], s["state"], s["query"]) for s in slots] != plan(queries):
        return False
    return all(b["start_ms"] - a["start_ms"] >= ROUND_MS for a, b in zip(slots, slots[QUERIES:]))


def _problems(trace, session, data):
    problems = []
    incomplete = capture_problem(trace, session, data["slots"])
    if incomplete:
        problems.append(incomplete)
    if data["throttled"] is None:
        problems.append("the session did not end")
    elif data["throttled"]:
        problems.append("gtk-gnutella held back %d claims" % data["throttled"])
    if not _follows_plan(data["slots"]):
        problems.append("the session did not follow the plan")
    if session.guess:
        problems.append("gtk-gnutella sent GUESS queries")
    return problems


def _percent(value):
    return "-" if value is None else "0.0%" if value == 0 else "%+.1f%%" % (100 * value)


def _seconds(values):
    if not values:
        return "none"
    ordered = sorted(values)
    return "%.1f median, %.1f for 9 in 10, %.1f longest (%d)" % (
        statistics.median(ordered) / 1000, ordered[(len(ordered) * 9 + 9) // 10 - 1] / 1000, ordered[-1] / 1000,
        len(ordered))


def _render_session(number, judgement, runs, malformed):
    out = ["## Session %d: %s" % (number, judgement.status), ""]
    out += ["- %s" % reason for reason in judgement.reasons]
    share = "-" if judgement.gaining is None else "%.1f%%" % (100 * judgement.gaining)
    out += ["- Queries that count: %d" % judgement.counted,
            "- Median change with OOB on: %s" % _percent(judgement.gain),
            "- Median size of the change between two runs with OOB off: %s"
            % ("-" if judgement.noise is None else "%.1f%%" % (100 * judgement.noise)),
            "- Queries that gain: %s" % share, "",
            "| Query | On | Off | Control | On / off | Control / off | Counts |", "|---|---|---|---|---|---|---|"]
    for query, on, off, control, gain, same, counts in judgement.rows:
        out.append("| %s | %d | %d | %d | %s | %s | %s |" % (
            _cell(query), on, off, control, _percent(gain), _percent(same), "yes" if counts else "no"))
    out += ["", "| All runs | On | Off | Control |", "|---|---|---|---|"]
    by_state = [[r for state, r in runs if state == s] for s in STATES]

    def row(label, value):
        out.append("| %s | %s |" % (label, " | ".join(str(value(rs)) for rs in by_state)))
    row("Runs that are not valid", lambda rs: sum(not r.valid for r in rs))
    row("Runs in which gtk-gnutella said that it is firewalled", lambda rs: sum(r.sender_firewalled for r in rs))
    row("Firewalled hosts with no hit through a connected ultrapeer (not counted)",
        lambda rs: sum(r.firewalled for r in rs))
    row("Other hosts over UDP without a claimed version 3 reply number (not counted)",
        lambda rs: sum(r.other for r in rs))
    row("Hosts whose reply number was not claimed", lambda rs: sum(r.unclaimed for r in rs))
    row("Hits after the window", lambda rs: sum(r.late for r in rs))
    for version in (1, 2, 3):
        row("Reply numbers, version %d" % version, lambda rs: sum(r.offers.get(version, 0) for r in rs))
    out += ["", "- Seconds from a claim to its first hit: %s" % _seconds([t for _, r in runs for t in r.first_ms]),
            "- Seconds between the hits of a claim: %s" % _seconds([t for _, r in runs for t in r.gaps_ms]),
            "- Messages that could not be read: %d" % malformed, ""]
    return out


def build_report(sessions):
    """`sessions` is [(trace, session file)]. Returns the Markdown text and the verdict."""
    out, statuses, met = [], [], []
    for number, (trace, data) in enumerate(sessions, 1):
        session = decode(trace.records)
        queries, runs = {}, []
        for slot in data["slots"]:
            run = measure_run(session, slot)
            queries.setdefault(slot["query"], {})[slot["state"]] = run
            runs.append((slot["state"], run))
        judgement = judge({q: r for q, r in queries.items() if len(r) == 3}, _problems(trace, session, data))
        statuses.append(judgement.status)
        met.append((data["slots"][0]["start_ms"],
                    {q[4] for slot in data["slots"] for q in _sends(session, slot)}))
        out += _render_session(number, judgement, runs, len(session.malformed))
    result = verdict(statuses)
    problem = dependence(met) if len(met) == 2 else None
    if problem:
        result = "inconclusive"
        out = ["- %s" % problem, ""] + out
    return "\n".join(["# OOB measurement: %s" % result, ""] + out), result


def pick(session, slots, count):
    """The first `count` queries of a pilot that found at least MIN_HOSTS hosts."""
    runs = [(slot["query"], measure_run(session, slot)) for slot in slots]
    return [query for query, run in runs if run.valid and run.hosts >= MIN_HOSTS][:count]


def _load(path):
    with open(path, encoding="utf-8") as f:
        return json.load(f)


def _write_new(path, text):
    with open(path, "x", encoding="utf-8") as f:
        f.write(text)


def _drive_command(args):
    queries = load_queries(args.queries)
    if not queries:
        raise ValueError("%s has no queries" % args.queries)
    steps = [(0, "off", q) for q in queries] if args.command == "pilot" else plan(queries)
    problem = None if args.command == "pilot" else plan_problem(len(queries), args.spacing)
    if problem:
        raise ValueError(problem)
    _prepare_out(args.out)
    session = {}
    try:
        drive(steps, args.spacing, lambda command: run_shell(args.gtkg, args.config_dir, command),
              lambda: int(time.time() * 1000), time.sleep, session)
    finally:
        if session.get("slots"):
            _write_new(args.out, json.dumps(session, indent=1))


def _pick_command(args):
    trace, slots = benchfmt.read_trace([args.capture]), _load(args.slots)["slots"]
    session = decode(trace.records)
    problem = capture_problem(trace, session, slots) or (session.guess and "gtk-gnutella sent GUESS queries")
    if problem:
        raise ValueError(problem)
    chosen = pick(session, slots, args.count)
    if len(chosen) < args.count:
        said = sum(measure_run(session, slot).sender_firewalled for slot in slots)
        raise ValueError("only %d queries found at least %d hosts%s" % (
            len(chosen), MIN_HOSTS,
            "; gtk-gnutella said in %d runs that it is firewalled" % said if said else ""))
    _write_new(args.out, "\n".join(chosen) + "\n")


def _report_command(args):
    text, _ = build_report([(benchfmt.read_trace([capture]), _load(slots)) for capture, slots in args.session])
    _write_new(args.out, text)


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    commands = p.add_subparsers(dest="command", required=True)
    for name, text in (("pilot", "run each query once with OOB off"), ("run", "run a session")):
        c = commands.add_parser(name, help=text)
        c.add_argument("--queries", required=True)
        c.add_argument("--spacing", type=int, default=75, metavar="SECONDS")
        c.add_argument("--gtkg", required=True, help="gtk-gnutella binary")
        c.add_argument("--config-dir", required=True, help="its configuration directory")
        c.add_argument("--out", required=True, help="session file to write")
        c.set_defaults(run=_drive_command)
    c = commands.add_parser("pick", help="write the queries of a pilot that found enough hosts")
    c.add_argument("--capture", required=True)
    c.add_argument("--slots", required=True, help="the pilot's session file")
    c.add_argument("--count", type=int, default=QUERIES)
    c.add_argument("--out", required=True, help="query list to write")
    c.set_defaults(run=_pick_command)
    c = commands.add_parser("report", help="judge the sessions")
    c.add_argument("--session", nargs=2, action="append", required=True, metavar=("CAPTURE", "SLOTS"))
    c.add_argument("--out", required=True, help="Markdown file to write")
    c.set_defaults(run=_report_command)
    args = p.parse_args(argv)
    signal.signal(signal.SIGTERM, _on_sigterm)
    try:
        args.run(args)
    except (ShellError, benchfmt.TraceFormatError, OSError, ValueError) as e:
        sys.stderr.write("oob.py: %s\n" % e)
        return 1
    except KeyboardInterrupt:
        sys.stderr.write("oob.py: interrupted\n")
        return 130
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
