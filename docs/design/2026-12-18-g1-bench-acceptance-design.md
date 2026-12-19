# G1 bench: paired comparison and acceptance criteria

Issues #151, #152 and #155. The procedure is in `tools/g1-bench/README.md`, section 8; this
document records why the criteria are what they are and which options were left out.

## Problem

The 2026-12-05 baseline (`docs/g1-bench/2026-12-05-baseline.md`) has one session, by the owner's
decision. Its quartiles are over the queries of that session and say nothing about how much two
sessions differ. The baseline itself chose how later changes are judged: back-to-back sessions
of the old and the new Shareaza on the same day, each beside gtk-gnutella. What was missing was a
tool to compare two such sessions and criteria, agreed before the first candidate run, that turn
the comparison into a pass, a regression or an inconclusive result.

## Decisions

Agreed by the owner on 2026-12-18. The rows on valid pairs, reruns, settings, pacing and few
hosts, and the exception of the milestone row, were settled after the reviews of the first
draft.

| Question | Decision |
|---|---|
| Measure | The per-query ratio of distinct responding hosts, Shareaza / gtk-gnutella. Files, time to first hit and empty searches are reported, not decisive. |
| Change | Candidate ratio less baseline ratio, per query, both rounded half up to two decimals. |
| Tolerance | A median change below -0.15 is a regression; -0.15 itself passes. |
| Minimum sample | 8 queries with a hosts ratio in both sessions. |
| Valid pair | Complete captures, same spacing, same `--setting` lines, same gtk-gnutella version, and both sessions pass the pacing check. |
| Reruns | The whole pair again with the candidate first, at most twice more on the same day, after an inconclusive result or a session that failed the pacing check; then the owner decides. |
| Milestone | 2.8.0.0 needs a pass of its release candidate against the last 2.7 release; a regression blocks it. After three inconclusive pairs the owner may release without a pass, with the reason in the release notes. |
| Settings | A new `report.py --setting` option carries what a pair must share; `--note` stays free and is not compared. |
| Pacing | A session fails when, in more than 2 slots, one of Shareaza's ultrapeers gets the slot's TCP query more than 10 s after the slot's start, or not at all. A failed session makes its pair inconclusive. `report.py` measures it and `compare.py` applies it (#211). |
| Few hosts | Queries where gtk-gnutella found one or two hosts count like any other; the limit is documented. |

Why these:

- **Hosts rather than files.** A host that shares many matching files moves the files ratio a
  lot and the hosts ratio by one. The hosts ratio is closer to what a G1 search change acts on:
  how many responders a query reaches.
- **0.15.** The owner's judgement. The only data is the baseline's single session, whose
  quartiles spread across queries, not between sessions: on its ten slots with clean pacing the
  hosts ratios have quartiles 1.00 and 1.31. The tolerance is to be revisited once the first
  pairs show how much a session's median moves.
- **The median.** A few queries that lose everything, as rare queries often do on the live
  network, move a mean a lot and a median little.
- **8 queries.** The baseline's clean slots gave 9 queries with a ratio. 8 is reachable with
  the current query list, and a median of fewer moves with a single query.
- **Two decimals, rounded half up, before the change.** The tolerance is compared on the same
  rounded values the report shows, so a drop that prints as -0.15 passes. A median of an even
  number of changes can fall between two hundredths; it is shown with three decimals.
- **The candidate first on a rerun.** The second session of a pair runs later in the day, and the
  network drifts. Running the candidate first on a rerun spreads that drift over both builds.
- **`--setting` apart from `--note`.** The baseline's notes name the session and its time and
  record incidents, so two real sessions never have the same notes. Comparing them would make
  every pair inconclusive.
- **Pacing in the comparison.** Counts alone do not show when each query left. Without the
  check, December's session 4, rejected for its pacing, compared with session 5 gives a pass
  with no condition; only Shareaza's median time to first hit (89.7 s in session 4 against
  1.2 s in session 5) shows something is wrong. The check was first done by hand and is now in
  the tools (#211); the report format became version 2, and `compare.py` refuses version 1,
  which has no pacing.
- **The slot's ultrapeers.** A slot's ultrapeers are the peers with TCP traffic both in the 60 s
  before the deadline (the start plus 10 s) and during the slot. A neighbour that connects
  after the deadline gets the open search's query when it connects; counting it would make a
  slot late with nothing wrong in the pacing. A neighbour gone before the slot never gets the
  query. On the December captures every window from 30 s to 125 s before the deadline gives the
  same counts, 19 and 10.
- **Every ultrapeer, not the first.** The check is there so that every ultrapeer gets each query
  at once. Timing only the first ultrapeer reached would miss a search left open past the cue,
  which delays the ultrapeers it re-queried for the rest of the run: in session 5, one search
  closed late put two of the three ultrapeers 69 to 114 s behind in slots 11 to 20, while the
  third, a replacement, got each query at once. Timed on the first ultrapeer, session 5 has 2
  late slots; timed on every ultrapeer, 10, and it fails. Session 4 fails either way, with 19.
  Both December sessions were accepted before this rule existed; a paired session from now on
  must pass it.
- **More than 2 slots.** Up to 2 late slots tolerate an isolated incident, such as a connection
  replaced during a slot. A search left open past the cue affects every later slot and fails
  the session.

## Known limits

- A query where gtk-gnutella found one or two hosts has a ratio that moves in steps of 1 or
  0.5, and its change is often 0, which pulls the median towards a pass. In December's sessions 4
  and 5, 6 of the 12 paired queries were of that kind. A minimum host count would leave too few
  queries with the current list; the per-query table is to be read beside the verdict.

## Options left out

- **Both ratios decide.** Stricter, but each of the two can fail for reasons the other does not
  share, and the result would more often be inconclusive.
- **The files ratio alone.** It was the first figure of the baseline summary, but it depends on
  how many files the responders share.
- **A tolerance of 0.10 or 0.25.** 0.10 would more often flag the network than the change;
  0.25 lets a loss of a quarter of the responders through.
- **6 queries and one rerun.** Fewer sessions, but a median of six moves with one query.
- **A statistical test across queries.** The queries are not independent samples of one
  distribution: popular and rare queries behave differently, and the rare ones mostly have no
  ratio. A median with a fixed tolerance is simpler to read and to rerun.
- **Report only.** The owner chose that the 2.8 release waits for a pass.
- **Comparing the `--note` lines.** See `--setting` above.
- **Any late slot fails the session.** One replaced connection would fail a whole session.
- **An automatic pacing check from the start.** It was first left to its own issue, to agree
  the measure; #211 added it once the rule was settled.
- **Every peer with traffic in the slot.** A neighbour replaced during the slot would make the
  slot late.
- **Timing the first ultrapeer reached.** Session 5 would pass while two of its three
  ultrapeers got half its queries late.
- **Only a growing delay fails the session.** Session 4 would then be compared.
- **A pass needed whatever happens.** After three inconclusive pairs the owner may release with
  a written reason; a regression still blocks.
- **A minimum of 3 gtk-gnutella hosts per query.** With the current query list, a pair would
  rarely reach 8 such queries.

## The tools

- `report.py --setting TEXT` adds a setting under Conditions, marked `setting:`.
- `report.py --json FILE` writes, beside the Markdown, the data `compare.py` reads: the notes
  and settings, whether each capture is complete, the client versions, each slot with both clients' metrics,
  and each client's summary (#155: searches sent, median time to first hit over the searches
  with a hit, with its sample size, and searches with no results).
- `compare.py --baseline FILE --candidate FILE --out FILE` matches the queries by word set,
  lists a query found in one session only, and lists every slot a client sent nothing for. It
  shows the counts, ratios and changes per query for hosts and for files, both clients'
  summaries for both sessions, and the verdict with its reasons.

The tests use synthetic sessions: missing observations (a query in one session only, a slot a
client did not send), zero denominators (gtk-gnutella found nothing), the tolerance's edge and a
median between two hundredths.
