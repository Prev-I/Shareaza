"""Report how much translation work remains in each Languages/default-*.po.

Per catalogue, over the msgids of the current default-en.pot (manifest-* entries
included): translated, fuzzy and untranslated entries and the coverage
(translated / all, truncated to one decimal, so 99.96% shows as 99.9%). A msgid
of the .pot that the .po lacks is untranslated. A fuzzy entry is one flagged
`fuzzy` with a non-empty msgstr, as msgfmt counts it; an entry with an empty
msgstr is untranslated, flagged or not. The header and obsolete `#~` entries do
not count. A .po msgid that is not in the .pot is "stale" and reported apart.

With --base REV the catalogues and default-en.pot of that git revision are read
too, and each language also reports:
- regressions: msgids translated at REV whose msgid is still in the current
  default-en.pot but are now fuzzy, untranslated or gone from the .po;
- new source strings: msgids in the current .pot and not in the .pot at REV,
  counted apart from older untranslated strings;
- removed source strings: msgids in the .pot at REV and not in the current one.
A catalogue that did not exist at REV is a "new catalogue" row; a default-*.po
that existed at REV and is gone is a "removed catalogue" row and counts as a
regression.

Usage: python3 -I tests/lang-po/po_coverage.py [--base REV] [--json]
           [--fail-on-regression] [Languages/default-xx.po ...]
The default output is a Markdown table under "## Translation coverage".
Exit codes: 0 success; 2 any error (unreadable base, git failure, crash, bad
usage); 3 a regression was found and --fail-on-regression is given.
"""
import argparse
import glob
import json
import os
import re
import subprocess
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import check_po  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
LANGUAGES = "Languages"
POT = f"{LANGUAGES}/default-en.pot"
LIST_LIMIT = 10
TRANSLATED, FUZZY, UNTRANSLATED = "translated", "fuzzy", "untranslated"
EXIT_ERROR, EXIT_REGRESSION = 2, 3


class CoverageError(Exception):
    pass


def parse_po(text):
    """Return {msgid: status} for the live entries of a .po or .pot text."""
    result = {}
    for e in check_po.parse_entries(text.split("\n"), "<catalogue>"):
        if e["msgid"] and e["msgstr"] is not None:
            result[e["msgid"]] = (
                UNTRANSLATED if not e["msgstr"]
                else FUZZY if "fuzzy" in e["flags"] else TRANSLATED)
    return result


def counts(pot, po):
    """Counts over the msgids of pot; msgids only in po are stale."""
    n = {TRANSLATED: 0, FUZZY: 0, UNTRANSLATED: 0}
    for m in pot:
        n[po.get(m, UNTRANSLATED)] += 1
    total = len(pot)
    n["total"] = total
    n["stale"] = sum(1 for m in po if m not in pot)
    n["coverage"] = (1000 * n[TRANSLATED] // total) / 10 if total else 0.0
    return n


def compare(base_pot, base_po, pot, po):
    """Compare one catalogue with its base. All four map msgid to status."""
    regressions = sorted(
        m for m, s in base_po.items()
        if s == TRANSLATED and m in pot and po.get(m, UNTRANSLATED) != TRANSLATED)
    new = [m for m in pot if m not in base_pot]
    new_translated = sum(1 for m in new if po.get(m) == TRANSLATED)
    return {
        "regressions": regressions,
        "new_source": len(new),
        "new_source_translated": new_translated,
        "new_source_remaining": len(new) - new_translated,
        "removed_source": sum(1 for m in base_pot if m not in pot),
    }


def git_env():
    """The environment for git: no GIT_* variables, so a hook's GIT_DIR or GIT_INDEX_FILE
    cannot point it at another repository. The user's config stays, for safe.directory."""
    return {k: v for k, v in os.environ.items() if not k.startswith("GIT_")}


def git(*args):
    return subprocess.run(["git", *args], cwd=ROOT, env=git_env(),
                          capture_output=True, check=False)


def resolve_commit(rev):
    if rev.startswith("-"):
        raise CoverageError(f"--base must not start with '-': {rev}")
    done = git("rev-parse", "--verify", "--end-of-options", f"{rev}^{{commit}}")
    if done.returncode != 0:
        raise CoverageError(f"{rev} is not a commit: {done.stderr.decode().strip()}")
    return done.stdout.decode().strip()


def git_show(commit, path):
    """The text of path at commit, or None when the path is missing there."""
    if git("cat-file", "-e", f"{commit}:{path}").returncode != 0:
        return None
    done = git("show", f"{commit}:{path}")
    if done.returncode != 0:
        raise CoverageError(f"git show {commit}:{path} failed: {done.stderr.decode().strip()}")
    return done.stdout.decode("utf-8")


def base_catalogues(commit):
    done = git("ls-tree", "--name-only", commit, f"{LANGUAGES}/")
    if done.returncode != 0:
        raise CoverageError(f"git ls-tree failed: {done.stderr.decode().strip()}")
    return sorted(p for p in done.stdout.decode().split("\n")
                  if re.fullmatch(rf"{LANGUAGES}/default-.+\.po", p))


def read_text(path):
    with open(os.path.join(ROOT, path), encoding="utf-8") as f:
        return f.read()


def repo_path(path):
    rel = os.path.relpath(os.path.abspath(path), ROOT).replace(os.sep, "/")
    if rel == ".." or rel.startswith("../"):
        raise ValueError(f"{path} is outside the repository")
    return rel


def report(paths, base):
    pot = parse_po(read_text(POT))
    commit = base_pot = None
    if base:
        commit = resolve_commit(base)
        text = git_show(commit, POT)
        if text is None:
            raise CoverageError(f"{POT} does not exist at {base}")
        base_pot = parse_po(text)
    rows = []
    for path in paths:
        po = parse_po(read_text(path))
        row = {"catalogue": os.path.basename(path), **counts(pot, po)}
        if base:
            text = git_show(commit, path)
            if text is None:
                row["new_catalogue"] = True
            else:
                row.update(compare(base_pot, parse_po(text), pot, po))
        rows.append(row)
    if base:
        for path in base_catalogues(commit):
            if path not in paths and not os.path.exists(os.path.join(ROOT, path)):
                rows.append({"catalogue": os.path.basename(path), "removed_catalogue": True})
    return rows


def code_span(text):
    """A msgid as a one-line Markdown code span, cut to 80 characters."""
    text = text[:80]
    for raw, shown in (("\\", "\\\\"), ("\n", "\\n"), ("\r", "\\r"), ("\t", "\\t")):
        text = text.replace(raw, shown)
    fence = "`" * (max((len(r) for r in re.findall(r"`+", text)), default=0) + 1)
    pad = " " if text.startswith("`") or text.endswith("`") else ""
    return f"{fence}{pad}{text}{pad}{fence}"


def markdown(rows, base):
    out = ["## Translation coverage", ""]
    head = ["Catalogue", "Translated", "Fuzzy", "Untranslated", "Coverage", "Stale"]
    if base:
        out += [f"Compared with `{base}`.", ""]
        head += ["Regressions", "New source (done/left)", "Removed source"]
    out += ["| " + " | ".join(head) + " |", "|---|" + "---:|" * (len(head) - 1)]
    for r in rows:
        if r.get("removed_catalogue"):
            cells = [r["catalogue"], "-", "-", "-", "-", "-", "removed catalogue", "-", "-"]
        else:
            cells = [r["catalogue"], r[TRANSLATED], r[FUZZY], r[UNTRANSLATED],
                     f"{r['coverage']:.1f}%", r["stale"]]
            if base and r.get("new_catalogue"):
                cells += ["new catalogue", "-", "-"]
            elif base:
                cells += [len(r["regressions"]),
                          f"{r['new_source_translated']}/{r['new_source_remaining']}",
                          r["removed_source"]]
        out.append("| " + " | ".join(str(c) for c in cells) + " |")
    for r in rows:
        if r.get("regressions"):
            out += ["", f"Regressions in {r['catalogue']}:"]
            out += [f"- {code_span(m)}" for m in r["regressions"][:LIST_LIMIT]]
            if len(r["regressions"]) > LIST_LIMIT:
                out.append(f"- and {len(r['regressions']) - LIST_LIMIT} more (see --json)")
    return "\n".join(out)


def is_regression(row):
    return bool(row.get("regressions") or row.get("removed_catalogue"))


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--base", metavar="REV", help="git revision to compare with")
    ap.add_argument("--json", action="store_true", help="print JSON instead of Markdown")
    ap.add_argument("--fail-on-regression", action="store_true",
                    help=f"exit {EXIT_REGRESSION} when an entry translated at the base is "
                         "no longer, or a catalogue was removed")
    ap.add_argument("paths", nargs="*", help="catalogues; default: every Languages/default-*.po")
    args = ap.parse_args(argv)
    if args.fail_on_regression and not args.base:
        ap.error("--fail-on-regression needs --base")
    paths = [repo_path(p) for p in args.paths] or sorted(
        repo_path(p) for p in glob.glob(os.path.join(ROOT, LANGUAGES, "default-*.po")))
    rows = report(paths, args.base)
    print(json.dumps(rows, indent=2, ensure_ascii=False) if args.json
          else markdown(rows, args.base))
    return EXIT_REGRESSION if args.fail_on_regression and any(map(is_regression, rows)) else 0


def run(argv):
    """main, with every failure turned into exit code 2 and a message on stderr."""
    try:
        return main(argv)
    except Exception as e:  # noqa: BLE001 - a crash must not look like a regression
        print(f"po_coverage.py: {type(e).__name__}: {e}", file=sys.stderr)
        return EXIT_ERROR


if __name__ == "__main__":
    sys.exit(run(sys.argv[1:]))
