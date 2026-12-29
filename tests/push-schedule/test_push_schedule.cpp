//
// test_push_schedule.cpp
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

// Tests shareaza/PushSchedule.h. Expected values: the scheduling of push-only sources in
// docs/design/2026-12-19-reachability-proof-design.md (Readers): while the TCP port is not
// proven, on Auto and listening, a Gnutella or Gnutella2 source gets one push without waiting,
// and one whose push cannot be sent or brings no connection is kept and pushed again
// once TCP is proven. Otherwise a source that ScanSource schedules is removed when its push
// brings no connection, and a source whose push cannot be sent is removed, or with
// Downloads.NeverDrop kept and sorted again.

#include "PushSchedule.h"

#include <cstdio>

using namespace PushSchedule;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s\n", pszWhat );
}

static Port MakePort(bool bStable, bool bAuto, bool bListening, bool bOpen)
{
	Port oPort;
	oPort.bStable = bStable;
	oPort.bAuto = bAuto;
	oPort.bListening = bListening;
	oPort.bOpen = bOpen;
	return oPort;
}

// Auto and listening, TCP not proven: no incoming connection yet
static const Port kUnproven = MakePort( false, true, true, false );
// Auto and listening, TCP proven by an incoming connection
static const Port kOpen = MakePort( false, true, true, true );
// Stable for 15 seconds, whatever the proof says
static const Port kStable = MakePort( true, false, false, false );

static void TestScanWhenScheduled()
{
	Check( ScanSource( MakePort( false, true, false, false ), 0, 0, 1000 ) == ScanWait,
		"on Auto but not listening, a fresh source waits" );
	Check( ScanSource( MakePort( false, false, true, false ), 0, 0, 1000 ) == ScanWait,
		"not on Auto and not stable, a fresh source waits" );
	Check( ScanSource( MakePort( false, false, true, true ), 0, 0, 1000 ) == ScanWait,
		"not on Auto and not stable, an open port alone schedules nothing" );
	Check( ScanSource( MakePort( false, false, true, false ), 0, 100, 1000 ) == ScanWait,
		"not on Auto and not stable, a source whose push is due is left as it is" );
	Check( ScanSource( kStable, 0, 0, 1000 ) == ScanPush,
		"a stable client pushes to a fresh source" );
	Check( ScanSource( kUnproven, 0, 0, 1000 ) == ScanPush,
		"on Auto and listening, a fresh source gets a push without proof" );
}

static void TestScanFreshSource()
{
	Check( ScanSource( kUnproven, 1, 0, 1000 ) == ScanWait,
		"while TCP is not proven, a source that failed once waits for the proof" );
	Check( ScanSource( kUnproven, 5, 0, 1000 ) == ScanWait,
		"while TCP is not proven, a source that failed often waits for the proof" );
	Check( ScanSource( kOpen, 3, 0, 1000 ) == ScanPush,
		"once TCP is proven, a source that failed is pushed again" );
	Check( ScanSource( kStable, 3, 0, 1000 ) == ScanPush,
		"a stable client pushes to a source that failed" );
}

static void TestScanPushDue()
{
	Check( ScanSource( kUnproven, 0, 1000, 1000 ) == ScanKeepForProof,
		"while TCP is not proven, a push due now is kept for the proof" );
	Check( ScanSource( kUnproven, 0, 400, 1000 ) == ScanKeepForProof,
		"while TCP is not proven, a push overdue is kept for the proof" );
	Check( ScanSource( kOpen, 0, 1000, 1000 ) == ScanRemove,
		"once TCP is proven, a push that brought no connection removes its source" );
	Check( ScanSource( kStable, 2, 400, 1000 ) == ScanRemove,
		"a stable client removes a source whose push brought no connection" );
	Check( ScanSource( kUnproven, 0, 1001, 1000 ) == ScanWait,
		"while TCP is not proven, a push not yet due waits" );
	Check( ScanSource( kOpen, 0, 5000, 1000 ) == ScanWait,
		"once TCP is proven, a push not yet due waits" );

	// 10 minutes before 2^32 ms and 9 minutes after it
	const uint64_t tBefore = 4294367296ull, tAfter = 4295507296ull;
	Check( ScanSource( kStable, 0, tAfter, tBefore ) == ScanWait, "not yet due, times on both sides of 2^32 ms" );
	Check( ScanSource( kStable, 0, tBefore, tAfter ) == ScanRemove, "due, times on both sides of 2^32 ms" );
}

static void TestMayPush()
{
	Check( MayPush( kUnproven ), "on Auto, a push is sent without proof" );
	Check( MayPush( kOpen ), "on Auto with proof, a push is sent" );
	Check( MayPush( MakePort( false, false, false, true ) ),
		"not on Auto, a push is sent while the family's TCP port is open" );
	Check( ! MayPush( MakePort( false, false, true, false ) ),
		"not on Auto, no push while the family's TCP port is firewalled" );
	Check( ! MayPush( kStable ),
		"a stable client sends no push while the family's TCP port is firewalled, not on Auto" );
}

static void TestOnUnsent()
{
	Check( OnUnsent( kUnproven, false, false ) == UnsentKeepForProof,
		"on Auto without proof, a Gnutella source whose push was not sent is kept for the proof" );
	Check( OnUnsent( kUnproven, false, true ) == UnsentKeepForProof,
		"on Auto without proof, the source is kept for the proof whatever NeverDrop says" );
	Check( OnUnsent( kUnproven, true, false ) == UnsentRemove,
		"on Auto without proof, a DC or BitTorrent source is removed" );
	Check( OnUnsent( kUnproven, true, true ) == UnsentResort,
		"on Auto without proof, a DC or BitTorrent source is kept and sorted again with NeverDrop" );
	Check( OnUnsent( kOpen, false, false ) == UnsentRemove,
		"once TCP is proven, a source whose push was not sent is removed" );
	Check( OnUnsent( kOpen, false, true ) == UnsentResort,
		"once TCP is proven, with NeverDrop, a source whose push was not sent is sorted again" );
	Check( OnUnsent( MakePort( true, true, true, false ), false, false ) == UnsentRemove,
		"a stable client on Auto removes a source whose push was not sent" );
	Check( OnUnsent( MakePort( false, false, true, false ), false, false ) == UnsentRemove,
		"not on Auto, a source whose push was not sent is removed" );
	Check( OnUnsent( MakePort( false, false, true, false ), false, true ) == UnsentResort,
		"not on Auto, with NeverDrop, a source whose push was not sent is sorted again" );
}

int main()
{
	TestScanWhenScheduled();
	TestScanFreshSource();
	TestScanPushDue();
	TestMayPush();
	TestOnUnsent();
	if ( g_nFailed )
	{
		std::printf( "push-schedule: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "push-schedule: all %d checks passed\n", g_nChecks );
	return 0;
}
