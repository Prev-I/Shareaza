# Client-side GUESS for the G1 leaf: design

Date: 2026-12-06. Base: `main` at 364be3f0e. Reference: gtk-gnutella `ca5dba024`,
paths under `src/core/` unless noted. gtk-gnutella is GPL-2.0-or-later. It is studied only, and
no code is copied.

## Goal

A Shareaza G1 leaf also queries ultrapeers directly over UDP (GUESS 0.2) while a search runs.
The 2026-12-05 baseline (`docs/g1-bench/2026-12-05-baseline.md`) found that gtk-gnutella's
GUESS phase about doubles its results on popular queries. Shareaza has no GUESS. Its only G1
UDP query goes to the LAN multicast group (`NeighboursWithG1.cpp:227-236`).

## Non-goals

- The server side, and advertising GUESS (`X-Guess` in our handshake, `GUE` in our pongs).
- GUESS while Shareaza is a G1 ultrapeer, and GUESS for download source searches.
- OOB replies, deflated UDP hits (`Z`), IPv6, and G2 hosts.
- gtk-gnutella's adaptive alpha, its loose mode after 100 acks, "maximize bandwidth", and its
  75-host link cache.
- Persisting GUESS hosts or keys across restarts.

## Owner decisions

These are fixed.

1. The first increment is client-only GUESS 0.2 for a leaf, with no server side and no `X-Guess`
   advertising.
2. The GUESS phase starts 30 s, a setting, after `CManagedSearch::Start` adds the search to
   `SearchManager`. It does not wait for the TCP query, which `Gnutella1.QueryThrottle` can hold
   back for up to 120 s.
3. A new MFC-free core module, tested with g++, holds the GUESS rules. `CManagedSearch` drives it
   with a thin step and does all I/O.
4. The UDP hit TTL check in `CG1Packet::OnCommonHit` (`G1Packet.cpp:849-854`) is relaxed only for
   GUESS GUIDs. For a GUESS GUID the TTL decides nothing, and the hit must come from an IP that
   the phase queried (rule 1).
5. The result cap counts results from all networks. The count is `CManagedSearch::m_nHits`,
   which the search window sets to its filtered hit count over every network
   (`WndSearch.cpp:761`) and `SearchManager::OnQueryHits` raises by one per matched hit
   (`SearchManager.cpp:361-365`). G1 requeries stop at `Gnutella.MaxResults` with it
   (`ManagedSearch.cpp:328`), and GUESS stops at the same 150. The count is absolute and
   includes results the window kept from earlier searches, while the window's pause limit is its
   G1 and G2 count at search start plus 150 (`WndSearch.cpp:478`, `698`, `850-855`). So in a
   window already holding 150 results, GUESS ends with `ResultCap` at its first step, as G1
   requeries do. A paused search runs no step, and "Search More" (`WndSearch.cpp:463-494`) ends
   the phase rather than resuming it.
6. When GUESS is finished, a separate coupling-map step follows. It is not part of this design.

## Protocol behaviour

Shareaza runs this exchange with each ultrapeer it queries:

1. **Key ping.** A UDP ping with TTL 1, hops 0, a fresh random GUID that no other datagram uses,
   and an empty GGEP `QK`, without `SCP`. gtk-gnutella's own key pings get a random GUID
   (`guess.c:2839`, `pcache.c:293-296`) and bypass its routing table (`nodes.c:9435-9449`).
2. **Key pong.** The pong echoes the ping's GUID and carries a `QK` token bound to the IP:port
   that the ultrapeer saw, 4 bytes in gtk-gnutella (`lib/sectoken.h:43`); Shareaza accepts 4 to
   16. Only an ultrapeer with GUESS on adds `QK` (`pcache.c:646`, `785`). gtk-gnutella answers at
   most one UDP ping per source IP per 60 s (`pcache.c:1154`, `1199-1200`, `2317-2321`).
3. **Keyed query.** A normal query with TTL 1, the search's GUESS GUID, `QK` with the token, and
   `SCP` with one byte `0x00` (leaf). It has no OOB flag, no `SO` item and no `Z`.
4. **Ack pong.** On a good key the ultrapeer replies with the query's GUID, hops 1 and TTL 1
   (`pcache.c:1087-1089`), `GUE`, and the address of another GUESS ultrapeer or its own. Its
   `IPP`, sent because the query had `SCP`, lists the ultrapeer's connected ultrapeers
   (`node_fill_ultra`, `pcache.c:563-568`), not GUESS hosts.
5. **Bad key.** The ultrapeer drops a keyless query. On a bad key it sends the ack pong with a
   fresh `QK` and an `IPP` of GUESS hosts (`pcache.c:1047-1051`, `555-565`), and forgets the GUID,
   so a retry with the same GUID passes (`search.c:8723-8735`). Shareaza retries once.
6. **Hits.** The ultrapeer passes the query to its leaves with TTL 0 and hops 1
   (`search.c:8750-8786`). Hits come back over UDP to the query's source (`routing.c:2873-2877`),
   through the NAT mapping that our query opened. gtk-gnutella leaves set the hit TTL to query
   hops plus 5 (`qhit.c:396-397`), so a hit should arrive with TTL 5 and hops 2. OOB hits would
   come from leaves with no NAT mapping toward us, so the OOB flag stays off.

### Limits

| Limit | Value | Source |
|---|---|---|
| RPCs in flight per phase (alpha) | 5, at most 2 to IPs that never replied | `guess.c:166`; the 2 is new |
| RPC timeout | 35 s | `guess.c:163` |
| IP back-off | after n consecutive timeouts, wait 5 × 2^n s | `guess.c:1365-1377` |
| IP skipped | at 5 consecutive timeouts, until 1 h after the last one | `guess.c:170-171`, `1320`, `1452` |
| Key pings | 1 per IP per 60 s, at most 32 pending, process-wide | `guess.c:152`; gtk-gnutella counts per host (`guess.c:2804`), so per IP and the 32 are new |
| Not-GUESS mark | 300 s after a key-ping reply without `QK` | `guess.c:154` |
| Key lifetime | 86000 s | `guess.c:150` |
| Known GUESS hosts | 1024, at most 512 of them hints | `guess.c:148`; the quota is new |
| Result cap | `Gnutella.MaxResults`, 150, all networks | `Settings.cpp:367` |
| Start delay | 30 s after the search starts | owner |
| IPs queried per phase | 100; key pings do not count | new |
| Phase duration | 10 min | new |
| IPs tried per /24 per phase | 2 | new |
| `IPP` entries read per pong | 20 | new |
| GUESS datagrams | 5 per second, process-wide | new |
| No-reply stop | 10 timeouts in a row; any reply resets the count | new |
| Hit linger | 300 s after the last query to that IP | new |
| Hit budget | 50 hit datagrams per queried IP per phase | new |

gtk-gnutella stops only at the result cap or 50000 acks (`guess.c:162`), but queried about 28
ultrapeers per query in the baseline, so a cap of 100 cuts nothing. The rate stays below its
1536 B/s hint (`src/if/gnet_props.ag:4907-4917`).

## Data shapes and ownership

### Core types

The core is `shareaza/G1Guess.h`, namespace `G1Guess`: header-only, C++14, free of MFC, like
`shareaza/ReceiveBudget.h`. It includes `shareaza/ReservedAddresses.h`. It knows nothing of
packets, settings or locks, and it holds each GUID as 16 opaque bytes. Times are `uint64_t`
milliseconds from `GetTickCount64()`.

```cpp
using TimeMs = uint64_t;
struct Endpoint { uint32_t ip; uint16_t port; };	// ip as IN_ADDR::s_addr, port in host order
struct Correlator { uint8_t bytes[ 16 ]; };			// a message GUID

struct Hooks {
	bool	(*IsAllowed)(Endpoint oTo);				// private, link-local, own and denied addresses
	void	(*NewGuid)(Correlator* pOut);			// Network.CreateID
};

class QueryKey;										// 4 to 16 bytes; only ParseQK creates one

struct PongItem {									// one GGEP item's raw payload
	bool			bPresent = false;					// an empty item is present with no bytes
	const uint8_t*	pData = nullptr;
	size_t			nLength = 0;
};

struct PongItems {
	Endpoint		oNamed;
	PongItem		oQK, oGUE, oIPP;
};

struct Pong {
	bool		bHasKey = false;
	QueryKey	oKey;
	uint8_t		nVersion = 0;						// GUE byte; 0 when absent or 0
	Endpoint	pNamed[ 21 ];						// oNamed, then at most 20 IPP entries
	size_t		nNamed = 0;
};

bool ParsePong(const PongItems& oItems, Pong* pOut);	// false: discard the whole pong

enum class Source { Hint, Proven };

struct HostEntry {
	Source		nSource = Source::Hint;
	uint8_t		nVersion = 0;
	bool		bHasKey = false;
	QueryKey	oKey;
	TimeMs		tKey = 0;
	TimeMs		tSeen = 0;
};

struct IpState {										// private to HostTable
	TimeMs		tKeyAllowed = 0;					// the next key ping is due at this time
	uint32_t	nTimeouts = 0;						// consecutive
	TimeMs		tLastTimeout = 0;
	TimeMs		tNotGuessUntil = 0;
	bool		bReplied = false;					// any matched reply, ever
};

enum class PhaseState { Idle, Waiting, Running, Finished };
enum class EndReason { None, ResultCap, NoHosts, HostCap, TimeCap, NoReplies };
enum class KeyPingOutcome { Pending, Keyed, NotGuess, Expired };
enum class HitVerdict { NotGuess, Accept, Reject };
```

Three classes hold the state:

- `HostTable` holds a `std::map< Endpoint, HostEntry >` of at most 1024 entries, a
  `std::map< uint32_t, IpState >`, the key pings (GUID, destination, send time, outcome) and the
  send times for the rate. It alone expires key pings and counts their timeouts against the IP.
- `Phase` holds one search's run: the state, the start time, its GUESS GUID, `m_pTried` (IP to
  retry and bad-key counts), `m_pPending` (at most alpha RPCs, a key ping held by its
  `Correlator`) and the counters.
- `HitBinding` holds, for each active GUESS GUID, the IPs queried with the last query time and
  the remaining hit budget. An entry expires 300 s after its last query.

An `IpState` outlives its endpoints until its last key ping is 60 s old and its not-GUESS mark
has passed, so the table stays bounded by the endpoints plus the IPs key-pinged in the last
300 s. The trade-off: an IP that leaves and comes back forgets its back-off and skip, but never
its 60 s key-ping interval.

A phase picks hosts from `HostTable` directly and keeps no pool, so hosts learned during a run
join it and an evicted host drops out. RPCs are matched by IP, because a reply may come from
another port (`guess.c:302-323`), so one IP has one RPC in flight per phase.

### Who owns what

| State | Owner | Guarded by |
|---|---|---|
| Hosts, keys, per-IP state, key pings, send times | one `HostTable`, a member of `CSearchManager` | `SearchManager.m_pSection` |
| Tried IPs, pending RPCs, phase state | one `Phase` per `CManagedSearch` | `SearchManager.m_pSection` |
| Query times and hit budgets per GUESS GUID | one `HitBinding`, a member of `CSearchManager` | its own `m_pGuessHitSection` |
| GUESS GUID | `CManagedSearch::m_oGuessGUID`, set in the constructor, never changed | immutable |
| Result count | `CManagedSearch::m_nHits` (existing), passed to `Step` | existing |

The UI thread reads the immutable GUESS GUID without a lock, as it reads the search GUID. Lock
order is Network, then SearchManager, then host cache, Security or `m_pGuessHitSection` (`OnRun`
runs under `Network.m_pSection`, `Network.cpp:1301`). The entry points that change hosts or
phases take `SearchManager.m_pSection` with `Lock( 100 )`, as `OnQueryHits` does.

`m_pGuessHitSection` is a leaf: nothing is locked under it, so no order inverts. Each holder
makes one `HitBinding` call and nothing else, and `Datagrams.Send` is never called under it. Its
two writers both hold `SearchManager.m_pSection`: after `Phase::OnSent` records a sent query,
the caller calls `HitBinding::OnQuery`, and `CSearchManager::Remove` calls `Forget` for a search
that leaves the list. `CheckGuessHit` reads it and spends the budget under `m_pGuessHitSection`
alone. UDP receive and `SearchManager.OnRun` both run on the network thread under
`Network.m_pSection` (`Network.cpp:1300-1301`), so the only holder on another thread is `Remove`
on the UI thread. The phase never reads `HitBinding`, so the two cannot disagree.

GUESS state is not persisted. A key is bound to our external IP:port, which behind a NAT usually
changes across a restart. A flag in `HostCache.dat` would need `HOSTCACHE_SER_VERSION` 22, which
an older build would misread, because `CHostCache::Serialize` has no upper version bound
(`HostCache.cpp:196-197`).

## Core API

### Shape A: events in, one action out

```cpp
struct Limits { /* the values of the Limits table; HostTable owns them, Phase reads them there */ };

struct Action {
	enum class Kind { None, KeyPing, Query, Finished };
	Kind		nKind = Kind::None;
	Endpoint	oTo = {};
	Correlator	oGuid = {};							// KeyPing: its fresh GUID
	QueryKey	oKey;								// Query
	EndReason	nReason = EndReason::None;			// Finished
};

struct StepInput {
	uint32_t		nResults;						// m_nHits
	uint32_t		nResultCap;						// Gnutella.MaxResults
	const uint32_t*	pSkipIPs;						// IPs of connected G1 neighbours
	size_t			nSkipIPs;
};

class HostTable {
public:
	HostTable(Hooks oHooks, size_t nCapacity = 1024, const Limits& oLimits = Limits());
	void	OnGuessHost(Endpoint oHost, uint8_t nVersion, TimeMs tNow);	// handshake, hops-0 TCP pong
	void	OnGuessHint(Endpoint oHost, TimeMs tNow);					// any other TCP pong
	bool	OnKeyPong(const Correlator& oGuid, uint32_t nFromIP, const Pong& oPong, TimeMs tNow);
	KeyPingOutcome TakeKeyPing(const Correlator& oGuid, TimeMs tNow);	// Pending keeps it
	void	CancelKeyPing(const Correlator& oGuid);						// no timeout counted
	size_t	GetProvenCount() const;
	size_t	GetHintCount() const;
	size_t	GetIpCount() const;
	size_t	PendingKeyPings(TimeMs tNow);
	std::vector< Candidate > Rank(TimeMs tNow);					// read only
	// The methods that record RPCs, replies and timeouts are private, for Phase alone.
};

class HitBinding {
public:
	explicit HitBinding(const Limits& oLimits = Limits());		// keeps the linger and hit budget
	void	OnQuery(const Correlator& oGuessGuid, uint32_t nIP, TimeMs tNow);	// budget set once
	HitVerdict OnHit(const Correlator& oGuid, uint32_t nFromIP, TimeMs tNow);	// spends budget
	void	Forget(const Correlator& oGuessGuid);						// then NotGuess
};

class Phase {
public:
	void	Start(TimeMs tStartDelay, const Correlator& oGuessGuid, TimeMs tNow);	// Idle only
	Action	Step(HostTable& oHosts, const StepInput& oIn, TimeMs tNow);
	void	OnSent(HostTable& oHosts, const Action& oAction, TimeMs tNow);
	void	OnSendFailed(HostTable& oHosts, const Action& oAction, TimeMs tNow);
	void	OnPong(HostTable& oHosts, uint32_t nFromIP, const Pong& oPong, TimeMs tNow);
	void	End(HostTable& oHosts);						// "Search More", and Remove
	PhaseState GetState() const;
	bool	HasPending() const;							// RPCs in flight, also after Finished
};
```

`HostTable` keeps time for key pings itself. On every call that carries a time it marks each
pending key ping older than 35 s as expired and counts its IP timeout once. Only pending key
pings count toward the 32, so a key ping that is answered or expired frees its slot at once,
even when its phase never steps again, as when its search is paused. A settled record waits for
`TakeKeyPing` or `CancelKeyPing`, and is erased after 120 s. `TakeKeyPing` on a GUID it no
longer holds returns `Expired` and counts no IP timeout.

`Step` returns at most one action and records no RPC. First it settles the pending RPCs. For a
key ping it calls `TakeKeyPing`: `Keyed` and `NotGuess` free the slot as replies, `Expired` as a
timeout, and `Pending` keeps it. It expires its own queries at 35 s and reports each timeout to
`HostTable`. Each RPC counts once: `HostTable` counts the IP timeout, and the phase's no-reply
count gains one per timeout and returns to 0 on any reply. An IP whose RPC timed out is not tried
again in that phase.

Then `Step` checks the end conditions, and waits while alpha RPCs are in flight or the rate is
spent. It takes the best eligible host: proven with a usable key, then proven without one, then
hints, newest first. A host with a usable key gets a `Query`. Any other host gets a `KeyPing`, if
its IP's 60 s interval has passed and fewer than 32 key pings are pending. If 4 draws from
`NewGuid` give no unique GUID, the key ping waits a step. The destination filter runs on the
action just before `Step` returns it, and a host that fails leaves `HostTable`.

An end condition returns `Finished` once. On `HostCap` and `TimeCap` the pending RPCs drain:
replies and timeouts still count, and nothing new is sent. On `ResultCap`, `NoReplies` and `End`
the phase drops them and cancels its key pings, so a dropped RPC counts no timeout. After
`Finished`, `ExecuteG1Guess` keeps calling `Step`, which returns `None`, until `HasPending()` is false.
Hits stay bound for the linger after `Finished` while the search stays in `SearchManager`'s list.
`Remove` forgets the GUESS GUID, and later hits with it take the `NotGuess` path. That is
intended: a search that has left the list takes no GUESS results.

The caller sends the action at once under the same lock, then calls exactly one of two methods.
`OnSent` records the RPC: a key ping in `HostTable` under `oAction.oGuid`, or a query and a
tried IP in the phase. For a query the caller then takes `m_pGuessHitSection` and calls
`HitBinding::OnQuery`. A retry to the same IP refreshes its query time and keeps its budget. `OnSendFailed` records only the datagram for the rate, and the phase does
not try that endpoint again.

`HostTable::OnKeyPong` takes a key pong and `Phase::OnPong` a pong with the search's GUESS GUID,
each under rules 4 and 11. A query reply without a key is an ack. One with a key is a bad-key
reply: the key is stored and the host retried once, and a second bad key from that IP drops it
from the phase. Either reply proves the host, and its named endpoints enter `HostTable` as hints.

### Shape B, rejected

Free functions over a plain `PhaseData` (`ShouldStart`, `PickNext`, `CheckEnd`) would leave the
untested MFC caller to change the pending list and counters in the right order. Shape A keeps one
owner per piece of state and lets tests assert on whole runs of actions, which are what the
network sees.

## Touch points in Shareaza

| Where | Change |
|---|---|
| `shareaza/G1Guess.h` (new) | The core. |
| `G1Packet.h:250-252` | Delete `QUERY_KEY_LIFETIME`, `MIN_QK_SIZE_IN_BYTES` and `MAX_QK_SIZE_IN_BYTES`, which nothing uses. Reuse the names `GUE` (275), `QK` (281), `SCP` (299) and `IPP` (301). |
| `ShakeNeighbour.cpp:884-887` | Beside `X-Ext-Probes`, parse `X-Guess: <major>.<minor>` into a new `CNeighbour::m_nGuessVersion` (declare at `Neighbour.h:99`, initialise at `Neighbour.cpp:80`, copy at `Neighbour.cpp:133`). |
| `ShakeNeighbour.cpp:1582` | When a G1 connection succeeds with `m_nGuessVersion` set, call `SearchManager.OnGuessHost`. |
| `G1Neighbour.cpp:668-708`, `752-759`, `765-768` | Read `GUE` in the TCP pong. In the branch for a hops-0 pong naming the neighbour itself (`752-759`), call `SearchManager.OnGuessHost`. In the other branch (`765-768`), call `SearchManager.OnGuessHint`. |
| `G1Packet.cpp:688` | Before the named-address check, while `EnableGuess` and `EnableGGEP` are on, call a new `CG1Packet::OnGuessPong`. It decodes the GGEP block, fills `PongItems` and calls `SearchManager.OnGuessPong`. GUESS discards a pong whose block fails to decode. `OnPong` then continues unchanged. |
| `G1Packet.cpp:849-854` | While `EnableGuess` is on, call `SearchManager.CheckGuessHit( m_oGUID, pHost->sin_addr )` before the other checks. `Reject` drops the hit, `Accept` sets a local `bGuessHit`, passed to `G1UdpIntake::AcceptUdpHit`, and skips the TTL check, `NotGuess` keeps the other checks. |
| `G1Packet.cpp:880-884` | Call `Network.RouteHits` only when `bGuessHit` is false. |
| `G1Packet.cpp`, beside `OnPing` | New `static CG1Packet* NewGuessKeyPing(const Hashes::Guid& oGUID)`. |
| `QuerySearch.h:121`, `QuerySearch.cpp:105-300` | New `ToG1GuessPacket(const Hashes::Guid& oGUID, const G1Guess::QueryKey& oKey) const`, sharing the body of `ToG1Packet` through a private helper. It sets GUID `oGUID` and TTL 1, forces `bOOB` off (line 112), and writes `QK` and `SCP` at the `QK` TODO (line 214). |
| `ManagedSearch.h:50-53` | `IsEqualGUID` also matches `m_oGuessGUID`, so `SearchManager::Find` (`SearchManager.cpp:95`), `OnQueryHits`, the trace and `CSearchWnd::OnQueryHits` (`WndSearch.cpp:830`) route GUESS hits unchanged. A new `IsGuessGUID` matches only `m_oGuessGUID`. |
| `ManagedSearch.h`, `ManagedSearch.cpp:56` | New members `Hashes::Guid m_oGuessGUID`, `G1Guess::Phase m_oGuess` and `BOOL m_bAllowGuess` (default `TRUE`, not serialized). The constructor calls `Network.CreateID( m_oGuessGUID )`. New `EndGuess()` calls `m_oGuess.End` under `SearchManager.m_pSection`, taken with a lock that waits without a timeout, so "Search More" always ends the phase. |
| `ManagedSearch.cpp:146` | In `Start`, when `SearchManager.Add` succeeds, call `m_oGuess.Start`. |
| `ManagedSearch.cpp:197` | `Execute` calls a new `ExecuteG1Guess` after `ExecuteNeighbours`, gated on `Gnutella1.EnableToday`, `EnableGuess`, `EnableGGEP`, `m_bAllowG1`, `m_bAllowGuess`, `Neighbours.IsG1Leaf()`, `! Neighbours.IsG1Ultrapeer()` and `Network.IsListening()`. It runs `Step`, sends the action with `Datagrams.Send`, and reports the result. |
| `WndSearch.cpp:474` | "Search More" calls `EndGuess()` before `SetActive( TRUE )`. The window already holds its matches lock when it takes `SearchManager.m_pSection`, as at `666` and `695-696`. |
| `DownloadWithSearch.cpp:178` | Set `m_bAllowGuess = FALSE` on the new download search. |
| `SearchManager.h`, `SearchManager.cpp` | New members `G1Guess::HostTable m_oGuessHosts` and its two hooks, `G1Guess::HitBinding m_oGuessHits` and `CCriticalSection m_pGuessHitSection`. New methods `OnGuessHost`, `OnGuessHint`, `OnGuessPong` and `CheckGuessHit`, and the host-count log line. `Remove` ends the phase and forgets the GUESS GUID before it releases the search (`SearchManager.cpp:87`). |
| `Settings.h:380`, `Settings.cpp:374-375` | In the alphabetical `Add` list, `Gnutella1.EnableGuess` (bool, false until PR 5) after `EnableGGEP`, and after `EnableOOB`: `Gnutella1.GuessStartDelay` (30 s, 10 to 600). |
| G1 trace | No change. It records all GUESS traffic, dropped hits included (`Datagrams.cpp:450`, `G1Packet.cpp:544`). |

`OnGuessPong` drops the pong when `ParsePong` returns false. It passes a pong whose GUID matches
a key ping to `HostTable::OnKeyPong`, and otherwise one whose GUID a listed search's
`IsGuessGUID` matches to that `Phase::OnPong`. `CheckGuessHit` returns `HitBinding::OnHit`.

**Which searches get GUESS.** Only the download-search site (`DownloadWithSearch.cpp:178`)
clears `m_bAllowGuess`. The other creation sites are `WndSearch.cpp:539`, `950`,
`CtrlSearchPanel.cpp:313` and `WndSearch.cpp:110`, which `CtrlHomeSearch.cpp:314`,
`DlgURLAction.cpp:343` (the bench's magnets), `QuerySearch.cpp:2063`, `WndMain.cpp:1785` and
`WndBaseMatch.cpp:479` reach.

**GUIDs.** The GUESS GUID differs from the TCP GUID, because an ultrapeer that saw the TCP query
would drop a GUESS query with the same GUID as a duplicate, without an ack
(`routing.c:2231-2232`). `Phase::Start` begins only from `Idle`, so no GUESS GUID serves two
phases. GUESS never enters a GUID in `Network.QueryRoute`.

**Execute.** A GUESS send does not count toward `Execute`'s `bSuccess`, which raises
`m_nQueryCount` (`ManagedSearch.cpp:232`) for the window's maximum-duration stop
(`WndSearch.cpp:877-882`) and ends `OnRun`'s pass (`SearchManager.cpp:142-147`).

## Trust and etiquette rules

"Core" rules have a g++ test. "Code" rules are checked in review and the live session. Every rule
holds for a user with a reachable UDP port as for a firewalled one. The gate is
`Network.IsListening()` and leaf mode.

1. **Hit binding.** GUESS accepts a UDP hit that carries a GUESS GUID, at any TTL, only when the
   phase queried its source IP in the last 300 s and that IP has used fewer than 50 hit datagrams
   in the phase. A search that leaves `SearchManager`'s list has its GUESS GUID forgotten, and a
   later hit with that GUID, like a hit with any other GUID, goes through the other checks of
   `CG1Packet::OnCommonHit`. Core and code.
2. **Never routed.** A hit accepted through rule 1 never reaches `Network.RouteHits`. The verdict
   travels with the hit to the routing call, so a search that stops in between cannot change it.
   Code.
3. **Hit lock.** `CheckGuessHit` takes only `m_pGuessHitSection`, and waits for it without a
   timeout: its holders do one bounded map operation and take no lock under it. Lock contention
   rejects no UDP hit, and a hit with any other GUID goes through the other checks of
   `CG1Packet::OnCommonHit`. After the verdict, `SearchManager::OnQueryHits` keeps its
   `Lock( 100 )`: on a timeout it returns `FALSE`, and `Network.OnQueryHits` still queues the hit
   for the windows, within the limits of the job queue. Code.
4. **Pending RPC.** A UDP pong changes GUESS state only when its GUID and source IP match a
   pending RPC that is under 35 s old on arrival. A key is stored only from a pong that matches a
   pending key ping, or from a bad-key reply to a pending query, under the RPC's destination
   endpoint. Core.
5. **Key ping GUIDs.** Each key ping has a fresh GUID that no other datagram uses and no other
   pending key ping has, drawn at most 4 times. At most 32 are pending process-wide. `HostTable` expires each at 35 s on its own
   clock, whether or not its phase still steps. Core.
6. **Destinations.** No GUESS datagram goes to port 0, or to a private, loopback, link-local,
   reserved, multicast, broadcast, own or denied address, whatever `Connection.IgnoreLocalIP`
   says. The core rejects port 0 and the ranges of `Reserved::IsReservedV4`
   (`ReservedAddresses.h:105-131`). `Hooks::IsAllowed` rejects
   `Network.IsFirewalledAddress( &a, TRUE, TRUE )` (`Network.cpp:1075-1096`) and
   `Security.IsDenied`. The filter runs where an endpoint enters `HostTable`, every named address
   included, and on each action before the send, not per candidate, because `Security.IsDenied`
   counts each lookup (`Security.cpp:736-737`). Nothing goes to a connected G1 neighbour. Core and
   code.
7. **Per IP.** The key-ping rate, back-off, skip and not-GUESS mark count per IP. One key ping goes
   to an IP per 60 s, process-wide. A host named by a third party gets at most one endpoint per
   IP, and a hint naming a proven host's IP with another port is ignored. A phase tries at most 2
   IPs per /24. Core.
8. **Own word.** Only a handshake, the hops-0 TCP pong from the neighbour itself, or a reply to a
   pending RPC proves a host. Everything else is a hint: any other TCP pong, and every address
   named in a pong. A hint gets a key ping, and a query only once a reply proves it. Core.
9. **Hint quota.** Hints take at most half of `HostTable` and evict only other hints. A new proven
   host evicts the oldest hint first, then the least recently seen proven host. Evicting never
   shortens an IP's 60 s key-ping interval. Core.
10. **Unproven slots.** At most 2 of the 5 RPCs in flight go to IPs that never replied. Core.
11. **Key bounds.** A pong whose `QK` is present but outside 4 to 16 bytes is discarded whole: no
    key, no ack and no hints. A key-ping reply without `QK` marks the IP not GUESS for 300 s and
    frees the slot without a timeout. Core.
12. **Parsers.** The core parsers read at most the first 20 `IPP` entries and at most 16 `QK`
    bytes. An `IPP` length that is not a multiple of 6 gives no entries. `GUE` gives its first
    byte, and an empty `GUE` means 0.1. A first byte of 0 leaves the version unknown and the rest
    of the pong in use. Later `GUE` bytes are never used as a port. The code passes each present item's
    `m_pBuffer` and `m_nLength`, marked present, to the core parsers, which do all the reading. Core.
13. **Rate.** At most 5 GUESS datagrams per second, process-wide, counting every datagram handed
    to `Datagrams.Send`, retries and refused sends included. Per phase, 100 IPs queried, key pings
    not counted, and 1 retry per IP. Core.
14. **Refused send.** A datagram that `Datagrams.Send` refuses (`Datagrams.cpp:423`) takes no
    alpha slot and causes no timeout, back-off, no-reply count or host-cap count. Core.
15. **Low ports.** A hint with a port below 1024 is not stored, so it is never pinged. Core.
16. **Scope.** GUESS runs for user searches, as a G1 leaf, while the search is active, and a
    resumed search does not resume it. A `LAN_MODE` build compiles GUESS but never runs it,
    because it turns `Gnutella1.EnableToday` off (`Settings.cpp:800`). Code.

## Test plan

### Core unit tests

`tests/g1-guess/test_g1_guess.cpp`, built with the min/max trap:

```bash
g++ -std=c++14 -Wall -Wextra -Werror -include tests/common/minmax_trap.h -I shareaza -o /tmp/g1-guess-test tests/g1-guess/test_g1_guess.cpp && /tmp/g1-guess-test
```

Stub hooks give a deny list and a `NewGuid` that can repeat. Each core rule has a case. The
edges:

- Parsers: `QK` of 3 and 17 bytes discard the pong, 4 and 16 pass. An empty `GUE` reads `0x01`,
  and `GUE` 0 keeps the key and hints. 25 `IPP` entries give 20.
- Start: nothing before the delay; at the cap when it ends, `Finished(ResultCap)` and no send; a
  second `Start` begins no phase.
- Key-ping outcomes: `Keyed` frees the slot, resets the no-reply count and leads to a query;
  `NotGuess` frees it with no IP timeout; `Expired` adds exactly one IP timeout and one no-reply
  count; `Pending` keeps it.
- Late and stray replies: a key pong or ack 35 s after its send, a wrong GUID, or the right GUID
  from another IP changes nothing.
- Keys: a key pong from another port stores the key under the ping's destination. A bad key gets
  one retry and adds its `IPP` as hints; a second drops the IP from the phase.
- GUIDs: the 33rd key ping waits. With `NewGuid` repeating, GUIDs stay unique, and after 4 draws
  the key ping waits.
- Hints: 2000 hints keep every proven host and never exceed 512. Evicting a hint keeps its IP's
  60 s interval. A hint on port 1023, or on a proven host's IP with another port, is not stored.
- Destinations: with an `IsAllowed` that allows all, port 0, 127.0.0.1, 224.0.0.1 and
  255.255.255.255 still get no action.
- Refused send: no slot, timeout, back-off or count, but the rate counts it.
- Hits: `HitBinding::OnHit` accepts within 300 s of a query, also after `Finished`, and rejects
  after 50 datagrams and for an IP that only got a key ping. After `Forget` it returns
  `NotGuess`. A retry to the same IP does not refill the budget.
- Slots: a phase that stops stepping holds no process-wide key-ping slot 35 s after its last
  key ping.
- End: each reason exactly once, `HostCap` at 100 queried IPs with key pings not counted. After
  `HostCap` and `TimeCap` replies still count and nothing is sent; after `ResultCap` and
  `End` dropped RPCs count no timeout.

Each PR records one run in which a deliberately broken rule fails the tests.

### Packet checks

The bench decoder checks the MFC packet builders with `ggep_items` in
`tools/g1-bench/gnutella.py`. A key ping must have TTL 1, hops 0 and one empty `QK`. A keyed query
must have TTL 1, a `QK` of 4 to 16 bytes, `SCP` = `0x00`, no OOB flag and no `SO`. PR 2 adds the
check with hand-built byte fixtures. PR 4 adds a fixture cut from the probe trace and runs the
same check on Shareaza's own packets.

### CI

`.github/workflows/g1-guess-test.yml` is a copy of `receive-budget-test.yml`, with
`-include tests/common/minmax_trap.h`. It runs on pull requests and on pushes to `main`, for
the paths `shareaza/G1Guess.h`, `shareaza/ReservedAddresses.h`, `tests/g1-guess/**`,
`tests/common/minmax_trap.h` and the workflow file.

### Short live probe

Run one short session first: 5 popular queries, `--spacing 300`, no close cue, with gtk-gnutella
stopped or Shareaza on another external IP, because the bench's gtk-gnutella shares Shareaza's IP
and spends the per-IP ping allowance. The trace answers four questions:

1. **Do key pongs return?** If few do, the shared-IP limit is the first suspect.
2. **Do ultrapeers already reached by the TCP query ack the GUESS GUID?** Nearly all should.
3. **What TTL and hops do routed hits have on arrival?**
4. **Does the NAT mapping outlive the late hits?** Compare each UDP hit's delay after its query
   with gtk-gnutella's in the 2026-12-05 traces.

The probe also counts GUESS-GUID hits from unqueried IPs, hits rejected by the hit budget, and
the GUESS hosts known 30 s into the first search.

### Live verification

Run the bench (`tools/g1-bench`) with a trace build and GUESS on, beside gtk-gnutella, both
firewalled, 20 queries, `--spacing 125`, `--close-cue 110`, and the old build the same day.
Shareaza's trace must show:

- a first GUESS packet 30 s or more after the search starts, for each query under 150 results;
- unique key-ping GUIDs, and keyed queries with TTL 1 and a GUESS GUID unlike the TCP GUID;
- key pongs with `QK`, acks, and GUESS-GUID UDP hits, none accepted from an unqueried IP;
- nothing to a connected ultrapeer, at most 5 RPCs in flight and 5 datagrams per second, and
  nothing after the search closes.

The pass criterion is GUESS-GUID UDP hits on at least 5 of the popular slots 1 to 10, and more
files than the old build over those slots. The median file ratio is reported beside the
baseline's 1.11, from one session, but does not decide.

A 110 s close cue leaves about 80 s of GUESS per slot, and closing stops the search before the
linger matters. A second session runs GUESS alone, gtk-gnutella stopped, with `--spacing 420` and
`--close-cue 400`.

## Delivery order

Each unit lands on its own and ends in a check. PR 3 to PR 5 belong to one release, so the new
settings need no `SmartUpgrade` block; if a release ships between them, PR 5 adds one.

1. **PR 1, `feat(g1): add the GUESS client core`.** `G1Guess.h`, the tests and the workflow.
   Check: the tests pass, fail on a broken rule, and CI is green.
2. **PR 2, `feat(g1-bench): count GUESS traffic in the report`.** A GUESS row in `report.py`, on
   `attribute_sends` (`report.py:74-89`) and the transport split (`report.py:133`), and the packet
   check with hand-built fixtures. Check: the Python tests pass, and on the 2026-12-05 traces the
   row shows gtk-gnutella's 544 UDP queries and zero for Shareaza.
3. **PR 3, `feat(g1): learn GUESS ultrapeers from handshakes and pongs`.** The first commit
   deletes the unused `QK` macros. Then the settings (off), the `HostTable` with the real
   `IsAllowed` hook, and the `X-Guess` and `GUE` parsing. `HostTable` learns only while
   `EnableGuess` is on, and logs `GUESS hosts: %u proven, %u hints` at `MSG_DEBUG` on change, at
   most once a minute. Check: no new warning in the touched files (x64 Release), and a 10-minute
   run with `EnableGuess` on logs growing counts and no GUESS packet.
4. **PR 4, `feat(g1): query ultrapeers over UDP with GUESS`.** The key ping builder,
   `ToG1GuessPacket`, pong routing, `IsEqualGUID`, `CheckGuessHit` with `bGuessHit`, the
   `NewGuid` hook, `EndGuess` and `ExecuteG1Guess`. Check: the build passes, a trace with the
   setting off has no GUESS packet, and the fixture passes the packet check. With it on, the short
   probe's trace holds at least one key pong with `QK`, one ack and one accepted GUESS-GUID hit,
   and no hit accepted from an unqueried IP. A UDP pong adds hosts to the G1 host cache under
   `G1UdpIntake::HarvestUdpPong`, which GUESS does not change.
5. **PR 5, `feat(g1): enable GUESS by default`.** The default becomes true, and
   `docs/g1-bench/<date>-guess.md` records the results. Check: the live verification.

Next, outside this design: the coupling-map step.

## Open questions

1. **Persist GUESS hosts?** Default: no. If the probe finds fewer than 10 GUESS hosts 30 s into
   the first search, save `HostTable` to a file of its own.
2. **Hit linger and hit budget.** Default: 300 s and 50 datagrams, tuned by the probe.
3. **Caps of 100 IPs and 10 min per phase.** Default: keep. Revisit if phases often end with
   `HostCap` under the result cap.
4. **More results past the cap, or "Search More".** Default: no new phase until a new search;
   "Search More" ends the phase.
5. **Download source searches.** Default: off. Revisit after the user-search numbers.
6. **OOB when reachable.** Default: off for GUESS queries.
