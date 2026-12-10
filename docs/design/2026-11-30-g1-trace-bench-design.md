# Gnutella 1 traffic trace and gtk-gnutella comparison: design

Date: 2026-11-30. Status: **approved by the owner on 2026-11-30.** Decisions marked *(owner)*
were settled with the owner on 2026-11-30. Items marked *(designer's call)* were settled while
writing and are open to correction.

## Intent

The owner wants Shareaza to be a good **user** of the networks it supports. Gnutella 1 (G1) comes
first: as a leaf, Shareaza should find and download what the G1 network offers *(owner)*. Searches
come first and transfers second *(owner)*. Running Shareaza as a G1 ultrapeer again is out of scope.

Nobody knows today how well Shareaza does as a G1 leaf. The owner saw it connect to ultrapeers, but
most search results came from G2, which is the smaller network. That could mean the G1 network
has little to offer, or that Shareaza does not use it well. A static comparison with gtk-gnutella,
a current G1 servent, gives the candidates for the second explanation:

| Area | Shareaza today |
|---|---|
| G1 itself | Off by default (`Gnutella1.EnableAlways = false`, `Settings.cpp:373`). Forced to leaf on every load: "Temporary until G1 ultrapeer has been updated" (`Settings.cpp:785-786`). |
| Out-of-band (OOB) results | Off (`Gnutella1.EnableOOB = false`, "TODO … after OOB fully implemented", `Settings.cpp:375`). No LIME/11-12 reply path. |
| GUESS, query keys | Absent (`QuerySearch.cpp:214` TODO). |
| Push proxies, firewall-to-firewall | Absent (`QuerySearch.cpp:118` TODO; no LIME/21-22). |
| Vendor messages | The LIME, GTKG and GNUC branches are empty TODOs (`G1Neighbour.cpp:1033-1044`). |
| Query status (leaf guidance) | Flag sent (`QuerySearch.cpp:115`); BEAR/11 answered, BEAR/12 handler empty (`G1Neighbour.cpp:1010-1030`). |
| Works | QRP 0.1 leaf to ultrapeer, deflate, alt-locs, THEX, browse host, partial-file sharing, UHC and GWebCache client. |

The table is from reading the code. None of it has been measured on the network.

This design covers the **first piece only**: a way to measure. It adds a G1 traffic trace to
Shareaza and a tool that compares Shareaza's searches with gtk-gnutella's, which is the reference
*(owner)*. It then takes a first baseline measurement. The data from the baseline will set the
order of the search work: OOB, GUESS, query status and the vendor messages. Each of those gets its
own design later, and so do transfers.

The trace is also the debugging tool for that later work *(owner: logs on disk for debugging
sessions)*.

## Goals, non-goals, anti-goals

**Goals.**

1. A Shareaza setting, off by default and present only in builds made with a trace flag, that
   writes every G1 message the client sends or receives
   to a file. That covers TCP and UDP, with the peer's address, the direction and the time.
2. For every G1 query hit that arrives for one of the user's searches, one record in the same
   trace that says what the client did with it: shown, marked bogus, filtered, or dropped, and
   why.
3. A comparison tool that reads a Shareaza trace and a gtk-gnutella capture, both made over the
   same time window, and reports metrics per query for each client side by side.
4. A written procedure for a measurement session. It is run once to produce the baseline report.

**Non-goals.**

- No change to what Shareaza sends on the network. No new protocol features: those come later.
- No ultrapeer work.
- No trace for G2, eD2k, BitTorrent or DC++.
- No change to whether G1 is on by default. That is the owner's separate decision, to be taken
  once G1 works well.

**Anti-goals.** Any of these makes the work a failure even if it runs:

- The trace is on, or a trace file is written, without the user turning it on.
- The trace changes what it measures. Examples: blocking file I/O on a thread that holds
  `Network.m_pSection`, or dropping or delaying packets when the disk is slow.
- The fork comes to depend on anything outside itself, such as a fixed path to a gtk-gnutella
  checkout or a parent directory.
- gtk-gnutella code is copied into the fork. gtk-gnutella is GPL-2.0-or-later; reading its file
  format is fine, and copying code needs the owner's decision.
- A comparison where the two clients were not equally reachable is reported as if they were.

## Constraints

- **Build:** Visual Studio 2022, toolset v143, MFC, as in `README.md`. CI builds with
  `msbuild.yml` and `release.yml`.
- **Settings:** every setting is saved to the registry (`HKCU\Software\Shareaza\Shareaza`). A
  new setting whose default is false needs no migration. Changing an existing default does.
- **Privacy:**
  - The client sends nothing the user did not choose. The trace sends nothing.
  - A trace holds peers' IP addresses and the user's search terms, so it stays a local file in
    the user's `Data` folder, written only while the setting is on.
  - Raw traces and captures are never committed.
- **Unattended clients:** neither client is left running on the live network unattended. A
  measurement session is attended and has a fixed length.
- **Measurement host** *(owner)*:
  - The sessions run on the owner's personal PC, not on a work network. That PC runs Windows for
    Shareaza and WSL for gtk-gnutella and the tool, with a checkout of this repository.
  - A Claude Code session on that PC builds, runs and measures.
  - Both clients must be reachable from the internet in the same way, TCP and UDP: each has its
    own port forwarded. WSL2's default NAT would leave gtk-gnutella firewalled, so the host uses
    WSL's mirrored networking or an equivalent forward.
- **gtk-gnutella** *(owner: the comparison reference)*:
  - It is built from source with its GTK2 interface (`./build.sh`, which needs the GTK2
    development package) and run on WSLg, because a topless build cannot start searches
    (`gcu_search_gui_new_search` in `src/if/bridge/c2ui.c` returns FALSE when running topless).
  - It runs as a leaf that shares nothing.
  - It is driven through its shell. `search add <text>` starts a search (`src/shell/search.c`).
  - Its checkout's location is a parameter of the tool, never a path written into the fork.

## Approaches considered

**A. A trace inside Shareaza, gtk-gnutella's own dump, and a comparison script. Chosen
*(owner, 2026-11-30)*.**
- Shareaza writes its own G1 traffic. gtk-gnutella writes the dump it already supports. A script
  reads both.
- It sees traffic after decompression, and it can record the client's own decision about each
  hit.
- It is the debugging tool for every later G1 feature.
- Cost: a change to the client, which goes through a pull request like any other.

**B. Packet capture (Wireshark or tshark) for both clients.**
- No change to either client, and the same measure for both.
- Rejected:
  - ultrapeers deflate the connection to the leaf, so capture would need compression turned off,
    which changes the behaviour being measured;
  - it cannot see what a client does with a hit;
  - it needs Npcap on Windows.

**C. Counting results in the two user interfaces.**
- Cheap.
- Rejected: it cannot explain any number, and Shareaza's side would be counted by hand.

## Design

### 1. Shareaza: the G1 trace

**Hook.** Every G1 message already passes through `CPacket::SmartDump`. That is how the Packets
window (`WndPacket.cpp`) sees traffic:
- TCP in and out: `G1Neighbour.cpp:235`, `:339`;
- UDP in: `G1Packet.cpp:541`;
- UDP out: `Datagrams.cpp:450`, `:523`, `:562`, `:647`.

The trace hooks in at the same point and records only G1 packets: `CG1Packet`, or
`m_nProtocol == PROTOCOL_G1`. The builder confirms that no G1 send or receive path bypasses
`SmartDump`, and states whether outgoing TCP is dumped when queued or when written. If it is when
queued, record that in the format notes, because it shifts outgoing times.

**Record format** *(designer's call)*. The trace has a format of its own, the *bench format*.
The tool reads only this format, and the capture helper in § 3 converts gtk-gnutella's dump into
it.

- The file starts with a short magic and a version, so the format can change later.
- Every record starts with:
  - an 8-byte little-endian Unix time in milliseconds;
  - 1 byte for the record kind: `0` for a Gnutella message, `1` for an annotation (§ 2).
- A **message** record continues with:
  - one 19-byte header laid out like gtk-gnutella's (`dump_header_set` in `src/core/dump.c`):
    - 1 byte of flags: `UDP 0x01`, `TCP 0x02`, `IPv4 0x04`, `IPv6 0x08`, `TO 0x10` (outgoing),
      `CTRL 0x20` (gtk-gnutella sets it for non-data priority; Shareaza never sets it);
    - 16 bytes of address: the **peer's** address, meaning the destination when `TO` is set and
      the source otherwise. IPv4 is big-endian in the first 4 bytes, the rest zero;
    - 2 bytes of port, big-endian;
  - then the raw Gnutella message: the 23-byte header and the payload.
- An **annotation** record continues with a 2-byte little-endian length and that many bytes of
  UTF-8 text.

gtk-gnutella writes no time and no kind byte. It also writes **two** 19-byte headers before each
transmitted message: the `TO` header, then a `FROM` header with the local address
(`dump_packet_from_to`, `dump.c:347-388`). Received messages have one header. The helper keeps the
`TO` header and drops the `FROM` one, since the local address carries no information for the
report. Shareaza records no local address.

**Times** *(designer's call)*:
- Each client's times come from its own clock. Every metric is relative to that client's own
  sending of the query, but the driver's clock defines the slots, so the host clocks must agree
  within about a second.
- Shareaza stamps an outgoing TCP message when it is queued, because `SmartDump` runs right after
  `m_pOutbound->Add` (`G1Neighbour.cpp:235`), and an incoming one when it is parsed.
- gtk-gnutella's records are stamped when the helper reads them from the pipe.
- Both choices are stated in the report. One-second precision is enough for 10-second windows.

**Writing.** Recording a packet must never block the thread that calls `SmartDump`:
- Records go into an in-memory queue.
- A writer drains the queue to the file outside any network lock.
- If the queue passes a fixed cap, records are dropped and counted. The count is written to the
  trace and to the log when tracing stops, so a measurement with drops is visibly incomplete.
- The file rotates at a size limit, like `Shareaza.log` (`Shareaza.cpp:1497-1512`).

**Settings** *(designer's call on names)*:
- `Gnutella1.Trace` (bool, default **false**);
- `Gnutella1.TraceMaxSize` (MB, with a sensible default and the same 100 MB ceiling as
  `General.MaxDebugLogSize`);
- the file is `Data\G1Trace.bin`.

Both settings appear in *Advanced settings* automatically (`PageSettingsAdvanced.cpp:80`). No
dialog change is planned. Turning the setting on or off takes effect without a restart.

**Build flag** *(owner, 2026-11-30)*:
- The trace, the annotations and both settings are compiled only when the build defines
  `SHAREAZA_G1_TRACE`. The name is the designer's call.
- The builder chooses how the flag is passed: an MSBuild property such as `/p:G1Trace=true` that
  adds the define is one way.
- `release.yml` and `msbuild.yml` do not set it, so released installers contain none of this
  code. The trace ships later, in a release together with the search work it serves.
- CI still compiles both ways, so the flagged code cannot rot. The unit test in § 3 builds with
  the flag.
- The procedure in § 4 builds Shareaza with the flag on the measurement host.

### 2. Shareaza: hit disposition

For each G1 query hit for one of the user's searches, one **annotation record** in the trace
*(designer's call)*. It goes through the same non-blocking queue as the messages, not into
`Shareaza.log`. `Shareaza.log` is written synchronously (`CShareazaApp::AppendMessage`), and the
hit paths may run under network locks, so logging there would break the anti-goal above. The
record carries:
- the search GUID (the query MUID on the wire);
- the responding host;
- the file's SHA1 if it has one, and its name;
- the disposition.

Dispositions:
- **shown:** added to the search window;
- **bogus:** `m_bBogus` set, for example by the schema type filter (`MatchObjects.cpp:264-268`) or
  the bogus-hit checks (`QueryHit.cpp:287`, `:338-685`);
- **filtered:** hidden by the window's filters;
- **dropped:** discarded before matching, for example as an invalid packet or by `Security`.

The builder finds the decision points. G1 hits reach `CSearchManager::OnQueryHits`
(`SearchManager.cpp:344`; the UDP path at `G1Packet.cpp:875`) and `CMatchList::AddHits`
(`MatchObjects.cpp:201`). A hit whose fate cannot be told apart from another gets the more general
label rather than a guessed one. The text uses tab-separated fields and is fixed in the tool's
README.

Annotations are written only while `Gnutella1.Trace` is on, so they add nothing otherwise.

### 3. The comparison tool

Location *(designer's call)*: `tools/g1-bench/` in this repository. It is Python 3 with the
standard library only, run from WSL, and has a `README.md` with the procedure. It has three
parts:

1. **Capture helper for gtk-gnutella:**
   - Creates the named pipes in the gtk-gnutella configuration directory. `dump.c` opens existing
     files only.
   - Checks that the address filters `dump_rx_addrs`, `dump_tx_from_addrs` and `dump_tx_to_addrs`
     are empty. Empty means every address is dumped (`ipset_contains_addr`'s `any` argument); a
     non-empty filter would silently thin the capture.
   - Finds record boundaries itself, since the pipe is a plain byte stream: 19 header bytes, 19
     more if the first has `TO` set, then the 23-byte Gnutella header, whose bytes 19-22 give the
     payload length (little-endian). A payload length above a fixed sanity cap, or a pipe that
     closes mid-record, means the stream is out of step. The helper then stops and marks the
     capture invalid rather than guessing.
   - Turns on `dump_received_gnutella_packets` and `dump_transmitted_gnutella_packets` through the
     shell.
   - Reads the pipes and writes each record with the 8-byte time prefix. It keeps reading fast
     enough that gtk-gnutella never disables the dump. A disabled dump is reported.
   - The gtk-gnutella binary and configuration directory are arguments.
2. **Query driver:**
   - Reads a query list and starts each query in both clients at the same time, spaced by a fixed
     interval.
   - gtk-gnutella: `search add` through its shell.
   - Shareaza: the builder evaluates two ways and documents the one chosen:
     - a `magnet:?kt=<keywords>` link passed to `Shareaza.exe`. `kt` is parsed at
       `ShareazaURL.cpp:774`. Check whether it starts a search without a click;
     - the Remote web interface, `/remote/search` (`Remote.cpp:429`, `Remote.Enable` default
       false). It listens on the client's public port, so it needs a strong password, is on only
       for the session, and the procedure turns it off afterwards.
   - Fallback: the operator types the queries by hand, and the driver prints when to type each
     one.
3. **Report:**
   - Groups the traffic by **logical query** *(designer's call)*. A logical query is one entry of
     the query list. It covers every outgoing G1 query whose word set equals that entry's and
     that falls between the slot's start minus 10 s and the next slot's start (the last slot:
     the end of the session), whatever the MUID and however many times it was sent: one
     client may send it to several ultrapeers or send it again. Hits, TCP or UDP, are matched to
     it through any of those MUIDs, and the number of sends is reported.
   - Per query and per client, it reports:
     - hits received;
     - distinct files, by SHA1 where present, otherwise by name and size;
     - distinct responding hosts;
     - responders that are firewalled (the push flag in the hit trailer);
     - hits by transport: TCP through the ultrapeer, or UDP (OOB);
     - time to the first hit, and hits in successive 10-second windows.
   - Per session, it reports:
     - the ultrapeers connected over time;
     - the vendor codes seen in pongs and hits;
     - every vendor-message type received, counted, with Shareaza's unanswered ones marked;
     - for Shareaza, the totals of the hit dispositions from the annotation records.
   - Output is a Markdown table with no IP addresses, so the report can be committed.

**Tests:**
- The record writer gets a unit test in `tests/`, in the style of `tests/receive-budget`, with a
  workflow like `receive-budget-test.yml`.
- The tool's parsers get tests run by `python3 -m unittest`, on synthetic records built by the
  tests themselves, with no captured traffic and no real addresses.

### 4. Measurement procedure and baseline

The procedure goes in `tools/g1-bench/README.md`:

1. **Host check.** Both clients get distinct forwarded ports. Shareaza's connection test (*Help →
   Connection test*) and gtk-gnutella's own firewall status must both say "not firewalled" for
   TCP and UDP. If either one is firewalled, that goes on the report's first line.
2. **Setup.**
   - Shareaza: G1 only (G2, eD2k, BitTorrent and DC++ off), leaf, `Gnutella1.Trace` on.
     `General.DebugLog` may be on as well, to help with debugging, but the report does not read
     it.
   - gtk-gnutella: leaf, sharing nothing, capture on.
   - Both are set to the same number of ultrapeer connections where each allows it. Shareaza
     uses `Gnutella1.NumHubs`; the builder finds gtk-gnutella's property.
3. **Warm-up** until both hold their full number of ultrapeer connections, or a fixed time limit
   is reached. The limit is recorded.

   *Session rules (designer's call):*
   - If the ultrapeer counts cannot be matched, or the warm-up ends at the limit, the session goes
     on and the report says so.
   - If the two clients are not equally reachable, or either capture has drops or is marked
     invalid, the session is still reported but does not count toward the baseline.
4. **Queries:**
   - The fixed list runs at a fixed spacing. The spacing must respect both clients' own search
     rate limits; the builder checks gtk-gnutella's.
   - The list *(designer's call)* has about 20 queries: common media keywords, a few
     Linux-distribution and freely licensed file names, and a few rare terms. It is kept in the
     tool directory, and the owner may change it.
5. **Stop** both clients, collect the files, and run the report.

The **baseline** is three sessions that count, at different times of day, with the current
`main`. It is saved as `docs/g1-bench/<date>-baseline.md`. The comparison *(designer's call)*
uses, for each query, the ratio of Shareaza's to gtk-gnutella's distinct files and distinct
responding hosts. The baseline gives the median and quartiles of those ratios over all queries
and sessions, as well as the absolute numbers. It ends with a short reading of the numbers: where Shareaza
falls behind and which of the candidate features the data points at. That reading is the input
to the next design.

## Left to the builder

- The exact hook placement and the queue and writer mechanics. The writer must stay non-blocking
  and must not take a network lock.
- The disposition decision points, and the exact log line format, which must parse cleanly.
- The Shareaza search-driving method from § 3.2, after trying both options.
- gtk-gnutella's properties for leaf mode, the ultrapeer count and its search rate limit.
- How the work splits into pull requests. A suggested split: the trace and dispositions (C++) in
  one; the tool, procedure and baseline in another.

## Settled with the owner

- The trace does not ship in the next release. It stays behind a build flag until it ships
  together with the rest of the G1 work *(owner, 2026-11-30)*.
