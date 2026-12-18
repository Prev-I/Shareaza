//
// test_push_limit.cpp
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

// Tests shareaza/PushLimit.h. Expected values are the limits this change sets, stated as
// literals: 30 s window, 4 per address, 32 in all, 16 by datagram, 500 s after a failure,
// 1024 failed targets remembered.

#include "PushLimit.h"

#include <cstdio>

using namespace PushLimit;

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

static Address V4(uint8_t a, uint8_t b, uint8_t c, uint8_t d)
{
	const uint8_t p[ 4 ] = { a, b, c, d };
	return AddressV4( p );
}

// 2001:db8::<n>, a documentation address.
static Address V6(uint8_t n)
{
	const uint8_t p[ 16 ] = { 0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, n };
	return AddressV6( p );
}

// A distinct public documentation address for each n below 254 * 3.
static Address Nth(unsigned n)
{
	static const uint8_t pNet[ 3 ][ 3 ] = { { 192, 0, 2 }, { 198, 51, 100 }, { 203, 0, 113 } };
	const uint8_t* p = pNet[ n / 254 ];
	return V4( p[ 0 ], p[ 1 ], p[ 2 ], uint8_t( 1 + n % 254 ) );
}

static const uint32_t T0 = 1000;

static void TestPerTarget()
{
	Limiter o;
	const Address a = V4( 192, 0, 2, 1 );
	Check( o.Admit( a, 6346, T0, false ), "the first request to a target is admitted" );
	Check( o.Admit( a, 6346, T0, false ), "a second request to the address is admitted" );
	Check( o.Admit( a, 6346, T0 + 1, false ), "a third request to the address is admitted" );
	Check( o.Admit( a, 6346, T0 + 2, false ), "a fourth request to the address is admitted" );
	Check( ! o.Admit( a, 6346, T0 + 3, false ), "a fifth request to the address in the window is refused" );
	Check( ! o.Admit( a, 6347, T0 + 3, false ), "another port on the address shares its count" );
	Check( ! o.Admit( a, 6346, T0 + 29, false ), "still refused 29 s after the window started" );
	Check( o.Admit( a, 6346, T0 + 30, false ), "admitted again 30 s after the window started" );
	Check( o.Admit( V4( 192, 0, 2, 2 ), 6346, T0 + 30, false ), "another address has a count of its own" );
}

static void TestTotal()
{
	Limiter o;
	for ( unsigned n = 0 ; n < 32 ; ++n )
		Check( o.Admit( Nth( n ), 6346, T0, false ), "distinct targets are admitted up to 32" );
	Check( ! o.Admit( Nth( 32 ), 6346, T0, false ), "the 33rd request in the window is refused" );
	Check( ! o.Admit( Nth( 32 ), 6346, T0, true ), "a datagram request is refused once 32 are admitted" );
	Check( o.TargetCount() == 32, "32 addresses are counted" );
	Check( o.Admit( Nth( 32 ), 6346, T0 + 30, false ), "a new window admits again" );
	Check( o.TargetCount() == 1, "a new window forgets the old counts" );
}

static void TestDatagram()
{
	Limiter o;
	for ( unsigned n = 0 ; n < 16 ; ++n )
		Check( o.Admit( Nth( n ), 6346, T0, true ), "datagram requests are admitted up to 16" );
	Check( ! o.Admit( Nth( 16 ), 6346, T0, true ), "the 17th datagram request in the window is refused" );
	Check( o.Admit( Nth( 16 ), 6346, T0, false ), "a neighbour request is still admitted" );

	Limiter p;
	for ( unsigned n = 0 ; n < 20 ; ++n )
		Check( p.Admit( Nth( n ), 6346, T0, false ), "neighbour requests are admitted" );
	for ( unsigned n = 20 ; n < 32 ; ++n )
		Check( p.Admit( Nth( n ), 6346, T0, true ), "datagram requests are admitted up to the total" );
	Check( ! p.Admit( Nth( 32 ), 6346, T0, true ), "neighbour requests count toward the total datagram requests see" );
}

static void TestRefusalChangesNothing()
{
	Limiter o;
	const Address a = V4( 198, 51, 100, 7 );
	for ( unsigned n = 0 ; n < 4 ; ++n )
		o.Admit( a, 6346, T0, false );
	for ( unsigned n = 0 ; n < 100 ; ++n )
		o.Admit( a, 6346, T0, false );
	Check( o.TargetCount() == 1, "refused requests add no address" );
	for ( unsigned n = 0 ; n < 28 ; ++n )
		Check( o.Admit( Nth( n ), 6346, T0, false ), "refused requests take nothing from the total" );
	Check( ! o.Admit( Nth( 28 ), 6346, T0, false ), "the total is 32 admitted requests" );

	Limiter p;
	const Address b = V4( 203, 0, 113, 9 );
	p.Failed( b, 6346, T0 );
	for ( unsigned n = 0 ; n < 50 ; ++n )
		Check( ! p.Admit( b, 6346, T0 + n, true ), "a failed target is refused" );
	Check( p.TargetCount() == 0, "a refused failed target is not counted" );
	Check( p.FailedCount() == 1, "refusals add no failed target" );
	for ( unsigned n = 0 ; n < 16 ; ++n )
		Check( p.Admit( Nth( n ), 6346, T0 + 50, true ), "refused failed targets take nothing from the budget" );
	Check( p.Admit( b, 6346, T0 + 500, false ), "requests to a failed target do not extend its ban" );
}

static void TestFailed()
{
	Limiter o;
	const Address a = V4( 192, 0, 2, 50 );
	o.Failed( a, 6346, T0 );
	Check( ! o.Admit( a, 6346, T0, false ), "a failed target is refused at once" );
	Check( o.Admit( a, 6347, T0, false ), "another port on a failed address is admitted" );
	Check( ! o.Admit( a, 6346, T0 + 499, false ), "a failed target is refused 499 s later" );
	Check( o.Admit( a, 6346, T0 + 500, false ), "a failed target is admitted 500 s later" );

	Limiter p;
	const Address b = V4( 192, 0, 2, 51 );
	p.Failed( b, 6346, T0 );
	p.Failed( b, 6346, T0 + 400 );
	Check( ! p.Admit( b, 6346, T0 + 600, false ), "a new failure starts the ban again" );
	Check( p.FailedCount() == 1, "a target that fails twice is remembered once" );
}

static void TestFailedBound()
{
	Limiter o;
	for ( unsigned n = 0 ; n < 1024 ; ++n )
		o.Failed( Nth( n % 762 ), uint16_t( 1000 + n / 762 ), n == 500 ? T0 : T0 + 1 + n / 100 );
	Check( o.FailedCount() == 1024, "1024 failed targets are remembered" );
	o.Failed( V4( 192, 0, 2, 255 ), 1, T0 + 20 );
	Check( o.FailedCount() == 1024, "no more than 1024 failed targets are remembered" );
	Check( o.Admit( Nth( 500 ), 1000, T0 + 20, false ), "when full, the oldest failed target is forgotten" );
	Check( ! o.Admit( Nth( 0 ), 1000, T0 + 20, false ), "when full, only the oldest is forgotten" );
	Check( ! o.Admit( Nth( 1 ), 1000, T0 + 20, false ), "when full, a target that failed later is kept" );
	Check( ! o.Admit( V4( 192, 0, 2, 255 ), 1, T0 + 20, false ), "the new failed target is remembered" );

	Limiter p;
	for ( unsigned n = 0 ; n < 1023 ; ++n )
		p.Failed( Nth( n % 762 ), uint16_t( 1000 + n / 762 ), T0 );
	p.Failed( V4( 192, 0, 2, 254 ), 1, T0 + 400 );
	p.Failed( V4( 192, 0, 2, 255 ), 1, T0 + 520 );
	Check( p.FailedCount() == 2, "expired failed targets are forgotten first" );
}

static void TestTargetBound()
{
	Limiter o;
	for ( unsigned w = 0 ; w < 5 ; ++w )
	{
		for ( unsigned n = 0 ; n < 40 ; ++n )
			o.Admit( Nth( w * 40 + n ), 6346, T0 + w * 30, n % 2 == 0 );
		Check( o.TargetCount() <= 32, "no more than 32 addresses are counted in any window" );
	}
}

static void TestClock()
{
	Limiter o;
	const Address a = V4( 198, 51, 100, 1 );
	const uint32_t tLate = 0xFFFFFFF0u;
	for ( unsigned n = 0 ; n < 4 ; ++n )
		o.Admit( a, 6346, tLate, false );
	Check( ! o.Admit( a, 6346, tLate + 29, false ), "the window holds across the clock's wrap" );
	Check( o.Admit( a, 6346, tLate + 30, false ), "the window ends 30 s later across the wrap" );

	Limiter p;
	const Address b = V4( 198, 51, 100, 2 );
	p.Failed( b, 6346, tLate );
	Check( ! p.Admit( b, 6346, tLate + 499, false ), "a ban holds across the clock's wrap" );
	Check( p.Admit( b, 6346, tLate + 500, false ), "a ban ends 500 s later across the wrap" );

	Limiter q;
	const Address c = V4( 198, 51, 100, 3 );
	for ( unsigned n = 0 ; n < 4 ; ++n )
		q.Admit( c, 6346, T0, false );
	Check( q.Admit( c, 6346, T0 - 1, false ), "a clock that goes back starts a new window" );
	q.Failed( c, 6347, T0 );
	Check( q.Admit( c, 6347, T0 - 1, false ), "a clock that goes back ends a ban" );
}

static void TestAddresses()
{
	Limiter o;
	const Address a4 = V4( 192, 0, 2, 1 );
	const uint8_t p6[ 16 ] = { 192, 0, 2, 1 };
	const Address a6 = AddressV6( p6 );
	for ( unsigned n = 0 ; n < 4 ; ++n )
		o.Admit( a4, 6346, T0, false );
	Check( o.Admit( a6, 6346, T0, false ), "an IPv6 address is not the IPv4 address with its first bytes" );
	for ( unsigned n = 0 ; n < 3 ; ++n )
		o.Admit( V6( 1 ), 6346, T0, false );
	Check( o.Admit( V6( 1 ), 6346, T0, false ), "IPv6 addresses have a count of their own" );
	Check( ! o.Admit( V6( 1 ), 6346, T0, false ), "IPv6 addresses have the same limit" );
	Check( o.Admit( V6( 2 ), 6346, T0, false ), "another IPv6 address is counted apart" );

	o.Failed( V4( 192, 0, 2, 9 ), 6346, T0 );
	o.Clear();
	Check( o.FailedCount() == 0 && o.TargetCount() == 0, "Clear forgets everything" );
	Check( o.Admit( a4, 6346, T0, false ), "after Clear an address is admitted again" );
	Check( o.Admit( V4( 192, 0, 2, 9 ), 6346, T0, false ), "after Clear a failed target is admitted" );
}

static void TestDatagramTarget()
{
	// bPort, bReserved, bFirewalled, bTargetIsSource
	Check( AcceptDatagramTarget( true, false, false, true ), "a public target that is the sender is accepted" );
	Check( ! AcceptDatagramTarget( false, false, false, true ), "a target with no port is refused" );
	Check( ! AcceptDatagramTarget( true, true, false, true ), "a reserved target is refused" );
	Check( ! AcceptDatagramTarget( true, false, true, true ), "a firewalled target is refused" );
	Check( ! AcceptDatagramTarget( true, false, false, false ), "a target other than the sender is refused" );
}

static void TestG2DatagramTarget()
{
	// bPort, bReserved, bFirewalled, bTargetIsSource, bAddressed
	Check( AcceptG2DatagramTarget( true, false, false, true, false ), "G2 target, row 1" );
	Check( AcceptG2DatagramTarget( true, false, false, true, true ), "G2 target, row 2" );
	Check( AcceptG2DatagramTarget( true, false, false, false, true ), "G2 target, row 3" );
	Check( ! AcceptG2DatagramTarget( true, false, false, false, false ), "G2 target, row 4" );
	Check( ! AcceptG2DatagramTarget( false, false, false, true, true ), "G2 target, row 5" );
	Check( ! AcceptG2DatagramTarget( true, true, false, true, true ), "G2 target, row 6" );
	Check( ! AcceptG2DatagramTarget( true, false, true, true, true ), "G2 target, row 7" );
	Check( ! AcceptG2DatagramTarget( true, true, false, true, false ), "G2 target, row 8" );
	Check( ! AcceptG2DatagramTarget( true, false, true, true, false ), "G2 target, row 9" );
	Check( ! AcceptG2DatagramTarget( true, true, false, false, true ), "G2 target, row 10" );
	Check( ! AcceptG2DatagramTarget( true, false, true, false, true ), "G2 target, row 11" );
}

static void TestNeighbourTarget()
{
	// bPort, bReserved, bFirewalled, bDirect, bTargetIsNeighbour
	Check( AcceptNeighbourTarget( true, false, false, false, false ), "a public target is accepted" );
	Check( AcceptNeighbourTarget( true, false, false, true, false ), "a public target is accepted from the neighbour itself" );
	Check( ! AcceptNeighbourTarget( false, false, false, true, true ), "a target with no port is refused" );
	Check( ! AcceptNeighbourTarget( true, true, false, false, false ), "a reserved target is refused" );
	Check( ! AcceptNeighbourTarget( true, false, true, false, false ), "a firewalled target is refused" );
	Check( ! AcceptNeighbourTarget( true, true, false, true, false ), "a reserved target is refused from the neighbour itself" );
	Check( ! AcceptNeighbourTarget( true, false, true, true, false ), "a firewalled target is refused from the neighbour itself" );
	Check( ! AcceptNeighbourTarget( true, true, false, false, true ), "the neighbour's address is refused when relayed" );
	Check( AcceptNeighbourTarget( true, true, false, true, true ), "the neighbour may name its own reserved address" );
	Check( AcceptNeighbourTarget( true, false, true, true, true ), "the neighbour may name its own firewalled address" );
}

static void TestG2NeighbourTarget()
{
	// bPort, bReserved, bFirewalled, bAddressed
	Check( AcceptG2NeighbourTarget( true, false, false, true ), "G2 neighbour target, row 1" );
	Check( ! AcceptG2NeighbourTarget( true, false, false, false ), "G2 neighbour target, row 2" );
	Check( ! AcceptG2NeighbourTarget( false, false, false, true ), "G2 neighbour target, row 3" );
	Check( ! AcceptG2NeighbourTarget( true, true, false, true ), "G2 neighbour target, row 4" );
	Check( ! AcceptG2NeighbourTarget( true, false, true, true ), "G2 neighbour target, row 5" );
	Check( ! AcceptG2NeighbourTarget( true, true, true, false ), "G2 neighbour target, row 6" );
}

static void TestTargetV6()
{
	const uint8_t pA[ 16 ] = { 0xFC, 0x00, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	const uint8_t pB[ 16 ] = { 0xFD, 0x12, 0x34, 0x56, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 9 };
	const uint8_t pC[ 16 ] = { 0xFE, 0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	const uint8_t pD[ 16 ] = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	const uint8_t pPublic[ 16 ] = { 0x20, 0x01, 0x0D, 0xB8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
	const uint8_t pEdge[ 16 ] = { 0xFB, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };
	// address, bIgnoreLocal
	Check( ! AcceptTargetV6( pA, true ), "IPv6 target, row 1" );
	Check( ! AcceptTargetV6( pB, true ), "IPv6 target, row 2" );
	Check( AcceptTargetV6( pA, false ), "IPv6 target, row 3" );
	Check( AcceptTargetV6( pB, false ), "IPv6 target, row 4" );
	Check( ! AcceptTargetV6( pC, true ), "IPv6 target, row 5" );
	Check( ! AcceptTargetV6( pD, true ), "IPv6 target, row 6" );
	Check( AcceptTargetV6( pPublic, true ), "IPv6 target, row 7" );
	Check( AcceptTargetV6( pPublic, false ), "IPv6 target, row 8" );
	Check( AcceptTargetV6( pEdge, true ), "IPv6 target, row 9" );
}

int main()
{
	TestPerTarget();
	TestTotal();
	TestDatagram();
	TestRefusalChangesNothing();
	TestFailed();
	TestFailedBound();
	TestTargetBound();
	TestClock();
	TestAddresses();
	TestDatagramTarget();
	TestG2DatagramTarget();
	TestNeighbourTarget();
	TestG2NeighbourTarget();
	TestTargetV6();
	if ( g_nFailed )
	{
		std::printf( "push limit: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "push limit: all %d checks passed\n", g_nChecks );
	return 0;
}
