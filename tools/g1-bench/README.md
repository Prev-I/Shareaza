# G1 bench

Measures how many files and distinct hosts Shareaza finds on Gnutella (G1) compared with
gtk-gnutella, running the same queries at the same time from the same host. Python 3.10+,
standard library only. Run the tests from `tools/g1-bench`:
`python3 -m unittest discover -s tests -t .`.

| Tool | Purpose |
|---|---|
| `gtk_capture.py` | captures gtk-gnutella's traffic into a bench file |
| `drive.py` | runs the query list in both clients and writes the time slots |
| `report.py` | compares a Shareaza trace with a capture and writes a Markdown report |
| `compare.py` | compares a baseline session with a candidate session and gives the verdict |
| `dump.py` | prints a trace, one line per record |
| `oob.py` | measures with gtk-gnutella what asking for out-of-band hits brings (section 10) |

Shareaza writes its own trace (`Data\G1Trace.bin` in its user profile, rotated to
`G1Trace.old.bin`) when it is built with `/p:G1Trace=true` and `Gnutella1.Trace` is on.
`Gnutella1.TraceMaxSize` (MB) sets the rotation size.

Raw traces and captures are never committed (`*.g1b`, `G1Trace*.bin` and `runs/` are ignored).
Reports contain no addresses and may be committed.

## 1. Host check

- Two forwarded ports, TCP and UDP, one pair per client, and WSL mirrored networking or an
  equivalent forward if a client runs under WSL.
- Shareaza: *Help -> Connection test*. gtk-gnutella: its firewall status. Both must say not
  firewalled for TCP and UDP. If either is firewalled, say so with `--setting` in the report.
- When both cannot be made reachable: `wslinfo --networking-mode` tells which mode WSL is in.
  Under WSL2's default `nat` mode gtk-gnutella cannot map a port by itself: its UPnP and NAT-PMP
  cannot reach the router (`print upnp_possible` and `print natpmp_possible` are FALSE) and would
  map WSL's internal address anyway, so it is firewalled. Shareaza has UPnP on by default
  (`Connection.EnableUPnP`) and runs on Windows, so it may make itself reachable, and the
  comparison becomes unequal: firewalled responders do not answer a firewalled query. Then make
  both firewalled the same way: set `HKCU\Software\Shareaza\Shareaza\Connection\EnableUPnP`
  (REG_DWORD) to 0 while Shareaza is closed, forward no port to either client, and say "both
  firewalled" with `--setting`. Take the registry backup of section 2 before this change. Check
  that gtk-gnutella's `is_firewalled` and `is_udp_firewalled` are TRUE and that Shareaza's
  connection test says firewalled.
- Clock check: the driver's clock (WSL) defines the slots and Shareaza stamps with the Windows
  clock, so they must agree within 1 s. `powershell.exe` takes a while to start, so one
  comparison fails falsely: bracket the Windows reading with two WSL readings, a then w then b:
  `a=$(date +%s%3N); w=$(powershell.exe -NoProfile -Command "[DateTimeOffset]::UtcNow.ToUnixTimeMilliseconds()" | tr -d '\r'); b=$(date +%s%3N); [ $((a-1000)) -le "$w" ] && [ "$w" -le $((b+1000)) ] && echo agree || echo "differ: $a $w $b"`.
  The clocks agree when `a - 1000 <= w <= b + 1000` (the snippet prints `agree` or `differ`);
  if not, fix the clock (for example `wsl --shutdown`, or a time sync) before the session.

## 2. Setup

- Shareaza: G1 only (G2, eD2k, BitTorrent and DC++ off), leaf, `Gnutella1.Trace` on.
  `General.DebugLog` may be on, the report does not read it. The hit annotations need a build
  that includes them: `main` from merge 75e6c6eb8 on, built with `G1Trace=true`.
  - Back up Shareaza's registry key before the first registry change of the session, with
    Shareaza closed, from `tools/g1-bench` (`runs/` is git-ignored; the dump holds Shareaza's
    private settings). Skip this if the backup was already taken in section 1, before the
    `EnableUPnP` change. `reg.exe` asks before it overwrites an earlier backup:
    ```bash
    mkdir -p runs
    reg.exe export "HKCU\Software\Shareaza\Shareaza" "$(wslpath -w runs)\\shareaza-before.reg"
    ```
  - For `drive.py --shareaza-exe` (section 5) set `General.AlwaysOpenURLs` to 1, with Shareaza
    closed, because it reads its settings at start and writes them all back at exit, so a value
    set while it runs is lost:
    `reg.exe add "HKCU\Software\Shareaza\Shareaza\Settings" /v AlwaysOpenURLs /t REG_DWORD /d 1 /f`.
    It applies to every link Shareaza opens, downloads included.
  - To keep Shareaza from checking for new versions or asking about it (2.8.1 and later), set
    `UpdateCheck` to 0 and `UpdateCheckAnswered` to 1 under `VersionCheck`, in the same way.
  - After the session, with Shareaza closed again (it writes all its settings back at exit),
    put the old values back; this one backup also restores section 1's `EnableUPnP`:
    ```bash
    reg.exe import "$(wslpath -w runs)\\shareaza-before.reg"
    ```
- gtk-gnutella: leaf, sharing nothing.
  - Build it from its checkout with `./build.sh` (the GTK2 interface). Prerequisites: the GTK2,
    GLib and GnuTLS development packages, and bison. `./build.sh --unofficial` lets it run from
    the checkout without installing. A topless build does not work: it cannot start searches.
  - Run it under WSLg (its window shows on Windows) with `GTK_GNUTELLA_DIR=<config-dir>`
    exported, so the tool's `--shell` calls reach the same instance and configuration, and with
    `LANGUAGE=C LC_MESSAGES=C` (or `LC_ALL=C`): the running instance translates the shell's
    `Value: ` prefix (Italian: `Valore: `), and the tools read that prefix. Setting the
    variables for the tools does not help, the instance's environment is what counts.
  - Leaf mode: `GTK_GNUTELLA_DIR=<config-dir> <gtkg> --shell`, then `set configured_peermode 0`
    (0 is leaf); `print current_peermode` shows what it is running as.
  - Shares nothing: `print shared_dirs` must be empty.
  - G1 only, as Shareaza: `set enable_g2 FALSE` (default TRUE). With G2 on it would also
    search G2, and its G2 packets in the dump would break the capture, so `gtk_capture.py`
    refuses to start unless `print enable_g2` says FALSE. `enable_dht` and GUESS stay on: they
    are part of gtk-gnutella's G1 behaviour (the DHT is not used for search, and its messages
    are not dumped).
  - Firewall status for the host check: `print is_firewalled` (TCP) and
    `print is_udp_firewalled` (UDP) must both be FALSE.
- Same number of ultrapeers in both:
  - Shareaza `Gnutella1.NumHubs`: default 3, range 1 to 5.
  - gtk-gnutella `max_ultrapeers` ("Maximum amount of Ultrapeers we should connect to as a
    leaf"): default 4, range 0 to 5.
  - Set both to the same value, for example 3. (gtk-gnutella's `up_connections`, default 42,
    is for peer connections of ultrapeers and does not apply to a leaf.)
- Start each session with no `G1Trace.bin` or `G1Trace.old.bin` in Shareaza's Data folder and
  no existing capture file (`gtk_capture.py` refuses to start when `--out` exists, so a rerun
  cannot truncate an earlier capture). The reader can lose a session that was appended after a
  torn record.

## 3. Warm-up

Start `gtk_capture.py` (section 6) before the warm-up, so the per-minute table's minute 0 holds
warm-up traffic for both clients.

Wait until both clients hold their full number of ultrapeer connections, or a fixed time limit
is reached, and record the limit. If the counts cannot be matched, or the warm-up ends at the
limit, go on and say so with `--note` (the configured number of ultrapeers is a `--setting`; a
count that could not be matched is an incident). The report's per-minute table counts everything before
the first query in minute 0 (warm-up traffic included).

## 4. Queries and spacing

`queries.txt` holds about 20 queries (common media keywords, Linux distributions and freely
licensed files, a few rare terms), one per line, `#` for comments. The owner may change it.

Query texts must be plain ASCII words, with no all-digit word of 3 digits or fewer:
gtk-gnutella canonizes and compacts the text before sending (`search.c`), and Shareaza drops
short numeric words (`Strings.cpp`), so the two clients would send different words and the
report could not match the sends.

Limits found in the sources:

- gtk-gnutella `search_queue_spacing`: minimum seconds between two locally generated queries
  to one connection; default 10, range 10 to 60. `search_reissue_timeout` (default 3600 s,
  internal minimum 1800 s) only re-issues the same search, which does not happen within a slot.
- Shareaza `Gnutella1.QueryThrottle`: seconds before the same neighbour is queried again;
  default 120, range 30 to 3600. It is per neighbour and across searches, so a query started
  sooner than this after the previous one may not be sent to that neighbour.

Chosen spacing: **125 s**, above the larger of the two defaults (Shareaza's 120 s) and the
60 s floor. Lowering `Gnutella1.QueryThrottle` would allow less, but keep the default so the
measurement does not change Shareaza's behaviour. `--spacing` is required (no hidden default)
and `drive.py` refuses less than 60. The README commands use 125.

The 5 s margin matters. A slot shorter than the throttle, in the time Shareaza runs on, makes
each slot's TCP query wait for the previous slot's throttle to expire, and the wait grows by
the shortfall at every slot. `drive.py` therefore paces slot starts on the wall clock, not on a
sleep timer: under WSL2 a sleep timer ran 3 to 6 % fast against Windows, so 120 s sleeps gave
slots of 113 to 116 s. The wall clock is kept in step with Windows, but corrections can move it
by a second or two, which the margin absorbs.

An open Shareaza search repeats its TCP query every 120 s. With slots 125 s apart, the
previous slot's search repeats its query just before the next slot starts, and the new
search's query then waits for the next round. Closing the slot's search at about 110 s keeps
the ultrapeers free for the next slot's query. `--close-cue 110` prints `CLOSE NOW: <query>`
and plays a sound on Windows (through `powershell.exe`; without it, only the line appears).

## 5. Driving Shareaza

The method is the magnet invocation: `drive.py --shareaza-exe <Shareaza.exe>` runs
`<Shareaza.exe> "magnet:?kt=<url-encoded query>"` against the running client (Shareaza must
already be running: a first instance started by `drive.py` would block until the timeout). It
hands the link to that instance and exits 0 at once. Shareaza then shows a confirmation dialog
for each link, unless `General.AlwaysOpenURLs` is on (section 2): then the dialog presses Search
by itself and the search opens with no click. From 2.7.11.8 on, ticking the dialog's own
"Remember my selection next time" box and pressing Search does the same; older builds do not
save the box when Search is pressed.

Shareaza may reorder the words of a query (`linux iso` went out as `iso linux`); the report
matches sends by word set, so this is expected.

Fallbacks, in order:

1. `/remote/search` through the remote interface, with `Remote.Enable` on only for the test, a
   long random password, and off again afterwards. (Not implemented in `drive.py`.)
2. `--manual`: `drive.py` prints `TYPE NOW: <query>` and waits for Enter. Type the query into a
   new search in Shareaza, then press Enter. gtk-gnutella is still driven automatically.

With `--manual`, `start_ms` is taken before the prompt, so Shareaza starts later by the time you
take to type: press Enter promptly. The typing time also counts against the 10 s of the pacing
check (section 6).

Each slot is a fresh search: never reuse a search window across slots. Run one search at a
time: close each search's window at the `--close-cue` cue, before the next slot opens (closing
it stops that search; section 6), the last one included. Shareaza keeps re-sending every
open search (TCP about every 2 minutes, UDP about every minute) and its per-neighbour
`Gnutella1.QueryThrottle` (120 s) is shared across searches, so an older open search would
take the turn of the new query. gtk-gnutella's old searches need no action: it does not
re-send a search within its re-issue timeout.

## 6. The run

Placeholders: `<gtkg>` is the gtk-gnutella binary, `<config-dir>` its configuration
directory, `<runs>` a directory under `tools/g1-bench/runs/`, `<Shareaza Data>` Shareaza's
Data folder. Start gtk-gnutella (leaf, sharing nothing) and Shareaza, then start the capture, then do the
warm-up, then drive. The commands assume the current directory is `tools/g1-bench`:

```bash
# 1. In its own terminal, with gtk-gnutella already up, before the warm-up; leave it running:
mkdir -p <runs>
python3 gtk_capture.py --gtkg <gtkg> --config-dir <config-dir> --out <runs>/gtkg.g1b

# 2. In another terminal, after the warm-up (--out must not exist yet; drive.py creates
#    its parent directory):
python3 drive.py --queries queries.txt --spacing 125 --close-cue 110 --gtkg <gtkg> \
    --config-dir <config-dir> --shareaza-exe <Shareaza.exe> --out <runs>/slots.json
#   or, with --manual in place of --shareaza-exe <Shareaza.exe>

# Stop the capture with Ctrl-C in its terminal (SIGTERM does the same) while gtk-gnutella is
# still running, then stop both clients (see the session rules).
python3 report.py --shareaza <Shareaza Data>/G1Trace.old.bin <Shareaza Data>/G1Trace.bin \
    --gtkg <runs>/gtkg.g1b --slots <runs>/slots.json --out <runs>/report.md \
    --setting "both firewalled" --note "warm-up ended at the time limit"
python3 dump.py <runs>/gtkg.g1b     # any trace, for inspection
```

Check the pacing after the run. `report.py` does it: each query's table has a row "TCP query
delay per ultrapeer (s)", the summary counts the late slots, and Conditions says when Shareaza
fails the check. It times from the slot's `start_ms`, which `drive.py` records when it starts
the slot. In `dump.py` output for the Shareaza trace, each slot's outgoing `QUERY` over `tcp`
should leave within a few seconds of the slot's start. A delay that grows from slot to slot means
the slots were shorter than `Gnutella1.QueryThrottle`. A delay of about two minutes that
shrinks by 5 s per slot means a search was left open past the cue: the delay lasts for the rest
of the run. Report the slots a delay affects with `--note`. A session **fails the pacing
check** when, in more than 2 slots, one of Shareaza's ultrapeers gets the slot's TCP query more
than 10 s after the slot's start, or not at all; it does not count. Time each ultrapeer's first
TCP query of the slot, so a slot is on time only when every ultrapeer got the query within
10 s. A slot runs from its start to the next slot's start, and the last one to its end. Its
ultrapeers are the peers with TCP traffic both in the 60 s before the deadline (the start plus
10 s) and during the slot: a neighbour that connects after the deadline, or was gone before the
slot, does not count, and its late query does not make the slot late. A slot with no TCP query,
or with no ultrapeer at its deadline, is late. When a slot is late, the "Ultrapeers with traffic, per minute" table shows whether
the neighbours changed.

Shareaza: close the slot's search window at the cue (the sound and the `CLOSE NOW` line),
before the next slot opens, and the last one too (section 4: the throttle counts from the last
query sent to an ultrapeer by any search, open or closed, and an open search repeats its query
every 120 s). Hits that arrive after the window is closed still reach the trace, so the
report's "hits after the slot" row for Shareaza is about hits past the slot's length, not
about the window.

The report attributes a client's query to a slot by its words when it was sent from 10 s
before the slot starts until the next slot starts, counts hits only within the slot's length
after that client's first send (later ones are listed as "hits after the slot"), and lists
under Conditions a slot where a client sent nothing, a capture that has no `stop` or ends
before the last slot, and a capture marked invalid. A query's words come from its GGEP "XQ"
item when it has one, because Shareaza cuts the plain text field to 30 characters.

The report's "Summary per client" table counts, for each client, the searches it sent (a slot
where it sent nothing is left out), the median time to first hit over the searches that had a
hit inside their slot, with that number of searches as `n`, and how many of the searches sent
brought no result inside their slot. A search with no hit never counts as zero seconds. Its
last row counts the late slots of the pacing check (section 6); for gtk-gnutella the row is
measured the same way and shown for reference only.

(Pass only the Shareaza files that exist; `G1Trace.old.bin` exists only after a rotation.)

`drive.py` writes the slots it completed even if it fails or is interrupted with Ctrl-C (it
then exits non-zero); the unfinished query has no slot.

Session rules:

- Neither client is ever left running on the network unattended. Shut gtk-gnutella down with
  its shell's `shutdown` (`GTK_GNUTELLA_DIR=<config-dir> <gtkg> --shell`, then `shutdown`), and
  close Shareaza.
- Run `dump.py` and `report.py` after closing the client, or on a copy: rotation fails while a
  reader holds the file.
- `--setting` and `--note` text goes into the report under Conditions, a setting marked
  `setting:`. Never put addresses, host names or paths in it. `--setting` is for the conditions a paired session
  must share (reachability such as "both firewalled", mode, number of ultrapeers), one per
  option, worded the same way in every session; `--note` is for the rest (the session's name and
  time, incidents such as a warm-up that ended at its limit).
- A session where the two clients were not equally reachable, or either capture has drops or is
  marked invalid, or that fails the pacing check, is still reported but does not count: not
  toward a baseline document (section 7), and not in a paired comparison (section 8).

## 7. Baseline

Sessions that count, with the current `main`, saved as `docs/g1-bench/<date>-baseline.md`:
for each query the ratio of Shareaza's to gtk-gnutella's distinct files and distinct
responding hosts, with the median and quartiles over all queries and sessions, the absolute
numbers, and a short reading of where Shareaza falls behind. Three sessions at different times
of day give an estimate of the spread between runs. The 2026-12-05 baseline has one, by the
owner's decision. A later change is judged by back-to-back sessions of the old and the new
Shareaza on the same day, each beside gtk-gnutella (section 8).

## 8. Paired comparison and acceptance

A change to Shareaza's G1 search is judged by a pair of sessions on the same day, run one after
the other with the same procedure and the same `queries.txt`: the **baseline** with the old
Shareaza and the **candidate** with the new one, each beside gtk-gnutella. The ratio to
gtk-gnutella is meant to absorb most of the network's variation between the two. These criteria
were agreed before the first candidate run (issue #152); the reasons and the options left out
are in `docs/design/2026-12-18-g1-bench-acceptance-design.md`.

Each session must first pass the pacing check and the session rules of section 6.
`compare.py` applies the pacing check from the reports and makes the pair inconclusive when a
session fails it. The session rules are checked by hand, and a session that breaks one is not
compared. Either way, run the pair again as after an inconclusive result (below); such a pair
counts as an inconclusive one.
Every paired session states its reachability
with `--setting` ("both firewalled" or "both reachable").

Write each session's report with `--json` and the same `--setting` lines, then compare them:

```bash
python3 report.py ... --setting "both firewalled" --out <runs>/base/report.md \
    --json <runs>/base/report.json
python3 report.py ... --setting "both firewalled" --out <runs>/cand/report.md \
    --json <runs>/cand/report.json
python3 compare.py --baseline <runs>/base/report.json --candidate <runs>/cand/report.json \
    --out <runs>/compare.md
```

`compare.py` matches the queries by word set and, for each query, shows both clients' distinct
hosts and files in each session, the Shareaza / gtk-gnutella ratios and their change (candidate
less baseline). It lists a query found in one session only and a slot a client sent nothing
for. Then it applies the criteria:

- **Measure.** The ratio of distinct responding hosts decides. The ratio of distinct files, the
  median time to first hit and the searches with no results are shown beside it and do not
  decide.
- **Ratio.** A query has a ratio in a session only when both clients sent it and gtk-gnutella
  found at least one host; a query where only gtk-gnutella found something has a ratio of 0.
  Ratios are rounded half up to two decimals (1 host in 8 is 0.13), the same in `report.py` and
  `compare.py`, and a change exists only when both sessions have a ratio.
- **Valid pair.** Both captures complete in both sessions; the same spacing, the same
  `--setting` lines and the same gtk-gnutella version; both sessions pass the pacing check;
  and at least 8 queries with a hosts ratio in both sessions. Anything else makes the result **inconclusive**, with the reasons
  listed. `--note` lines are not compared.
- **Verdict.** For a valid pair, a median hosts change below -0.15 is a **regression**, and
  anything else a **pass**. A median of exactly -0.15 passes.
- **Reruns.** After an inconclusive result, or a session that failed the pacing check, run the
  whole pair again on the same day with the candidate first, at most twice more. If it is still
  inconclusive, the owner decides.

A known limit: a query where gtk-gnutella found one or two hosts has a ratio that moves in
steps of 1 or 0.5, and its change is often 0, which pulls the median towards a pass. Read the per-query
table beside the verdict.

In the summary, `n` counts the searches with a hit message inside their slot, and "no results"
counts the searches sent that brought no result inside their slot, whether they got no hit or
only hits with no result; a hit message with no result counts in both.

The 2.8 line needs a pass before its first release: its release candidate against the last
2.7 release. A regression blocks the release. After three inconclusive pairs the owner may
release without a pass, with the reason written in the release notes. 2.8.0.0 itself was
released as an exception: `docs/RELEASING.md` § *Version lines*.

## 9. GUESS traffic

The report counts GUESS traffic (design: `docs/g1/2026-12-06-guess-design.md`) in a row of each
query's table, `GUESS (key pings / keyed queries / GUESS hits)`, and in the per-session table over
the whole trace. GGEP values are compared after COBS decoding; deflated items stay raw.

- A key ping is an outgoing UDP ping with an empty `QK`. It has no words, so it belongs to a slot
  by time alone: from the slot's start (the first slot from 10 s before it) until the next slot's
  start, and the last slot to the end of the trace. gtk-gnutella also sends key pings in the
  background, apart from any query, so its key pings in a slot are not that query's: compare the
  whole-trace figure.
- A keyed query is an outgoing UDP query with a `QK`. It is also one of the slot's sends and
  belongs to a slot by its words, so a keyed query sent after the next slot has started is in no
  slot.
- A GUESS hit is a UDP hit whose GUID is one of the keyed queries' GUIDs. In a slot it must also
  arrive within the slot's length, like every hit in the table. The count does not look at when
  the hit arrived relative to the keyed query: a client that reuses its search GUID for GUESS, as
  gtk-gnutella appears to, gets its earlier UDP hits on that GUID counted too.

The whole-trace row counts everything the slot rows leave out.

A second whole-trace row counts results: `GUESS results in the whole trace (all / from firewalled
hosts found only through GUESS)`. A firewalled host can be downloaded from only through a push,
which Shareaza sends back along a connection the host's hits came through. The second figure is the
results of firewalled hosts with no hit through a connected ultrapeer anywhere in the trace:
Shareaza cannot download them. A host is firewalled here when its hit says so, as in the slot rows.
It is a lower bound: a connection that closed before the download counts as a way. gtk-gnutella
also uses push proxies, so its figure does not mean that for it.

`guess.py` checks a packet against the design's packet rules and returns the list of violated
rules, empty for a valid packet. `raw` is a whole message, header included, and a GGEP item whose
COBS does not decode makes the packet malformed.

- `check_key_ping(raw)`: TTL 1, hops 0, exactly one `QK` and it is empty, no `SCP`.
- `check_keyed_query(raw)`: TTL 1, exactly one `QK` of 4 to 16 bytes, exactly one `SCP` equal to
  the single byte `0x00`, no OOB flag, no `SO` item, no `Z` item.

## 10. Out-of-band hits

`oob.py` makes the measurement of `docs/design/2026-12-30-g1-oob-design.md`, which says what counts
and what the result decides. Only gtk-gnutella runs. Prepare it as in section 2, as a leaf with its
TCP and UDP ports reachable. Note the values of these three settings, then change them in its shell:

```
set enable_guess FALSE
set search_reissue_timeout 0
set search_max_results 100000
```

- With `search_reissue_timeout` 0 it does not send an open search again. Its shell cannot close one.
- With the largest `search_max_results` it does not stop a search that finds a lot.

Then shut it down (`shutdown`) and start it again. Do the same before each session: after a
plain `shutdown` the searches of the session before come back stopped, and only new ones run. Wait until it has all its ultrapeers
and finds itself reachable. `oob.py` refuses to start when a setting is wrong. It sets
`send_oob_queries` itself and puts it back. Put the three settings back after the last session.

gtk-gnutella takes itself for firewalled after 30 minutes without an incoming TCP connection from
outside. It says so in its queries, and those runs do not count. This happens with an open port too,
when nobody connects. A TCP connection to its port from another network starts the 30 minutes again.
Make one before a run of `oob.py`, and one at least every 25 minutes during it. `print is_firewalled`
shows the state, but just after a start it can be the value of the session before. The report and
`pick` say how many runs were lost this way.

First a pilot, once. It runs each candidate with OOB off, which takes about 90 minutes, and `pick`
keeps the first 24 that find at least 3 hosts. The capture runs in a terminal of its own. Start it
before `oob.py`, and stop it with Ctrl-C when `oob.py` has ended, before gtk-gnutella is shut down:

```bash
python3 gtk_capture.py --gtkg <gtkg> --config-dir <config-dir> --out <runs>/pilot.g1b
```

```bash
python3 oob.py pilot --queries oob-queries.txt --gtkg <gtkg> --config-dir <config-dir> \
    --out <runs>/pilot.json
python3 oob.py pick --capture <runs>/pilot.g1b --slots <runs>/pilot.json --out <runs>/picked.txt
```

If `pick` finds fewer than 24, add candidates to the list and run the pilot again.

Then the two sessions, at least 12 hours apart, each with its own capture (`oob-1.g1b`, `oob-2.g1b`). Wait
at least 30 minutes after the pilot, because an ultrapeer drops a query that comes back sooner. A
session lasts a little over 90 minutes:

```bash
python3 oob.py run --queries <runs>/picked.txt --gtkg <gtkg> --config-dir <config-dir> \
    --out <runs>/oob-1.json
python3 oob.py report --session <runs>/oob-1.g1b <runs>/oob-1.json \
    --session <runs>/oob-2.g1b <runs>/oob-2.json --out <runs>/oob.md
```

The title of the report has the result: `build`, `close` or `inconclusive`. With one session it is
always inconclusive, but the table of that session is complete. An inconclusive session is run
again, at most twice.
