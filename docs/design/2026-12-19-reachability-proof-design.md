# Reachability from outside: what counts as proof

Issue #196. This document records which events prove that the client's port can be reached
from outside, how long that proof lasts, how the client behaves without it, and the options
that were left out.

## Problem

With *Can accept incoming connections* on *Auto*, the default, `CNetwork::IsFirewalled` decides
whether the client's TCP and UDP ports can be reached from outside. The client tells the
networks the result: in the Gnutella2 firewall flag, in its searches, in its search results and
in what it offers to become. A wrong "reachable" costs other hosts too: they push requests and
send results that never arrive.

Only an event in which a host outside the local network reaches the port counts as proof. An
answer to the client's own request is not such an event: a router lets the answer to a datagram
the client sent back in, whether or not anything else can reach the port. The same holds for any
datagram from a host the client sent a datagram to in the last minutes.

## Decisions

Agreed by the owner on 2026-12-19.

| Question | Decision |
|---|---|
| UDP proof | A Gnutella2 pong relayed for the client's relayed ping, under the rule below. |
| TCP proof | An incoming TCP connection from an outside host. |
| Outside host | A globally routable unicast address that is not the client's own and not in the subnet of any of its interfaces. For IPv6, an address in 2000::/3 outside the /64 of every own address. |
| Validity | 30 minutes from the last proof, per transport and address family. |
| Renewal | From 20 minutes of proof age, the client sends one relayed ping on each Gnutella2 hub connection. |
| Before proof | The client counts as firewalled, with no grace period. It still tries push requests to firewalled sources. |
| Gnutella2 off | No relayed ping can run, so UDP stays unconfirmed and counts as firewalled. |
| eDonkey2000 ID | A high ID is not proof by itself. The server's test connection, when it arrives, is an incoming TCP connection like any other. |

### UDP rule

A relayed pong proves UDP for its address family when all of these hold:

1. The client sent a relayed ping for that family at most 60 seconds before.
2. The pong's sender is an outside host.
3. The client has not sent a datagram to the sender in the last 10 to 20 minutes.

The third test reads a table of the addresses the client sent datagrams to. It has two
generations of 2^20 bits each, four hash positions per address, and the generations change
every 10 minutes, so an address stays in it for 10 to 20 minutes. An address that sends a
datagram while it is in the table stays in it. A hash collision can only refuse a pong, never
accept one. The table is fixed in size: 256 KiB in all.

### Relayed ping rounds

A client with no UDP proof sends up to 3 relayed pings on each Gnutella2 hub connection, one
every `Gnutella2.PingRate`, and starts a new round every 30 minutes while it has no proof. With
proof, it sends one relayed ping per connection once the proof is 20 minutes old, so that a
reachable client does not lose its proof every 30 minutes. A hub sends none to its leaves.

A round that renews a proof ends with it: when that proof expires, the next round is a round
without proof, with all 3 pings. The renewal ping is sent from the moment the proof is 20
minutes old, whatever second the last round started in, and one round holds one renewal ping.

The ping the client sends when a hub connection starts asks for relayed pongs too when it
carries the /UDP child, which it does while the client is listening in the hub's address
family. It is not one of the 3, and it opens the same 60-second window for that family.

### Readers

`CNetwork::IsFirewalled` reads the proof, and every reader keeps its call. Three readers change:

- The eDonkey2000 low-ID server change reads the TCP result, as the ID is about TCP.
- The push flag in search results, Gnutella2 and Gnutella, reads the TCP result: a download
  from the client needs a TCP connection to it, whatever its UDP state.
- A download keeps push-only sources while TCP is unconfirmed: a push that succeeds brings the
  first incoming connection. With the firewall state on automatic and the client listening, such
  a Gnutella or Gnutella2 source gets one push without waiting for the first incoming connection.
  If that push cannot be sent or brings no connection, the source is kept, and pushed again once
  TCP is proven.

Until UDP is proven, and for good with Gnutella2 off, what reads the UDP result stays off:
Gnutella ultrapeer mode, out-of-band query results and eDonkey2000 UDP reasks. An eDonkey2000
server that does not answer its status request is not counted as failing in that time either.

`CNetwork::IsStable` and the uptime it gives are unchanged.

## Code

`shareaza/Reachability.h` holds the rules, header-only and free of MFC, with a g++ test in
`tests/reachability/`: the outside-host test, the contacted table, the proof states with their
expiry, the relayed ping rounds, the startup ping (`Reachability::PlanStartupPing`) and the Auto
decision of `CNetwork::IsFirewalled` (`Reachability::FirewalledOnAuto`). `CNetwork::SendTo`,
which every datagram passes, feeds the table with every destination but that of an
acknowledgement, which answers a datagram that has already arrived. `CHandshakes` reports
incoming connections, which the network thread checks, `CG2Packet::OnPong` reports relayed
pongs, and `CNetwork::IsFirewalled` reads the result.
`shareaza/PushSchedule.h` holds how `CDownloadWithTransfers::StartNewTransfer` schedules
push-only sources, with its g++ test in `tests/push-schedule/`.

The table of the client's own addresses is read from the system at most every 30 seconds. While
the last read failed, no IPv4 host counts as outside. A disconnect clears the proofs and the
pending relayed pings; the contacted table is kept, as it records datagrams the router still
lets answers through for. An IPv6 connection learns the client's own addresses first, as an
IPv4 one does, and is checked after.

## Options left out

- **A pending window without the contacted table.** A host the client recently sent a datagram
  to can reach it through the router, so its pong proves nothing.
- **An exact table of contacted hosts with eviction.** A full table forgets hosts it should
  still refuse. The hashed table never forgets within its lifetime and only refuses more when
  saturated.
- **Two relays per proof.** With the contacted table, one outside relay is enough, and small
  hubs often have only one to offer.
- **A grace period at start-up.** It would report "reachable" without proof for its duration.
- **A third state, "unknown", read differently by each reader.** It touches about twenty call
  sites for little gain. The one reader where caution costs the most, push attempts, gets an
  exception instead.
- **Proof that never expires.** A change of network or router would go unnoticed until the
  network restarts.
- **Any datagram from an outside, never-contacted host as UDP proof.** It would give a UDP
  proof with Gnutella2 off. It is a separate change, with its own live run.
- **An active TCP test.** Nothing in the client asks another host to connect to it. Until one
  exists, TCP proof waits for the first incoming connection.
