//
// test_g2_query_ack.cpp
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

// Tests shareaza/G2QueryAck.h. The expected values are literals worked out by hand from the
// header's documented rules and its 3600-second cap, on a clock of 1000000 seconds and one
// 256 seconds before the end of the 32-bit clock.

#include "G2QueryAck.h"

#include <cstdio>

using namespace G2QueryAck;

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

static void TestRetryUntil()
{
	const uint32_t t = 1000000;
	Check( RetryUntil( t, 0, 120, kRetryCap ) == 1000120u, "a wait of 120 s starts now" );
	Check( RetryUntil( t, 1000500, 120, kRetryCap ) == 1000500u, "a later time already set is kept" );
	Check( RetryUntil( t, 1000050, 120, kRetryCap ) == 1000120u, "an earlier time already set is moved on" );
	Check( RetryUntil( t, 0, 3600, kRetryCap ) == 1003600u, "a wait of one hour is taken whole" );
	Check( RetryUntil( t, 0, 3601, kRetryCap ) == 1003600u, "a longer wait is cut to one hour" );
	Check( RetryUntil( t, 0, 0x80000000u, kRetryCap ) == 1003600u, "a wait of 2^31 s is cut to one hour" );
	Check( RetryUntil( t, 0, 0xFFFFFFFFu, kRetryCap ) == 1003600u, "the longest wait is cut to one hour" );
	Check( RetryUntil( t, 0xF0000000u, 120, kRetryCap ) == 1003600u, "a time set beyond the hour is brought back to it" );
	Check( RetryUntil( 0xFFFFFF00u, 0, 3600, kRetryCap ) == 0xFFFFFFFFu, "the time stops at the end of the clock" );
	Check( RetryUntil( t, 1000500, 0, kRetryCap ) == 1000500u, "no wait asked: the time set is kept" );
	Check( RetryUntil( t, 0, 0, kRetryCap ) == 0u, "no wait asked and none set: none" );
}

static void TestRetryHolds()
{
	const uint32_t t = 1000000;
	Check( ! RetryHolds( 0, t, kRetryCap ), "no time set: the host can be queried" );
	Check( RetryHolds( 1000060, t, kRetryCap ), "a time 60 s ahead holds" );
	Check( ! RetryHolds( 1000000, t, kRetryCap ), "a time that is now has passed" );
	Check( ! RetryHolds( 999000, t, kRetryCap ), "a past time has passed" );
	Check( RetryHolds( 1003600, t, kRetryCap ), "a time one hour ahead holds" );
	Check( ! RetryHolds( 1003601, t, kRetryCap ), "a time more than one hour ahead does not" );
	Check( ! RetryHolds( 0xF0000000u, t, kRetryCap ), "nor one years ahead" );
	Check( RetryHolds( 0xFFFFFFFFu, 0xFFFFFF00u, kRetryCap ), "the hour holds at the end of the clock" );
}

static void TestRetryNamesHost()
{
	const uint32_t a = 0xC0000201u, b = 0xC0000202u;
	Check( RetryNamesHost( true, true, b, a ), "a neighbour's acknowledgement names a host an answer is awaited from" );
	Check( RetryNamesHost( true, true, a, a ), "the neighbour itself too, when an answer from it is awaited" );
	Check( ! RetryNamesHost( true, false, b, a ), "but no host from which no answer is awaited" );
	Check( ! RetryNamesHost( true, false, a, a ), "not even the neighbour itself" );
	Check( RetryNamesHost( false, false, a, a ), "with no delivering neighbour, it names its sender" );
	Check( ! RetryNamesHost( false, true, b, a ), "but never another host, even one an answer is awaited from" );
	Check( ! RetryNamesHost( false, false, a, 0 ), "nor any host when its sender has no IPv4 address" );
	Check( ! RetryNamesHost( true, true, 0, a ), "an acknowledgement without an address names nobody" );
}

int main()
{
	TestRetryUntil();
	TestRetryHolds();
	TestRetryNamesHost();
	if ( g_nFailed )
	{
		std::printf( "g2 query ack: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "g2 query ack: all %d checks passed\n", g_nChecks );
	return 0;
}
