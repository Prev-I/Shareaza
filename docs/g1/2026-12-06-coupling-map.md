# Couplings between G1 and the other networks: map and extraction order

Date: 2026-12-06, refreshed 2026-12-18. Base: `main` at 44c1ce2ec, which holds GUESS (#201, #202).
Paths are under `shareaza/` unless noted.

**Status, 2026-12-31.** Ranks 1, 2, 3, 5 and 6 are done: rank 1 in #204 (the `G1Search::NextQuery`
core) and #208 (`ExecuteG1Neighbour`), rank 2 in #205, rank 3 for #263, rank 5 in #207 and rank 6 in
#206. Rank 4 is dropped: the design for out-of-band query hits (#308) does not need it. The rest of
this map still describes 44c1ce2ec, before those pull requests: its line references and counts are
at that commit.

## Why

The goal is a Shareaza that is a good Gnutella 1 (G1) leaf. The owner chose not to refactor the
network code in one large change. This map shows where one network's code reads or writes
another network's state, and which settings and fields the networks share. It ends in a ranked
list of extractions. Each extraction lands alone, just before the G1 feature that needs it, in a
pull request that the G1 bench (`tools/g1-bench`) checks. Every extraction except rank 2 changes
no behaviour.

New G1 features follow the GUESS pattern (`docs/g1/2026-12-06-guess-design.md`). The rules live
in an MFC-free core, tested with g++, and a thin step in the MFC code does the I/O. An extraction is
worth a pull request when it gives the next feature such a seam.

The map describes `main`. G1 is forced to leaf mode at start-up (`Settings.cpp:794`), so this
map also says which couplings a G1 leaf reaches and which ones need G2 on as well.

## How the map was made

Four read-only passes ran over `main` at e5b558b3d with one brief. They covered G1 code, G2 code,
the eD2k, Kad, BitTorrent and DC++ code, and the shared modules (`CQuerySearch` and `CQueryHit`
fields, the `Settings.Gnutella` group, and the step order of `CManagedSearch::Execute`). They sorted
each coupling into the five kinds below, from grep and from reading parts of each file. Every
`file:line` in the ranked list was then read at 954a77904. On 2026-12-18 every reference was carried
to 44c1ce2ec through the diff, the cited lines that had changed were read again, and the GUESS
section was written. The appendix keeps grep-level rows from the passes, and its `Checked` column
says which rows were read.

## The five kinds of coupling

The counts below come from `git grep` at 44c1ce2ec. Appendix C gives the commands.

### 1. Cross-network access

One network's code uses another network's class, field or packet type. The clusters:

- **Wrapping.** `CQueryHit::FromG1Packet` reads a G1 hit inside a G2 `HIT_WRAP`
  (`QueryHit.cpp:115-124`), `CG2Packet::New(type, CG1Packet*)` builds one
  (`G2Packet.cpp:127-143`), and `CNetwork::RouteHits` edits the inner G1 header
  (`Network.cpp:1642-1650`).
- **Push relays.** `CG1Neighbour::OnPush` builds a G2 push (`G1Neighbour.cpp:1234-1244`), and
  `CG1Neighbour::SendG2Push` builds a G1 push for `CNetwork::RoutePacket`
  (`G1Neighbour.cpp:1256-1272`, `Network.cpp:1533`).
- **Shared handlers.** `CDatagrams::OnDatagram` takes every network's UDP and tries G1 first
  (`Datagrams.cpp:1023-1048`). `CNeighbour::OnCommonHit` and `OnCommonQueryHash` serve G1 and G2
  (`Neighbour.cpp:516-611`).

### 2. Shared settings

| Group | Where it is read |
|---|---|
| `Settings.Gnutella1.*` | 191 lines in 37 `.cpp` files. 35 lines are in 4 G1 files (`G1*.cpp`, `NeighboursWithG1.cpp`), and 156 lines are in 33 other files. |
| `Settings.Gnutella2.*` | 139 lines in 28 files outside the G2 files and `Settings.cpp`. |
| `Settings.Gnutella.*` | 13 settings, 38 reading lines. G1 and G2 share all of them. |
| `Settings.Gnutella1.*` in G2 code | 5 lines (`G2Neighbour.cpp:230`, `499`, `541`, `561`, `G2Packet.cpp:1063`), plus 2 G2 paths in shared code (`Neighbour.cpp:566`, `Network.cpp:1639`). |

Most of the G1 reads outside G1 files gate features with `Gnutella1.EnableToday` in the
connector, the host cache, discovery, downloads and the UI. They are switches, not shared
tuning. The G1 tuning that reaches G2 is the seven lines in the last row (rank 3). No eD2k,
BitTorrent or DC++ file reads a `Settings.Gnutella*` group.

### 3. Protocol branches in shared code

Shared modules hold 268 references to `PROTOCOL_G1`, `CG1Packet` or `CG1Neighbour` in 41 files.
The largest clusters are `NeighboursWithConnect.cpp` (29), `DiscoveryServices.cpp` (28),
`ShakeNeighbour.cpp` (22), `LocalSearch.cpp` (14) and `Network.cpp` (12). `ManagedSearch.cpp`
has only 6, but `CManagedSearch::ExecuteNeighbours` holds the whole G1 query step (rank 1).

### 4. Shared mutable state

- **Route caches.** `Network.QueryRoute` and `Network.NodeRoute` hold G1 and G2 entries. Dropping
  a neighbour removes that neighbour's routes from both (`NeighboursBase.cpp:301-302`).
- **The QRP master table.** `QueryHashMaster` merges the local library, the shared downloads and
  every leaf table of any network (`QueryHashMaster.cpp:72-95`, `121-169`). A G1 leaf sends it to
  its ultrapeers (`Neighbour.cpp:308-322`).
- **`CNeighbour::m_tLastQuery`.** This is the per-neighbour query time behind
  `Gnutella1.QueryThrottle`, a base-class field that the G1 step reads (`ManagedSearch.cpp:314`).
  A local send writes it (`Neighbour.cpp:260-261`).
- **`CManagedSearch::m_nHits`.** Two code paths write it. `SearchManager.cpp:396` adds one per
  hit on the G1 and G2 hit paths (`G1Packet.cpp:986`, `G2Packet.cpp:1065`, `Neighbour.cpp:568`).
  `CSearchWnd::UpdateMessages` sets it to the window's filtered hit count, which covers every
  network the window shows (`WndSearch.cpp:762`). The G1 step reads it as its result cap
  (`ManagedSearch.cpp:351`), and so does the GUESS step (`ManagedSearch.cpp:563`).
- **`CQuerySearch::m_oGUID`.** A search has one GUID for every network. The G1 query
  (`QuerySearch.cpp:108`) and the G2 query (`QuerySearch.cpp:483`) carry it. Only a successful
  DC++ search, or a successful eD2k search that carries no eD2k hash, stores it as
  `SearchManager.m_oLastSearch` (`ManagedSearch.cpp:417`, `421`). OOB needs a G1 query GUID that
  carries the leaf's address, and GUESS already gives its query a GUID of its own. OOB decides
  whether G1 queries get a separate GUID.
- **`CQuerySearch::m_bAndG1`.** The G2 branch writes it and the G1 send reads it (rank 2).
- **The host cache file.** All lists live in one `HostCache.dat` (`HostCache.cpp:186-211`).

### 5. Shared types used as unions

- **`CQuerySearch`** (`QuerySearch.h:56-96`) carries fields for four networks: 10 G1 fields, 6 G2
  fields, 5 DC++ fields, 1 eD2k field, and `m_bAndG1` and `m_bDropMe`, which several networks use.
  Six of the G1 fields are never read (rank 6 deletes four of them).
- **`CQueryHit`** holds every network's hits. `m_oClientID` is a G1 or G2 GUID for those networks,
  and the eD2k parser stores an address in it (`QueryHit.cpp:1801-1806`, grep-level).
- **`CNeighbour`** holds G1 fields in the base class: `m_bGGEP`, `m_bExtProbes`, `m_nMaxTTL` and
  `m_pQueryTableRemote`.

## The ranked extractions

The rank weighs three things: how soon the item unblocks G1 work, how small and behaviour-neutral
the change can be, and the risk. Rank 6 is cleanup. The `NeighboursWithConnect` rules that tie G1
to G2 are behaviour choices, not extractions, so they are in the owner questions (question 2).

| Rank | Extraction | Unblocks | Size | Risk |
|---|---|---|---|---|
| 1 | The G1 query step out of `CManagedSearch` | the 120 s throttle, a home for GUESS | about 250 lines | medium |
| 2 | `m_bAndG1` set by the G1 step, not by the G2 branch | G1 sends stop depending on G2 sends | about 10 lines | low, but a behaviour change in one case (question 1) |
| 3 | G2 copies of the three G1 settings that G2 reads | tuning G1 without changing G2 | about 40 lines | low |
| 4 | The G1 receive path in `CDatagrams` as one function | OOB, if it needs UDP of its own | about 40 lines, not yet | low |
| 5 | The G1 branch of `CNetwork::SendPush` | none soon | about 30 lines | low |
| 6 | Delete four unread G1 fields of `CQuerySearch` | nothing, cleanup | about 15 lines | none |

### 1. The G1 query step out of `CManagedSearch`

**What moves.** Everything that `CManagedSearch` decides for G1. The send stays in the shared loop
(`ManagedSearch.cpp:396-428`), which every network uses. The moved parts:

- the G1 case of the per-protocol throttle (`ManagedSearch.cpp:312-316`)
- the TTL rule, with and without `X-Ext-Probes`, and `ToG1Packet` (`ManagedSearch.cpp:339-372`)
- the multicast gate and `ExecuteG1Mesh` (`ManagedSearch.cpp:223-231`, `613-622`)
- the state `m_tLastG1` and `m_pG1Nodes` (`ManagedSearch.h:137`, `141`)

**Target shape.** A header-only core, `shareaza/G1Search.h`, MFC-free like `G1Guess.h`:

```cpp
namespace G1Search {
struct Ultrapeer {
	bool		bExtProbes;			// X-Ext-Probes from the handshake
	uint32_t	nMaxTtl;			// CNeighbour::GetMaxTTL()
	uint32_t	tLastQuery;			// CNeighbour::m_tLastQuery, seconds
};
struct Limits { uint32_t nQueryThrottle; uint32_t nMaxResults; };
struct Next { bool bSend; uint32_t nTtl; };

// pLastTtl is null when this search has not queried the ultrapeer.
Next NextQuery(const Ultrapeer& oPeer, const uint32_t* pLastTtl, uint32_t nHits,
	uint32_t tNow, const Limits& oLimits);
}
```

`CManagedSearch` gets one `ExecuteG1Neighbour( CNeighbour*, nAddress, tSecs )` that fills these
structs, calls `NextQuery`, records the TTL and returns the packet. The G1 members become one `G1`
part of `CManagedSearch`, beside the GUESS members (`m_oGuessGUID`, `m_oGuess`, `m_bAllowGuess`).

**Behaviour risks.**

- The throttle runs first, then the TTL rule, and the order decides what is sent. A G1
  neighbour that passes the throttle is still skipped on a repeat query: at its TTL cap or at
  `Gnutella.MaxResults` (`ManagedSearch.cpp:348-353`), or as a known host without
  `X-Ext-Probes` (`ManagedSearch.cpp:362-364`). The result cap does not stop the first query to
  an ultrapeer. A skipped neighbour does not count in `nCount` (`ManagedSearch.cpp:430`).
  `nCount` decides `bSuccess`, which raises `m_nQueryCount` and ends the `SearchManager::OnRun`
  pass (`SearchManager.cpp:175-180`). The search window stops the search when `m_nQueryCount`
  passes its start value plus `Gnutella2.QueryLimit` (`WndSearch.cpp:701`, `878-883`), so a
  change in how often G1 passes succeed changes how long a search runs.
- The TTL is recorded before the send. `m_pG1Nodes` is updated before `ToG1Packet` runs
  (`ManagedSearch.cpp:370-371`), and the neighbour counts in `nCount` whatever `SendQuery`
  returns (`ManagedSearch.cpp:402`, `430`). While `m_bAndG1` is false, `CG1Neighbour::SendQuery`
  refuses the send (`G1Neighbour.cpp:1353`), and the TTL still advances. The new call site must
  record the TTL before `SendQuery`, whatever `SendQuery` returns. The bench cannot show this
  case, so code reading checks it (question 5).
- The TTL is capped twice, by `GetMaxTTL` (`Neighbour.cpp:648-652`) and inside `ToG1Packet`
  (`QuerySearch.cpp:121-122`). Both read `Gnutella1.SearchTTL`.
- The core reads `m_tLastQuery`, and the extraction does not change who writes it. It keeps the
  current test, `tSecs < m_tLastQuery + QueryThrottle` (`ManagedSearch.cpp:314`), unchanged.

**Proof that nothing changed.** First, a g++ test drives `NextQuery` through every branch of
the old code: with and without probes, known and new ultrapeer, at the TTL cap, at the result
cap, and inside the throttle. Next, a bench session with a
trace build, G1 only, beside the old build on the same day. `dump.py` prints each outgoing query
with its TTL. Per search and ultrapeer, the sequence of TTLs and the 120 s spacing must match the
old build.

**Unblocks.** The per-search, per-ultrapeer 120 s throttle. The baseline
(`docs/g1-bench/2026-12-05-baseline.md`) found that a new search can wait up to 120 s, because
the throttle counts the last query from any search. The throttle pull request adds an input to
the core, this search's last send time to each ultrapeer, and changes the call site to supply
it. This extraction also gives `ExecuteG1Guess` a home next to the other G1 step.

**Size and timing.** About 250 lines: 60 moved, 60 of core, 120 of test, and the call site. It
lands before the throttle work.

### 2. `m_bAndG1` set by the G1 step, not by the G2 branch

**What it is.** `m_bAndG1` has one reader. `CG1Neighbour::SendQuery` refuses a query without it
(`G1Neighbour.cpp:1353`). These sites write it:

| Site | Value |
|---|---|
| `QuerySearch.cpp:69`, the constructor | `Gnutella1.EnableToday` at creation |
| `QuerySearch.cpp:878`, `ReadG1Packet` | `TRUE` |
| `QuerySearch.cpp:1036` and `1213`, `ReadG2Packet` | `FALSE`, then `TRUE` in one branch |
| `DownloadWithSearch.cpp:189`, a download search | `Gnutella1.EnableToday` |
| `ManagedSearch.cpp:375`, the G2 neighbour branch | `Gnutella1.EnableToday && m_bAllowG1` |
| `ManagedSearch.cpp:745`, the G2 mesh | the same |

The G2 writes have no G2 effect, because `ToG2Packet` no longer writes the `G1` child
(`QuerySearch.cpp:480` is commented out). For a local search, the field means "G1 was on when
the search was made, or a G2 send happened since while G1 was on".

**Target shape.** The G1 step from rank 1 sets `m_bAndG1` from `Gnutella1.EnableToday && m_bAllowG1`
just before its send, and the writes at `ManagedSearch.cpp:375` and `745` go. The check in
`CG1Neighbour::SendQuery` stays as it is, for every caller.

**Behaviour risks.** The change is neutral except in one case, a search made while G1 was off.
Today the step still runs while the flag is false. It records each ultrapeer's TTL and counts
the pass, but the send is refused before `m_tLastQuery` is written (`Neighbour.cpp:261`). So those
ultrapeers are usually never queried by that search, even after a G2 send sets the flag. After
the change, that search queries G1 ultrapeers once G1 is turned on. The G1 multicast
(`NeighboursWithG1.cpp:227-236`) does not check `m_bAndG1` and is not affected.

**Proof.** The bench runs G1 only, and its searches start with G1 on, so `m_bAndG1` is already
true and no trace can differ. To check the changed case, start with G1 off, open a search and
turn G1 on. The trace must show the search's first query to an ultrapeer in the first `Execute`
pass after that ultrapeer has been connected 15 s (`ManagedSearch.cpp:278-279`). Its
`m_tLastQuery` starts at 0 (`Neighbour.cpp:84`), so the throttle does not hold the query back.

**Size.** About 10 lines. It can be folded into rank 1, but a separate pull request keeps rank 1
free of any behaviour change.

### 3. G2 copies of the three G1 settings that G2 reads

**What moves.**

| Site | Setting | Effect on G2 |
|---|---|---|
| `G2Neighbour.cpp:230` | `Gnutella1.PacketBufferSize` | depth of the G2 TCP output queue |
| `G2Neighbour.cpp:499`, `541`, `561` | `Gnutella1.PingFlood` | G2 ping, relayed ping and relay request limits |
| `G2Packet.cpp:1063` | `Gnutella1.MaximumTTL` | hop limit on G2 UDP hits |
| `Network.cpp:1639` | `Gnutella1.MaximumTTL` | hop limit on routed G2 hits |
| `Neighbour.cpp:566` | `Gnutella1.MaximumTTL` | hop limit on G1 and G2 TCP hits |

At `Neighbour.cpp:566`, the limit also gates `SearchManager.OnQueryHits`, one of the two code
paths that write `m_nHits` (kind 4). Changing a G1 value today changes G2.

**Target shape.** Add `Gnutella2.PacketBufferSize`, `Gnutella2.PingFlood` and
`Gnutella2.MaximumTTL` with the same defaults and ranges (`Settings.cpp:384`, `389`, `391`). The
G2 sites read them. `Neighbour.cpp:566` picks the setting by `pPacket->m_nProtocol`. A
`SmartUpgrade` block at the next free `SMART_VERSION` (63 at 44c1ce2ec, `Settings.cpp:36`,
`1238-1243`) copies the three G1 values into the G2 settings. Shareaza saves every setting with
its value at exit, so an upgraded user keeps the values that G2 used before.

The other option, moving the three settings into the shared `Gnutella` group, needs the same
migration and keeps G1 and G2 tied, which is the coupling to remove.

**Behaviour risks.** A new install gets the current defaults. An older build ignores the three
new registry values (inferred from how `CSettings` loads only the settings that it registers).
The `SmartUpgrade` block runs once per upgrade. An older build resets a newer `SmartVersion` to 1
(`Settings.cpp:872-873`), so after a downgrade, the next upgrade copies the G1 values again.

**Proof.** Code reading (question 5), because a G1-only bench runs no G2 code while nothing is
downloading, and one upgrade check. Set `Gnutella1.PingFlood` to a value other than the default,
and upgrade. `Gnutella2.PingFlood` must then have that value. Turning G2 off does not stop every
G2 send: G2 queries still go to download sources, whatever the G2 setting
(`CManagedSearch::ExecuteSources`).

**Unblocks.** Any G1 work that tunes these three settings. None is planned yet, so this item
of about 40 lines has no deadline (question 4).

### 4. The G1 receive path in `CDatagrams` as one function

**What it is.** `CDatagrams::OnDatagram` (`Datagrams.cpp:1019`) calls the G1 handler first
(`Datagrams.cpp:1023-1048`), then the G2 SGP, eD2k and Kad, DC++ and BitTorrent handlers. Every
network except G2 sends on one raw path with no queue (`Datagrams.cpp:429-456`, IPv6 from `541`).
The G1 seam already exists, because the G1 branch calls `CG1Packet::OnPacket`. GUESS (#202)
changes neither path, and its rate limit is in the GUESS core.

**Target shape, when needed.** Move `Datagrams.cpp:1023-1048` into
`BOOL CDatagrams::OnG1Datagram(...)`, called first. The raw send path serves G1, eD2k and
BitTorrent, so it is not G1's to move. The detection order must stay G1, then SGP.

**Proof.** A bench session with a trace build, which records every G1 datagram in and out
(`G1Packet.cpp:567`, `Datagrams.cpp:450`). UDP pongs and hits must be handled as before.

**Unblocks.** OOB, if it needs a G1 UDP path of its own. Open no pull request for these 40 lines
before then.

### 5. The G1 branch of `CNetwork::SendPush`

**What a G1 leaf reaches.** The G1 and G2 bridges in shared routing are mostly G2 work:

- `RouteQuery` (`NeighboursWithRouting.cpp:135-310`) runs from G1 code only when the neighbour
  is not an ultrapeer above us (`G1Neighbour.cpp:1329-1333`). Every G1 neighbour of a G1 leaf is
  an ultrapeer. The handshake sets `ntHub` (`ShakeNeighbour.cpp:1359`, `1375`, `1436`) and, in
  leaf mode, rejects any other node type (`ShakeNeighbour.cpp:1377-1386`, `1457-1462`).
- `RouteHits` (`Network.cpp:1618-1694`) runs only when `SearchManager.OnQueryHits` finds no
  search of ours (`SearchManager.cpp:400-404`, `G1Packet.cpp:984-990`). Its bridges to other
  networks need G2 on.
- `RoutePacket` (`Network.cpp:1515-1549`) and the G2 branch of `CG1Neighbour::OnPush`
  (`G1Neighbour.cpp:1234-1244`) relay pushes for other hosts.

The exception is `CNetwork::SendPush` (`Network.cpp:1554-1613`). A download from a firewalled
source calls it (`DownloadSource.cpp:969`). When the route leads to a G1 neighbour, its G1 branch
(`Network.cpp:1573-1584`) builds the G1 push.

**Target shape.** Move `Network.cpp:1575-1583` into
`CG1Neighbour::SendPush( const Hashes::Guid&, DWORD nIndex )`, beside `SendG2Push`. Leave the
other bridges where they are.

**Proof and timing.** Code reading (question 5), because the bench has no firewalled-source
download. Nothing planned needs these 30 lines. They belong before any change to G1 push.

### 6. Delete four unread G1 fields of `CQuerySearch`

**What moves.** `m_bDynamic`, `m_bPartial`, `m_bNoProxy` and `m_bExtQuery` (`QuerySearch.h:79`,
`83-85`). `ReadG1Packet` writes them (`QuerySearch.cpp:818`, `996`, `1000`, `1004`), and the
constructor initialises them (`QuerySearch.cpp:74`, `78-80`). No code in the repository reads
them. `CQuerySearch::Serialize` (`QuerySearch.cpp:1994-2079`) does not save them, and the copy
constructor and `operator=` are declared and never defined (`QuerySearch.h:196-197`). `m_bOOB`
and `m_bOOBv3` (`QuerySearch.h:81-82`) are unread too, and they stay for the OOB design. A leaf
that answers an OOB query from its ultrapeer reads both flags. Question 3 asks whether to delete
all six instead.

**Target shape.** Delete the four fields and their assignments. Keep the branches that recognise
the GGEP items (`QuerySearch.cpp:994-1005`), so that the "unknown GGEP" log line (`1011`) still
names only unknown items. The `XQ` receiver item from the baseline reads the item's payload, not
`m_bExtQuery`. The `G1_QF_*` flag constants stay, because `ToG1Packet` uses them. Nothing changes
at run time.

**Proof.** The build passes, and `git grep -w` finds no use of the four names. The bench is not
needed. The item removes about 15 lines, has no deadline and blocks nothing.

## Not ranked

- **The G1 and G2 handshake split in `ShakeNeighbour`.** The G1 headers that Shareaza sends are
  one block already (`ShakeNeighbour.cpp:419-439`), and each header that it reads is one
  `else if` in `OnHeaderLine` (`ShakeNeighbour.cpp:712-930`). The protocol choice tries G2 first
  (`ShakeNeighbour.cpp:1034-1047`) and must keep that order.
- **The route caches, the QRP master table and the single `HostCache.dat`.** Push routing needs
  one GUID table across networks. The QRP leaf tables matter only when Shareaza is also a G2 hub.
  A split of any of the three changes routing, the table that G1 ultrapeers see, or the file
  format for every network.

## What GUESS added

GUESS (#201, #202) added these couplings:

- **`SearchManager` holds G1 state.** `m_oGuessHosts`, `m_oGuessHits` and
  `m_pGuessHitSection` (`SearchManager.h:56-58`), with the `OnGuess*` and `CheckGuessHit`
  methods. The state is in G1 core types, so it can move as one unit.
- **`CManagedSearch` has more G1 members.** `m_oGuessGUID`, `m_oGuess` and `m_bAllowGuess`, and
  `ExecuteG1Guess` after `ExecuteNeighbours` (`ManagedSearch.cpp:210-220`). Rank 1 gathers them
  with `m_tLastG1` and `m_pG1Nodes` into the G1 part of `CManagedSearch`.
- **Smaller additions.** `CNeighbour::m_nGuessVersion` (`Neighbour.h:100`), beside
  `m_bExtProbes`. `CheckGuessHit` gates the G1 UDP hit path (`G1Packet.cpp:923-939`), and
  `ToG1GuessPacket` shares `BuildG1Packet` with `ToG1Packet` (`QuerySearch.cpp:106-119`).

GUESS added no G1 setting that G2 reads and did not change `CDatagrams`. It sends on the
raw path, and it writes neither `m_tLastQuery` nor `QueryRoute`.

## Questions for the owner

Each question asked for a choice and named a default. On 2026-12-18 the owner chose every default,
and the plan follows them.

1. **Rank 2's changed case.** After rank 2, a search made while G1 was off queries G1 ultrapeers
   once G1 is turned on. Today that search usually never queries them. Is the new behaviour
   intended? If no, rank 2 is dropped and the G2 branch keeps its writes. Default: yes.
2. **The `NeighboursWithConnect` rules that tie G1 to G2.** Keep or change each one; a change
   gets its own design. A change cannot be neutral, and only a session that runs G1 and G2
   together can check it.
   - **The connect wait.** With G2 enabled, new G1, eD2k and DC++ connects wait 4 to 8 s after
     connecting starts (`NeighboursWithConnect.cpp:1197-1202`, `Network.cpp:394-412`). With
     `Connection.RequireForTransfers` off, there is no wait. The wait is a `return`, so it also
     holds back G2, which the loop reaches after G1. Default: keep.
   - **A manual connect turns its network on.** `ConnectTo` writes
     `Settings.<network>.EnableToday` when the request is not automatic
     (`NeighboursWithConnect.cpp:130-163`). Default: keep.
   - **Bootstraps.** `ExecuteBootstraps` runs the combined G1 and G2 list only when both are on
     (`DiscoveryServices.cpp:1162-1167`). Default: keep.
3. **The scope of the field deletion.** Delete four fields now as cleanup and leave `m_bOOB` and
   `m_bOOBv3` to the OOB design, delete all six now, or leave all six to OOB? Default: four now.
4. **The settings of rank 3.** Add the G2 copies now, or with the first G1 change that tunes one
   of the three? Is `Gnutella2.MaximumTTL` an acceptable name for the G2 copy? Default: with the
   first G1 change, and yes to the name, which matches the G1 setting.
5. **Code reading as proof.** The G1-only bench cannot exercise rank 1's refused send, rank 3 or
   rank 5. Is code reading enough proof for these items, with the upgrade check for rank 3?
   Default: yes.

## Appendix: condensed tables

The rows come from the four passes, condensed. Rows that the ranked list already cites are not
repeated. In the `Checked` column, "read" means that the lines were opened for this document at
954a77904. "grep" means that the row comes from a pass and was not reread, so its line numbers
may be off by a few lines.

### A. Rows that a G1 leaf reaches

| file:line | Kind | What | Checked |
|---|---|---|---|
| `NeighboursWithG1.cpp:227-236` | 1 | G1 multicast query through `Datagrams.Send` | read |
| `Datagrams.cpp:218-222` | 2 | G1 multicast join on `Gnutella1.EnableToday` | read |
| `NeighboursWithRouting.cpp:61-97` | 2 | G1 ping relay (`G1Neighbour.cpp:445`) through `Broadcast`, gated by `Gnutella1.EnableGGEP`. `CG2Neighbour::Send` drops G1 packets (`G2Neighbour.cpp:223`) | read |
| `G1Neighbour.cpp:1218`, `1305` | 4 | `OnPush` reads `NodeRoute`, `OnQuery` writes `QueryRoute` | read |
| `HostCache.cpp:1912-1916` | 2 | `Gnutella.ConnectThrottle` for G1 and G2 | read |
| `HostCache.cpp:47-61` | 4 | two `PROTOCOL_G1` lists, `Gnutella1` and `G1DNA` | read |
| `NeighboursWithConnect.cpp:1314-1319` | 3 | G1 discovery on an empty cache | read |
| `QuerySearch.cpp:787-801`, `PongCache.cpp:195-201` | 1 | `ReadG1Packet` has a branch for a G2 packet. A shared file builds the G1 pong | grep |
| `QuerySearch.cpp:197-210`, `307-316`, `QueryHit.cpp:1302-1303` | 5 | G1 query and hit code reads and writes eD2k and BitTorrent hashes | grep |
| `LocalSearch.cpp:113-126`, `359-371`, `940-941` | 3 | per-network hit checks, eD2k and BitTorrent URNs in G1 hits, G1 hit TTL | grep |
| `UploadTransferHTTP.cpp:254-364`, `1100-1117`, `1713-1719` | 3 | G1 headers on uploads, HTTP browse writes G1 hits | grep |
| `DownloadSource.cpp:92-127`, `585-624` | 3 | G1 and G2 sources from hits, gated by network | grep |
| `DiscoveryServices.cpp:1723-1777`, `1946-1960`, `2280-2297` | 3 | web cache code defaults to G1, G1 ping from shared discovery | grep |
| `QueryHashTable.cpp:343-347`, `523-542`, `615-635` | 3 | G1 QRP wire format in the shared table | grep |
| `G1Packet.cpp:972-973`, `Packet.cpp:469-471`, `486-488` | trace | G1 trace hooks, built only with `SHAREAZA_G1_TRACE` | grep |

### B. Rows that need G2 on, or G2 code

| file:line | Kind | What | Checked |
|---|---|---|---|
| `NeighboursWithRouting.cpp:170-238` | 1 | the G1 branch of `RouteQuery` builds G1 packets | read |
| `G2Neighbour.cpp:426-436`, `DiscoveryServices.cpp:1122-1133` | 1 | G2 dispatch uses `OnCommonHit` and `OnCommonQueryHash`. Shared discovery builds a G2 discovery packet | read, grep |
| `QuerySearch.cpp:1211-1217`, `479` | 5 | `ReadG2Packet` writes `m_bAndG1` and `m_bFirewall`, and `ToG2Packet` reads `m_bFirewall` | read, grep |
| `ManagedSearch.cpp:627-880`, `SearchManager.cpp:192-372`, `ShakeNeighbour.cpp:569-576`, `967-984` | 4 | the G2 mesh, the G2 code in `SearchManager` and the shared handshake use `HostCache.Gnutella2` | grep |
| `NeighboursWithConnect.cpp:947`, `Datagrams.cpp:276-299`, `858`, `1645` | 2 | the leaf total sums G1 and G2 `NumLeafs`. `Gnutella2.Udp*` size the SGP pools, which G1 does not use | grep |

### C. Commands that regenerate the counts

Run from the repository root at 44c1ce2ec:

```bash
c() { git grep -n "$@" | wc -l; }
c 'Settings\.Gnutella1\.' -- 'shareaza/*.cpp'                                       # 191
git grep -l 'Settings\.Gnutella1\.' -- 'shareaza/*.cpp' | wc -l                     # 37
c 'Settings\.Gnutella1\.' -- 'shareaza/G1*.cpp' shareaza/NeighboursWithG1.cpp       # 35
git grep -l 'Settings\.Gnutella1\.' -- 'shareaza/G1*.cpp' shareaza/NeighboursWithG1.cpp | wc -l  # 4
c 'Settings\.Gnutella1\.' -- 'shareaza/G2*.cpp' shareaza/NeighboursWithG2.cpp       # 5
c 'Settings\.Gnutella\.' -- 'shareaza/*.cpp' ':!shareaza/Settings.cpp'              # 38
x=( ':!shareaza/G2*.cpp' ':!shareaza/NeighboursWithG2.cpp' ':!shareaza/Settings.cpp' )
c 'Settings\.Gnutella2\.' -- 'shareaza/*.cpp' "${x[@]}"                              # 139
git grep -l 'Settings\.Gnutella2\.' -- 'shareaza/*.cpp' "${x[@]}" | wc -l           # 28
git grep -c -E 'PROTOCOL_G1\b|CG1Packet|CG1Neighbour' -- 'shareaza/*.cpp' \
	':!shareaza/G1*.cpp' ':!shareaza/NeighboursWithG1.cpp' |
	awk -F: '{ s += $2; f++ } END { print s, f }'                                    # 268 41
git grep -n -w -E 'm_bDynamic|m_bOOB|m_bOOBv3|m_bPartial|m_bNoProxy|m_bExtQuery' -- shareaza
```

The last command lists only declarations, initialisers and writes in `QuerySearch.h` and
`QuerySearch.cpp`.
