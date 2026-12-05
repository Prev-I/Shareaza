"""Starts each query of a list in gtk-gnutella and Shareaza and writes the time slots."""

import argparse
import json
import os
import subprocess
import sys
import time
import urllib.parse

from gtk_capture import ShellError, run_shell
from report import words


def load_queries(path):
    """One query per line; blank lines and lines starting with # are skipped.
    Two queries with the same word set are an error: the report could not tell
    their sends apart."""
    queries = []
    seen = {}
    with open(path, encoding="utf-8") as f:
        for line in f:
            line = line.strip()
            if line and not line.startswith("#"):
                key = words(line)
                if key in seen:
                    raise ValueError("%s: %r and %r have the same words; a send could not "
                                     "be told apart" % (path, seen[key], line))
                seen[key] = line
                queries.append(line)
    return queries


def shareaza_magnet(query):
    return "magnet:?kt=" + urllib.parse.quote(query, safe="")


def shell_quote(text):
    """Quotes text as one gtk-gnutella shell token (double quotes; \\ and " escaped)."""
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


# Longest single sleep, in seconds; the wall clock is re-read after each one.
STEP = 5


def _wait_until(deadline_ms, now_ms, sleep):
    """Sleeps in steps of at most STEP seconds until `now_ms` reaches the deadline."""
    while True:
        remaining = (deadline_ms - now_ms()) / 1000
        if remaining <= 0:
            return
        sleep(min(remaining, STEP))


def run_slots(queries, spacing, start_gtkg, start_shareaza, now_ms, sleep, slots=None,
              cue=None, cue_at=None):
    """Runs the queries in order and returns the slots.

    Each query is started in both clients, then the slot lasts until `spacing`
    seconds after its start on the clock `now_ms` reads. The wait is paced on
    that clock in steps of at most STEP seconds, not on a chain of sleeps: a
    sleep timer can run fast or slow against the wall clock, and the clients
    are throttled in wall-clock time. All collaborators are passed in, so
    tests need no clock or process. Completed slots are appended to `slots`
    (when given) as they finish, so the caller keeps them if a later query
    fails or the run is interrupted. When `cue` is given, `cue(query)` is
    called once per slot, `cue_at` seconds after its start (at once if the
    starters ran past that), to tell the operator to close the slot's search.
    """
    slots = [] if slots is None else slots
    for query in queries:
        start = now_ms()
        start_gtkg(query)
        start_shareaza(query)
        if cue is not None:
            _wait_until(start + cue_at * 1000, now_ms, sleep)
            cue(query)
        _wait_until(start + spacing * 1000, now_ms, sleep)
        slots.append({"query": query, "start_ms": start, "end_ms": now_ms()})
    return slots


def windows_cue(launch=subprocess.Popen):
    """A cue that prints `CLOSE NOW: <query>` and plays a sound through
    powershell.exe without waiting for it; a failed launch only warns."""
    command = ("[console]::beep(880,200); [console]::beep(1320,300); "
               "[System.Media.SystemSounds]::Exclamation.Play(); "
               "Start-Sleep -Milliseconds 800")

    def cue(query):
        print("CLOSE NOW: %s" % query, flush=True)
        try:
            launch(["powershell.exe", "-NoProfile", "-Command", command],
                   stdin=subprocess.DEVNULL, stdout=subprocess.DEVNULL,
                   stderr=subprocess.DEVNULL)
        except OSError as e:
            sys.stderr.write("drive.py: cannot play the close cue sound: %s\n" % e)
    return cue


def _gtkg_starter(gtkg, config_dir):
    def start(query):
        run_shell(gtkg, config_dir, "search add " + shell_quote(query))
    return start


def _exe_starter(exe, run=subprocess.run):
    def start(query):
        run([exe, shareaza_magnet(query)], check=True, timeout=30)
    return start


def _manual_starter(query):
    input("TYPE NOW: %s  (press Enter once typed) " % query)


def _prepare_out(path):
    """Checks the slots file before the first query: creates its parent
    directory and refuses to overwrite an existing file."""
    if os.path.lexists(path):
        raise FileExistsError("%s already exists; refusing to overwrite it" % path)
    parent = os.path.dirname(os.path.abspath(path))
    os.makedirs(parent, exist_ok=True)


def main(argv):
    p = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    p.add_argument("--queries", required=True)
    p.add_argument("--spacing", type=int, required=True, metavar="SECONDS")
    p.add_argument("--gtkg", required=True, help="gtk-gnutella binary")
    p.add_argument("--config-dir", required=True, help="its configuration directory")
    how = p.add_mutually_exclusive_group(required=True)
    how.add_argument("--shareaza-exe", metavar="PATH")
    how.add_argument("--manual", action="store_true")
    p.add_argument("--close-cue", type=int, metavar="SECONDS",
                   help="this many seconds into each slot, print CLOSE NOW and sound a cue")
    p.add_argument("--out", required=True, help="slots file to write")
    args = p.parse_args(argv)
    if args.spacing < 60:
        sys.stderr.write("drive.py: --spacing must be at least 60 seconds\n")
        return 2
    if args.close_cue is not None and not 0 < args.close_cue < args.spacing:
        sys.stderr.write("drive.py: --close-cue must be above 0 and below --spacing\n")
        return 2
    try:
        _prepare_out(args.out)
    except OSError as e:
        sys.stderr.write("drive.py: %s\n" % e)
        return 2
    slots = []
    status = 0
    try:
        queries = load_queries(args.queries)
        start_shareaza = _manual_starter if args.manual else _exe_starter(args.shareaza_exe)
        run_slots(queries, args.spacing,
                  _gtkg_starter(args.gtkg, args.config_dir), start_shareaza,
                  lambda: int(time.time() * 1000), time.sleep, slots,
                  windows_cue() if args.close_cue is not None else None, args.close_cue)
    except (ShellError, OSError, ValueError, subprocess.SubprocessError) as e:
        sys.stderr.write("drive.py: %s\n" % e)
        status = 1
    except KeyboardInterrupt:
        sys.stderr.write("drive.py: interrupted\n")
        status = 130
    except EOFError:
        sys.stderr.write("drive.py: end of input, stopping\n")
        status = 130
    finally:
        # Keep the completed slots whatever happened; no slot, no file.
        if slots:
            try:
                with open(args.out, "x", encoding="utf-8") as f:
                    json.dump(slots, f, indent=1)
            except OSError as e:
                sys.stderr.write("drive.py: cannot write the slots file: %s\n" % e)
                status = status or 1
    return status


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
