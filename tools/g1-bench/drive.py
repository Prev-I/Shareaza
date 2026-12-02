"""Starts each query of a list in gtk-gnutella and Shareaza and writes the time slots."""

import argparse
import json
import subprocess
import sys
import time
import urllib.parse

from gtk_capture import ShellError, run_shell


def load_queries(path):
    """One query per line; blank lines and lines starting with # are skipped."""
    queries = []
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith("#"):
                queries.append(line)
    return queries


def shareaza_magnet(query):
    return "magnet:?kt=" + urllib.parse.quote(query, safe="")


def run_slots(queries, spacing, start_gtkg, start_shareaza, now_ms, sleep):
    """Runs the queries in order and returns the slots.

    Each query is started in both clients, then the slot lasts `spacing`
    seconds. All collaborators are passed in, so tests need no clock or process.
    """
    slots = []
    for query in queries:
        start = now_ms()
        start_gtkg(query)
        start_shareaza(query)
        sleep(spacing)
        slots.append({"query": query, "start_ms": start, "end_ms": now_ms()})
    return slots


def _gtkg_starter(gtkg, config_dir):
    def start(query):
        run_shell(gtkg, config_dir, "search add " + query)
    return start


def _exe_starter(exe):
    def start(query):
        subprocess.run([exe, shareaza_magnet(query)], check=True, timeout=30)
    return start


def _manual_starter(query):
    input("TYPE NOW: %s  (press Enter once typed) " % query)


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--queries", required=True)
    p.add_argument("--spacing", type=int, required=True, metavar="SECONDS")
    p.add_argument("--gtkg", required=True, help="gtk-gnutella binary")
    p.add_argument("--config-dir", required=True, help="its configuration directory")
    how = p.add_mutually_exclusive_group(required=True)
    how.add_argument("--shareaza-exe", metavar="PATH")
    how.add_argument("--manual", action="store_true")
    p.add_argument("--out", required=True, help="slots file to write")
    args = p.parse_args(argv)
    if args.spacing < 60:
        sys.stderr.write("drive.py: --spacing must be at least 60 seconds\n")
        return 2
    try:
        queries = load_queries(args.queries)
        start_shareaza = _manual_starter if args.manual else _exe_starter(args.shareaza_exe)
        slots = run_slots(queries, args.spacing,
                          _gtkg_starter(args.gtkg, args.config_dir), start_shareaza,
                          lambda: int(time.time() * 1000), time.sleep)
    except (ShellError, OSError, subprocess.SubprocessError) as e:
        sys.stderr.write("drive.py: %s\n" % e)
        return 1
    with open(args.out, "w", encoding="utf-8") as f:
        json.dump(slots, f, indent=1)
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
