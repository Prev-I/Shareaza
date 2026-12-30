# Out-of-band query hits on Gnutella

Date: 2026-12-30. Issue: #238. Status: proposed. Asking is not built before the measurement in §
*First: measure*.

With out-of-band (OOB) delivery, a host that has results for a Gnutella query sends them to the
searcher over UDP and not back along the query's route. The issue describes the messages. This
design answers its four questions, and sets the rules the code would follow.

References read: gtk-gnutella at 7a50b3894 (`src/core/oob.c`, `vmsg.c`, `search.c`, `dq.c`,
`guid.c`) and WireShare (`OOBHandler`, `ReplyNumberVendorMessage`, `LimeACKVendorMessage`, `GUID`).

## Answers to the four questions

1. **Asking only.** Answering out of band is a separate decision, with a design of its own, and this
   one does not prepare for it.
2. **Version 3 only.** A version 3 reply carries a token that ties the hits to the claim.
   gtk-gnutella and WireShare both speak it. Reply numbers of versions 1 and 2 are ignored. The
   measurement counts the versions received.
3. **The gain is not known, so it is measured before any code.** A gtk-gnutella ultrapeer already
   claims OOB hits for a leaf that did not ask for them, and passes them on over TCP.
4. **`Gnutella1.EnableOOB` stays off** until the measurement and then a live run have passed. The
   change of the default is a pull request of its own. The setting used to put the OOB flag and an
   `SO` item on a query whose GUID has no address, which cannot work. Pull request #307 removed
   that, and until asking is built the setting does nothing.

## First: measure

gtk-gnutella can already ask, so it shows what a leaf gains without new Shareaza code. The two
clients differ, so its gain is an estimate and not a limit for Shareaza's. A result below the bar
still ends the work: what a mature client does not gain is not worth building here. One above it
only allows building behind the setting.

gtk-gnutella runs as a leaf, with its TCP and UDP ports reachable from outside and GUESS off,
because GUESS finds hosts of its own and hides the difference. A session has 24 queries, each run
three times:

- **on:** `send_oob_queries` on;
- **off:** the same setting off, the run that "on" is compared with;
- **control:** off again, to show how much two equal runs differ.

A gtk-gnutella ultrapeer drops a query that the same leaf repeats within 1,700 seconds. So the
session goes three times through all 24 queries, one every 75 seconds, with at least 30 minutes
between two runs of the same query and a new GUID for each run. Each time a third of the queries is
in each of the three states, and the states rotate. Every run is observed for 120 seconds from its
first query. A second session starts at least 12 hours after the first, with at most one of its
ultrapeers.

The searches stay open, because gtk-gnutella's shell cannot close one. It does not send them again
by itself (`search_reissue_timeout` 0), but an ultrapeer that connects later still gets them, and
then drops the next run of the same query. Such a run is not valid.

The queries come from a pilot that runs a longer list once with OOB off, and keeps the first 24 that
find at least 3 hosts. In six recorded sessions of the bench only 6 or 7 of its 20 queries did, too
few for the rule below.

The capture of `tools/g1-bench/` gives for each run:

- the distinct responding hosts. A firewalled host counts only if it also answered through a
  connected ultrapeer in the same run, as in #223. A host that answered only over UDP counts when
  its hits came after a reply number of version 3 that gtk-gnutella claimed. The other hosts are
  counted apart and do not decide;
- the reply numbers (`LIME/12`) received, by version;
- the time from a claim (`LIME/11`) to its first hit, and between its hits.

`tools/g1-bench/oob.py` drives the sessions and applies the rules of this section.

The change of a query is its hosts in "on" over its hosts in "off", less one. The control change is
the same with "control" in place of "on". A query counts when:

- it has at least 3 hosts in "off";
- its three runs went to the same number of ultrapeers;
- all the queries of a run asked for OOB as its state says, and none of them said that gtk-gnutella
  is firewalled;
- none of those ultrapeers had received the same words from another search in the 1,700 seconds
  before a run.

So an ultrapeer that is replaced late in a session spoils few queries, and one that is replaced
earlier can spoil the session. A session is inconclusive when fewer than 16 queries count, when
gtk-gnutella held back claims to save bandwidth or used GUESS, or when the session or its capture is
incomplete. It is run again, at most twice. After that the owner decides. **Asking is built only
when, in both sessions:**

- the median change is +15% or more;
- it is larger than the median of the control changes, taken without their sign;
- at least 70% of the queries that count have more hosts in "on" than in "off".

When two valid sessions do not show this, #238 closes with this document, and `EnableOOB` and the
two fields nothing reads (`m_bOOB`, `m_bOOBv3`) are removed.

## If it is built

### The query

- A search asks for OOB when `EnableOOB`, `EnableGGEP` and `VendorMsg` are on, the client's TCP and
  UDP ports count as reachable (#196, #216) and its external IPv4 address is confirmed. A
  gtk-gnutella ultrapeer claims the hits itself for a leaf that says it is firewalled. Otherwise the
  query is the one sent today.
- The G1 query of such a search has a GUID of its own: the address in bytes 0 to 3 in network order,
  the UDP port in bytes 13 and 14 little-endian, the other ten bytes random. The search keeps it
  until it ends. The Gnutella2 query and the GUESS queries keep theirs. So does the multicast query,
  which never sets the OOB flag.
- Hits and query status requests for this query carry that GUID, and the search is found by it.
- The OOB flag goes only to an ultrapeer that reported the same address for the client in the
  handshake. One that knows it under another address drops such a query.
- When the address or the port changes, or a port stops being reachable, the search goes on with the
  same GUID, no longer sets the flag and takes no new offers. Its open claims run out.
- The query sets the OOB flag and an empty `SO` item, which says version 3. It sends neither `NP`
  nor `LIME/13`: gtk-gnutella ignores the first, and the two clients give the second different
  meanings.

### The claim

`LIME/12` version 3 is taken only over UDP and IPv4, and only when its GUID is the G1 GUID of a
running search that asked. Its payload is the number of results, 1 to 255, and a flags byte. The
sender must pass the same address filter as a GUESS host. Anything else is dropped without an
answer.

The answer is `LIME/11` version 3 to the datagram's sender, under the same GUID: the number of
results wanted and an `SO` item with a new random token of 8 bytes. The limits:

| Limit | Value |
|---|---|
| Results claimed from one host | the number offered, at most 50 |
| Claims for one IP address in a search, whatever the port | 1 |
| Claims open at the same time in a search | 32 |
| Claims in all in a search | 128 |
| Repeats of a claim, when the same address and port offers again before its first hit | 2 |
| Time without a hit | 30 seconds |
| Time in all | 5 minutes |
| Claims and repeats sent by the client in a second, over all searches | 10 |

A repeated claim carries the same token and number. It is not a new claim, but it counts in the
claims per second. It does not restart the two times. An offer over that limit is dropped and is
usually lost. A claim whose datagram could not be sent is closed and does not count in the other
limits. The limits of a search are not reset when it is continued. 50 is gtk-gnutella's own default
(`search_max_items`), and it sends the messages of one claim 2.5 to 7.5 seconds apart. The
measurement may change the two times. When a search has used all its claims, it no longer sets the
OOB flag.

### The hits

A G1 hit received over UDP is an OOB hit when all of these hold:

- its GUID is the G1 GUID of a running search;
- the sender's address and port are those of an open claim of that search;
- its `SO` item is the token of that claim;
- the claim still has results to come. A hit's results are subtracted from it. The hit that reaches
  or passes zero is delivered whole and closes the claim, so a claim can bring more than it asked
  for, by less than one packet. A datagram that arrives twice is subtracted twice.

It is delivered to the search whatever its TTL, and never routed on. A hit over UDP whose GUID is
the G1 GUID of a search and that fails one of these tests is dropped, whoever sent it.

The token is in the GGEP block of the hit's trailer. The first two tests run before the hit is read,
the other two after it is read and before it is delivered. The claim is looked up again for them, so
a claim that ran out in between drops the hit.

### The query status

An ultrapeer that runs a dynamic query asks the leaf how many results it has (`BEAR/11`). The client
already answers with `BEAR/12`. The G1 GUID finds the search, as above. One thing changes: when the
search list is busy the client does not answer, where today it says that the search has ended. The
number stays the one sent today: the hits of every network, after the search window's filter.

### Where the code goes

- `shareaza/G1Oob.h`, header-only and free of MFC: the GUID, the reader of `LIME/12`, the writer of
  `LIME/11`, the reader of a hit's `SO` item, and one object that decides about offers and hits,
  with a lock of its own. Its test is in `tests/g1-oob/`. The expected bytes come from the message
  formats in the two references.
- `CG1Packet::OnVendor` and `CG1Packet::OnCommonHit` call it. Both run behind `CG1Packet::OnPacket`,
  so **extraction 4 of the coupling map (#263) is not needed** and that part of the issue can be
  dropped.
- `CQueryHit::FromG1Packet` keeps the token of the hit's `SO` item. `CNeighbour` keeps the address
  its peer reported in the handshake, which is not kept today. `CQuerySearch`, `CManagedSearch` and
  `CSearchManager` hold the GUID and the flag.
- A build with the G1 trace records the decision for each offer and hit, and the bench report counts
  OOB hits apart.

### Checks before the default changes

- A live run against gtk-gnutella: a search with OOB on gets hits over UDP after its claims.
- The measurement above, repeated with this client: the same three runs and the same bar.

## Rejected

- **Answering as well.** Two designs in one, and the gain for this client's user is none.
- **Version 2 as a fallback.** Its hits carry no token.
- **Building first, measuring with this client.** The gain may be nil, because ultrapeers already do
  this for their leaves.
- **Refusing to be proxied.** The client loses nothing when an ultrapeer claims hits for it.
