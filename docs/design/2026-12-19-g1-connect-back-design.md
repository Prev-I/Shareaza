# Gnutella connect-back: asking for and answering a reachability test

Issue #216. This document records how the client asks Gnutella neighbours to test its ports,
how it answers their requests, and what it counts as the result. It builds on
`docs/design/2026-12-19-reachability-proof-design.md`, which decides what proves that a port
can be reached from outside.

## Problem

Once a port counts as reachable only with proof from outside, the proof has to come from
somewhere. Gnutella2 has the relayed ping for UDP, and an eDonkey2000 server connects back at
login for TCP. A client with Gnutella on and Gnutella2 off has no UDP test at all, so what
needs UDP stays off for the whole session: Gnutella ultrapeer mode, out-of-band query results
and eDonkey2000 UDP reasks. TCP is confirmed only when some host happens to connect.

Gnutella has two vendor messages for this. gtk-gnutella sends and answers both; WireShare sends
both and passes those it receives on to other ultrapeers. Shareaza has neither.

## Messages

| Message | Vendor, selector, version | Payload |
|---|---|---|
| TCP Connect Back | `BEAR`, 7, 1 | port, 16-bit little-endian |
| UDP Connect Back | `GTKG`, 7, 1 | port, 16-bit little-endian, then a 16-byte GUID |
| UDP Connect Back | `GTKG`, 7, 2 | port, 16-bit little-endian; the GUID is the message ID |

The answer to *TCP Connect Back* is a TCP connection to the sender's address on that port, which
writes a short greeting and closes: gtk-gnutella writes two line feeds, WireShare
`CONNECT BACK` and two CRLFs. The answer to *UDP Connect Back* is a Gnutella ping by UDP to the
sender's address on that port, whose message ID is the GUID.

## Decisions

| Question | Decision |
|---|---|
| Whom the client asks | A neighbour that is an ultrapeer or a peer ultrapeer, never a leaf, that lists the message in its *Messages Supported*, and whose address is outside. |
| When | While the proof for that transport is missing or older than 20 minutes, in the rounds of the reachability design (3 asks per 30-minute round without proof, 1 to renew), with at least 5 minutes between two asks of the same kind on one connection. |
| Which UDP request | `GTKG/7` version 1, with a GUID of 16 random bytes made for that request, which is also the message ID, so that a reader of either version reads the same value. |
| What counts for UDP | A ping whose message ID matches a request sent in the last 60 seconds, from an outside host the client sent no datagram to in the last 10 to 20 minutes: the UDP rule of the reachability design. The sender need not be the neighbour that was asked. |
| What counts for TCP | Nothing new: an incoming TCP connection from an outside host, as the reachability design says. A connect-back is one more reason for one to arrive. |
| Whom the client answers | Only the neighbour that sent the request over its Gnutella connection, with hops 0, at the address of that connection, on a nonzero port. |
| How often it answers | Once per connection and kind in 4 minutes. A request refused for that reason does not restart the wait. |
| What it advertises | `BEAR/7` version 1 and `GTKG/7` version 2 in its *Messages Supported*. It reads both versions of `GTKG/7`. |

### Asking

A neighbour the client sent a datagram to in the last 10 to 20 minutes is not asked for UDP: its
answer would not count. Such a skipped ask uses nothing from the round.

The client keeps one pending UDP request per connection, and at most 8 in all; the oldest is
dropped first. A request stays pending for its 60 seconds even after a ping matched it. It is
recorded before it is sent, and dropped if the send fails.

### Receiving

A UDP ping that matches a pending request is the answer to a test. The client handles it before
anything else in `CG1Packet::OnPing`, and does not answer it with a pong, whether it counted or
not.

An incoming TCP connection that only sends a connect-back greeting is closed without an error,
and so is one that opens with a TLS handshake, which Shareaza does not accept. The connection
has already been counted when it was accepted.

### Answering

A TCP answer connects to the neighbour's address on the port it named, writes two line feeds
and closes. It reads nothing and never becomes a Gnutella connection. It counts against the
limits on outgoing push connections (`shareaza/PushLimit.h`), as every connection that another
host asks the client to open does, and a failed connection bars that target for a while in the
same way.

A UDP answer is one Gnutella ping, 23 bytes: the GUID as message ID, TTL 1, hops 0, no payload.
The client sends at most 16 of them in 30 seconds.

## Code

`shareaza/ConnectBack.h`, header-only and free of MFC, with a g++ test in `tests/connect-back/`,
holds the message formats, the reading of a *Messages Supported* list, the pending requests,
the ask spacing and the answer limits. The decision whether a ping counts reuses
`Reachability::AcceptRelayedPong`. `CG1Neighbour` asks and answers over its connection,
`CG1Packet::OnPing` receives the UDP answer, `CHandshake` closes a connect-back connection,
and `CHandshakes` opens the TCP answer.

## Options left out

- **Passing requests on to other ultrapeers**, as WireShare does with its redirect messages.
  It acts on another host's address on a neighbour's word, and needs a design of its own.
- **Answering requests that arrive by datagram.** The client answers only a neighbour, at the
  address of its connection.
- **Sending `GTKG/7` version 2.** Both gtk-gnutella and WireShare send version 1, and version 1
  with the GUID as message ID reads the same in either version.
- **Asking on every connection at once.** The rounds of the reachability design bound how much
  the client asks of its neighbours.
