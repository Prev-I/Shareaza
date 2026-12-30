//
// test_g1_udp_intake.cpp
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

// Tests shareaza/G1UdpIntake.h. Expected values are the rules this change sets, stated as
// literals.

#include "G1UdpIntake.h"

#include <cstdio>

using namespace G1UdpIntake;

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

static void TestHits()
{
	// bGuessAccepted, bFromLan, bOwnSearch -> delivered
	Check( AcceptUdpHit( true, false, false ), "a hit GUESS accepted is delivered" );
	Check( AcceptUdpHit( true, true, true ), "a hit GUESS accepted is delivered whatever else holds" );
	Check( AcceptUdpHit( false, true, true ), "a local-network hit for a search of ours is delivered" );
	Check( ! AcceptUdpHit( false, true, false ), "a local-network hit is delivered only for a search of ours" );
	Check( ! AcceptUdpHit( false, false, true ), "a hit from outside the local network is dropped" );
	Check( ! AcceptUdpHit( false, false, false ), "a hit with nothing in its favour is dropped" );
}

static void TestQueries()
{
	Check( AcceptUdpQuery( true ), "a query from the local network is answered" );
	Check( ! AcceptUdpQuery( false ), "a query from outside the local network is dropped" );
}

static void TestPongs()
{
	const uint32_t t = 1000000;
	Check( HarvestUdpPong( true, false, t, 0, kCacheWindow ), "a local-network pong is harvested" );
	Check( HarvestUdpPong( false, true, t, t, kCacheWindow ), "a pong from a cache contacted now is harvested" );
	Check( HarvestUdpPong( false, true, t + 60, t, kCacheWindow ), "60 s after the contact is inside the window" );
	Check( ! HarvestUdpPong( false, true, t + 61, t, kCacheWindow ), "61 s after the contact is outside the window" );
	Check( ! HarvestUdpPong( false, false, t, t, kCacheWindow ), "a pong from no known cache is not harvested" );
	Check( ! HarvestUdpPong( false, true, t, t + 1, kCacheWindow ), "a contact time after now is outside the window" );
	Check( HarvestUdpPong( false, true, 20u, 0xFFFFFFF0u, kCacheWindow ), "the window holds across the clock wrap (36 s)" );
	Check( ! HarvestUdpPong( false, true, 60u, 0xFFFFFFF0u, kCacheWindow ), "the window ends across the clock wrap (76 s)" );
	Check( kCacheWindow == 60, "the window is 60 s" );
}

static void TestCap()
{
	Check( kPongHostsMax == 30, "an item gives at most 30 entries" );
	Check( CappedEntries( 0 ) == 0, "an empty item gives no entries" );
	Check( CappedEntries( 6 ) == 1, "one entry" );
	Check( CappedEntries( 180 ) == 30, "30 entries are all read" );
	Check( CappedEntries( 186 ) == 30, "31 entries give 30" );
	Check( CappedEntries( 6 * 100 ) == 30, "100 entries give 30" );
	Check( CappedEntries( 5 ) == 0, "a length below one entry gives none" );
	Check( CappedEntries( 7 ) == 0, "a length that is not a whole number of entries gives none" );
	Check( CappedEntries( 181 ) == 0, "181 bytes give none" );
}

static uint32_t Ip(unsigned a, unsigned b, unsigned c, unsigned d)
{
	return uint32_t( a ) << 24 | uint32_t( b ) << 16 | uint32_t( c ) << 8 | uint32_t( d );
}

static void TestOwnSubnet()
{
	const OwnAddress oHome[] = { { Ip( 192, 168, 1, 10 ), Ip( 255, 255, 255, 0 ) } };
	Check( FromOwnSubnet( Ip( 192, 168, 1, 77 ), oHome, 1 ), "own /24: same subnet is local" );
	Check( ! FromOwnSubnet( Ip( 192, 168, 2, 77 ), oHome, 1 ), "own /24: next subnet is not" );
	Check( ! FromOwnSubnet( Ip( 10, 0, 0, 5 ), oHome, 1 ), "own /24: other private range is not" );
	Check( ! FromOwnSubnet( Ip( 169, 254, 1, 1 ), oHome, 1 ), "own /24: link-local is not" );
	Check( ! FromOwnSubnet( Ip( 8, 8, 8, 8 ), oHome, 1 ), "own /24: public is not" );
	Check( ! FromOwnSubnet( Ip( 127, 0, 0, 1 ), oHome, 1 ), "own /24: loopback is not" );
	Check( ! FromOwnSubnet( Ip( 100, 64, 0, 1 ), oHome, 1 ), "own /24: shared address space is not" );

	Check( ! FromOwnSubnet( Ip( 192, 168, 1, 77 ), nullptr, 0 ), "no own address: 192.168 is not" );
	Check( ! FromOwnSubnet( Ip( 10, 1, 2, 3 ), nullptr, 0 ), "no own address: 10/8 is not" );
	Check( ! FromOwnSubnet( Ip( 169, 254, 1, 1 ), nullptr, 0 ), "no own address: link-local is not" );

	const OwnAddress oPublic[] = { { Ip( 203, 0, 113, 5 ), Ip( 255, 255, 255, 0 ) } };
	Check( ! FromOwnSubnet( Ip( 203, 0, 113, 77 ), oPublic, 1 ), "own public subnet is not local" );

	const OwnAddress oLink[] = { { Ip( 169, 254, 10, 20 ), Ip( 255, 255, 0, 0 ) } };
	Check( FromOwnSubnet( Ip( 169, 254, 99, 1 ), oLink, 1 ), "own link-local subnet is local" );
	Check( ! FromOwnSubnet( Ip( 192, 168, 1, 1 ), oLink, 1 ), "own link-local: 192.168 is not" );

	const OwnAddress o172[] = { { Ip( 172, 16, 5, 4 ), Ip( 255, 255, 0, 0 ) } };
	Check( FromOwnSubnet( Ip( 172, 16, 200, 1 ), o172, 1 ), "own 172.16/16: same subnet is local" );
	Check( ! FromOwnSubnet( Ip( 172, 17, 0, 1 ), o172, 1 ), "own 172.16/16: 172.17 is not" );

	const OwnAddress oHost[] = { { Ip( 10, 8, 0, 2 ), Ip( 255, 255, 255, 255 ) } };
	Check( ! FromOwnSubnet( Ip( 10, 8, 0, 3 ), oHost, 1 ), "own /32: a neighbour address is not" );

	const OwnAddress oNoMask[] = { { Ip( 192, 168, 1, 10 ), 0 } };
	Check( ! FromOwnSubnet( Ip( 10, 0, 0, 1 ), oNoMask, 1 ), "own address without a mask matches nothing" );

	const OwnAddress oShared[] = { { Ip( 100, 64, 0, 2 ), Ip( 255, 192, 0, 0 ) } };
	Check( ! FromOwnSubnet( Ip( 100, 64, 0, 1 ), oShared, 1 ), "own shared address space is not local" );

	const OwnAddress oWide[] = { { Ip( 192, 168, 1, 10 ), Ip( 128, 0, 0, 0 ) } };
	Check( ! FromOwnSubnet( Ip( 203, 0, 113, 77 ), oWide, 1 ), "own /1: a public source in it is not local" );

	const OwnAddress oPublicWide[] = { { Ip( 8, 8, 8, 8 ), Ip( 240, 0, 0, 0 ) } };
	Check( ! FromOwnSubnet( Ip( 10, 0, 0, 1 ), oPublicWide, 1 ), "own public /4: a private source in it is not local" );

	const OwnAddress o172Wide[] = { { Ip( 172, 16, 5, 4 ), Ip( 255, 0, 0, 0 ) } };
	Check( FromOwnSubnet( Ip( 172, 31, 255, 1 ), o172Wide, 1 ), "own 172/8: 172.31 is in 172.16/12" );
	Check( ! FromOwnSubnet( Ip( 172, 15, 0, 1 ), o172Wide, 1 ), "own 172/8: 172.15 is not in 172.16/12" );
	Check( ! FromOwnSubnet( Ip( 172, 32, 0, 1 ), o172Wide, 1 ), "own 172/8: 172.32 is not in 172.16/12" );

	const OwnAddress oTwo[] = { { Ip( 203, 0, 113, 5 ), Ip( 255, 255, 255, 0 ) },
		{ Ip( 10, 0, 0, 2 ), Ip( 255, 0, 0, 0 ) } };
	Check( FromOwnSubnet( Ip( 10, 200, 1, 1 ), oTwo, 2 ), "second own address: its subnet is local" );
}

int main()
{
	TestHits();
	TestQueries();
	TestPongs();
	TestCap();
	TestOwnSubnet();
	if ( g_nFailed )
	{
		std::printf( "g1 udp intake: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "g1 udp intake: all %d checks passed\n", g_nChecks );
	return 0;
}
