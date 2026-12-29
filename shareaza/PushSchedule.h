//
// PushSchedule.h
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// Shareaza is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with Shareaza; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
//

// How CDownloadWithTransfers::StartNewTransfer handles push-only sources. ScanSource schedules
// those it does not try directly (all but Direct Connect and eD2k ones), MayPush says whether to
// push the chosen source, and OnUnsent what to do with it when no push was sent. While the TCP
// port is not proven, on Auto and listening, a Gnutella or Gnutella2 source gets one push, and
// one whose push fails is kept until the proof. Header-only and free of MFC, so
// tests/push-schedule/ can build it with any compiler.

#pragma once

#include <cstdint>

namespace PushSchedule
{

// What StartNewTransfer knows of the client's TCP port. bOpen is for the address family of one
// source; the other fields are the same for both families.
struct Port
{
	bool bStable;		// stable for 15 seconds or more (CNetwork::GetStableTime)
	bool bAuto;			// Connection.FirewallState is Auto
	bool bListening;	// CNetwork::IsListening
	bool bOpen;			// CNetwork::IsFirewalled says the family's TCP port is open
};

// Whether an incoming TCP connection is known to reach the client.
inline bool Proven(const Port& oPort)
{
	return oPort.bStable || oPort.bOpen;
}

// What the scan does with an idle push-only source.
enum Scan
{
	ScanWait,			// leave it as it is
	ScanPush,			// push to it now, if it can initiate
	ScanRemove,			// its push brought no connection: remove it
	ScanKeepForProof	// its push brought no connection: count a failure and clear its attempt time
};

// tAttempt is when the source's push times out, 0 while it has none; tNow is on the same clock.
inline Scan ScanSource(const Port& oPort, uint32_t nFailures, uint32_t tAttempt, uint32_t tNow)
{
	// Push-only sources are scheduled once the port is stable, or on Auto while listening
	if ( ! oPort.bStable && ! ( oPort.bAuto && oPort.bListening ) )
		return ScanWait;

	const bool bProven = Proven( oPort );
	if ( tAttempt == 0 )
		return ( bProven || nFailures == 0 ) ? ScanPush : ScanWait;
	if ( tAttempt <= tNow )
		return bProven ? ScanRemove : ScanKeepForProof;
	return ScanWait;
}

// Whether to send a push to the source the scan chose: on Auto always, as its connection is the
// proof; otherwise while the family's TCP port is open.
inline bool MayPush(const Port& oPort)
{
	return oPort.bAuto || oPort.bOpen;
}

// What to do with the chosen source when no push was sent; bDCOrBT for a Direct Connect or
// BitTorrent source.
enum Unsent
{
	UnsentKeepForProof,	// count a failure; the source waits for the proof
	UnsentRemove,
	UnsentResort		// Downloads.NeverDrop: keep it, sorted again
};

inline Unsent OnUnsent(const Port& oPort, bool bDCOrBT, bool bNeverDrop)
{
	if ( oPort.bAuto && ! bDCOrBT && ! Proven( oPort ) )
		return UnsentKeepForProof;
	return bNeverDrop ? UnsentResort : UnsentRemove;
}

} // namespace PushSchedule
