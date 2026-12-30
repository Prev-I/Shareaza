#!/usr/bin/env python3
"""Scenario: the client reads the text of an incoming Gnutella query as UTF-8 (#229, #233).

    query_scenario.py prepare DIR     write the shared file into DIR
    query_scenario.py check PORT      wait on this port for the client and ask it for the file

The file's name has an ASCII word and a word with other letters. The ASCII word is asked for first,
until the client answers: that shows it is running, connected and shares the file. A
query with the other word must then find the same file, and one with a third word, which is not in
the name, must find nothing.
"""

import base64
import hashlib
import os
import sys
import time

from peer import Peer, PeerError

CONTROL = "vetrolungo"
TEXT = "\u00fcbergr\u00f6\u00dfen"
OTHER = "qu\u00e4rcioli\u00df"
FILE_NAME = "%s %s.txt" % (CONTROL, TEXT)
CONTENT = b"A shared file of the client scenarios.\n"
SHA1 = base64.b32encode(hashlib.sha1(CONTENT).digest()).decode()

START_LIMIT = 180       # seconds for the client to start, connect and hash the file
# Seconds for the answer to one query. The client ignores a text it was asked less than 10 s before.
ANSWER_LIMIT = 20
QUIET_LIMIT = 3         # seconds without an answer to a query that must find nothing


def _finds(peer, text, deadline):
    """The file's name in the hit that a query with this text brings before the deadline, or None."""
    guid = peer.send_query(text)
    while True:
        hit = peer.next_hit(guid, deadline - time.monotonic())
        if hit is None:
            return None
        for result in hit.results:
            if result.sha1 == SHA1:
                return result.name


def check(peer, start_limit, answer_limit):
    """What went wrong, as a list of sentences; empty when the client read the text rightly."""
    deadline = time.monotonic() + start_limit
    try:
        peer.accept(start_limit)
    except PeerError as e:
        return ["no connection from the client within %g s: %s" % (start_limit, e)]
    try:
        while True:
            name = _finds(peer, CONTROL, min(deadline, time.monotonic() + answer_limit))
            if name is not None:
                break
            if time.monotonic() >= deadline:
                return ["the client did not answer a query for '%s' within %g s: it does not share the file, "
                        "or answers no query" % (CONTROL, start_limit)]
        if name == FILE_NAME:
            return ["the client sent the file's name in UTF-8: Gnutella1.QueryHitUTF8 is on, or the ANSI code "
                    "page is UTF-8, and then a client that reads the query wrongly would pass"]
        if peer.next_hit(peer.send_query(OTHER), min(answer_limit, QUIET_LIMIT)) is not None:
            return ["the client answered a query for '%s', which is not in the file's name" % OTHER]
        if _finds(peer, TEXT, time.monotonic() + answer_limit) is None:
            return ["the client answered a query for '%s' but not one for '%s' within %g s"
                    % (CONTROL, TEXT, answer_limit)]
    except PeerError as e:
        return ["the connection to the client was lost: %s" % e]
    return []


def main(argv):
    if len(argv) != 3 or argv[1] not in ("prepare", "check"):
        print(__doc__, file=sys.stderr)
        return 2
    if argv[1] == "prepare":
        with open(os.path.join(argv[2], FILE_NAME), "wb") as f:
            f.write(CONTENT)
        return 0
    # The console of a Windows runner may not have the letters of TEXT.
    sys.stdout.reconfigure(errors="backslashreplace")
    try:
        peer = Peer(int(argv[2]))
    except PeerError as e:
        problems = [str(e)]
    else:
        try:
            problems = check(peer, START_LIMIT, ANSWER_LIMIT)
        finally:
            peer.close()
    for p in problems:
        print("query text: " + p)
    if not problems:
        print("query text: a query in UTF-8 finds the file")
    return 1 if problems else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
