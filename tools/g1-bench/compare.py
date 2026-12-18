"""Compares a baseline session with a candidate session, each run beside gtk-gnutella.

Reads two `report.py --json` files and writes Markdown: the queries matched by word set, each
client's counts, the Shareaza / gtk-gnutella ratios of distinct hosts and files in each session
and their change, and the verdict of the acceptance criteria (README, section 8).
"""

import argparse
import json
import statistics
import sys

import report

FORMAT = report.FORMAT
SH, GT = report.CLIENTS
MIN_PAIRED = 8          # queries with a hosts ratio in both sessions
TOLERANCE = 15          # hundredths: a median hosts change below -0.15 is a regression
SESSIONS = ("baseline", "candidate")


def _hundredths(a, b):
    """The ratio a / b in hundredths, rounded half up, or None when b is 0."""
    return None if b == 0 else (200 * a + b) // (2 * b)


def _ratio(slot, key):
    """A session's ratio for one query, in hundredths, or None when it has none."""
    if not (slot[SH]["sends"] and slot[GT]["sends"]):
        return None
    return _hundredths(slot[SH][key], slot[GT][key])


def _change(base, cand):
    return None if base is None or cand is None else cand - base


def _float(h):
    return None if h is None else h / 100


def _spacing(session):
    lengths = [s["end_ms"] - s["start_ms"] for s in session["slots"]]
    return round(statistics.median(lengths) / 1000) if lengths else None


def _settings(baseline, candidate):
    reasons = []
    a, b = _spacing(baseline), _spacing(candidate)
    if a != b:
        reasons.append("spacing differs: %s s against %s s" % (a, b))
    a, b = (sorted(s["settings"]) for s in (baseline, candidate))
    if a != b:
        reasons.append("settings differ: %s against %s" % ("; ".join(a) or "none",
                                                           "; ".join(b) or "none"))
    a, b = (", ".join(s["versions"].get(GT, [])) or "unknown" for s in (baseline, candidate))
    if a != b:
        reasons.append("gtk-gnutella version differs: %s against %s" % (a, b))
    for name, s in zip(SESSIONS, (baseline, candidate)):
        for c in report.CLIENTS:
            if not s["complete"].get(c, False):
                reasons.append("%s: the %s capture is incomplete" % (name, c))
        late = s["summary"][SH]["late_slots"]
        if late > report.PACING_MAX_LATE_SLOTS:
            reasons.append("%s: Shareaza fails the pacing check (%d late slots)" % (name, late))
    return reasons


def compare(baseline, candidate):
    """The comparison as a dict: verdict, its reasons, conditions, per-query rows and medians.
    Ratios and changes are in units, to two decimals."""
    conditions = []
    by_words = [{report.words(s["query"]): s for s in session["slots"]}
                for session in (baseline, candidate)]
    for name, mine, other in (("baseline", by_words[0], by_words[1]),
                              ("candidate", by_words[1], by_words[0])):
        for key, slot in mine.items():
            if key not in other:
                conditions.append("query only in the %s: %s" % (name, slot["query"]))
    for name, session in zip(SESSIONS, (baseline, candidate)):
        for slot in session["slots"]:
            for c in report.CLIENTS:
                if not slot[c]["sends"]:
                    conditions.append("%s: %s sent nothing for %s" % (name, c, slot["query"]))

    rows = []
    for slot in baseline["slots"]:
        cand = by_words[1].get(report.words(slot["query"]))
        if cand is None:
            continue
        r = {"query": slot["query"], "counts": {}}
        for key in ("hosts", "files"):
            pair = (_ratio(slot, key), _ratio(cand, key))
            r[key] = {"baseline": _float(pair[0]), "candidate": _float(pair[1])}
            r[key + "_change"] = _float(_change(*pair))
            r["_" + key] = _change(*pair)
            r["counts"][key] = tuple((s[SH][key], s[GT][key]) for s in (slot, cand))
        rows.append(r)

    hosts = [r.pop("_hosts") for r in rows]
    files = [r.pop("_files") for r in rows]
    hosts = [h for h in hosts if h is not None]
    files = [f for f in files if f is not None]
    median_hosts = statistics.median(hosts) if hosts else None
    reasons = _settings(baseline, candidate)
    if len(hosts) < MIN_PAIRED:
        reasons.append("%d queries with a hosts ratio in both sessions, %d needed"
                       % (len(hosts), MIN_PAIRED))
    if reasons:
        verdict = "inconclusive"
    else:
        verdict = "regression" if median_hosts < -TOLERANCE else "pass"
    return {"verdict": verdict, "reasons": reasons, "conditions": conditions, "queries": rows,
            "paired": len(hosts), "median_hosts_change": _float(median_hosts),
            "files_paired": len(files),
            "median_files_change": _float(statistics.median(files)) if files else None,
            "summary": {c: [s["summary"][c] for s in (baseline, candidate)]
                        for c in report.CLIENTS}}


def _num(value, sign=False):
    return "n/a" if value is None else ("%+.2f" if sign else "%.2f") % value


def _median(value):
    """A median change: two decimals, or three when it falls between two hundredths."""
    if value is None:
        return "n/a"
    return ("%+.3f" if round(value * 1000) % 10 else "%+.2f") % value


def render(result):
    out = ["# G1 paired comparison", "", "Verdict: **%s**" % result["verdict"], ""]
    out += ["- %s" % report._cell(r) for r in result["reasons"]]
    out += [""] if result["reasons"] else []
    out += report._table(("", "queries", "median change"), [
        ("hosts ratio (decides)", result["paired"], _median(result["median_hosts_change"])),
        ("files ratio (check)", result["files_paired"],
         _median(result["median_files_change"]))]) + [""]
    out += ["## Conditions", ""]
    out += ["- %s" % report._cell(c) for c in result["conditions"]] or ["none"]
    for key in ("hosts", "files"):
        out += ["", "## Distinct %s per query" % key, ""]
        rows = []
        for r in result["queries"]:
            counts = ["%d / %d" % c for c in r["counts"][key]]
            rows.append((r["query"], *counts, _num(r[key]["baseline"]),
                         _num(r[key]["candidate"]), _num(r[key + "_change"], True)))
        out += report._table(("query", "baseline (%s / %s)" % (SH, GT),
                              "candidate (%s / %s)" % (SH, GT), "ratio baseline",
                              "ratio candidate", "change"), rows)
    out += ["", "## Summary per client", ""]
    order = [(c, i) for c in report.CLIENTS for i in range(2)]
    out += report._table(("", *("%s %s" % (SESSIONS[i], c) for c, i in order)),
                         report.summary_rows([result["summary"][c][i] for c, i in order]))
    return "\n".join(out) + "\n"


def _load(path):
    try:
        with open(path, encoding="utf-8") as f:
            data = json.load(f)
    except ValueError as e:     # JSONDecodeError and UnicodeDecodeError are ValueErrors
        raise ValueError("%s: %s" % (path, e)) from e
    if not isinstance(data, dict) or data.get("format") != FORMAT:
        raise ValueError("%s: not a report.py --json file (expected format %s)" % (path, FORMAT))
    shape = {"settings": list, "versions": dict, "complete": dict, "slots": list, "summary": dict}
    for key, kind in shape.items():
        if not isinstance(data.get(key), kind):
            raise ValueError("%s: %r is missing or not a %s" % (path, key, kind.__name__))
    if not all(isinstance(t, str) for t in data["settings"]):
        raise ValueError("%s: a setting is not text" % path)
    for i, slot in enumerate(data["slots"]):
        if not (isinstance(slot, dict) and isinstance(slot.get("query"), str)
                and isinstance(slot.get("start_ms"), int) and isinstance(slot.get("end_ms"), int)
                and all(isinstance(slot.get(c), dict)
                        and all(isinstance(slot[c].get(k), int) for k in ("sends", "hosts", "files"))
                        for c in report.CLIENTS)):
            raise ValueError("%s: slot %d is malformed" % (path, i + 1))
    for c in report.CLIENTS:
        m = data["summary"].get(c)
        if not (isinstance(m, dict) and all(isinstance(m.get(k), int)
                                            for k in ("sent", "with_hit", "empty", "slots",
                                                      "late_slots"))
                and isinstance(m.get("first_hit_s"), (int, float, type(None)))):
            raise ValueError("%s: the summary of %s is malformed" % (path, c))
        if not (isinstance(data["versions"].get(c, []), list)
                and all(isinstance(v, str) for v in data["versions"].get(c, []))):
            raise ValueError("%s: the versions of %s are malformed" % (path, c))
    return data


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--baseline", required=True, metavar="FILE")
    p.add_argument("--candidate", required=True, metavar="FILE")
    p.add_argument("--out", required=True)
    args = p.parse_args(argv)
    try:
        text = render(compare(_load(args.baseline), _load(args.candidate)))
        with open(args.out, "w", encoding="utf-8") as f:
            f.write(text)
    except (OSError, ValueError) as e:
        sys.stderr.write("compare.py: %s\n" % e)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
