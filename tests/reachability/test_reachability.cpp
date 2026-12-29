//
// test_reachability.cpp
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

// Tests shareaza/Reachability.h. Expected values: the address classes come from the IANA IPv4 and
// IPv6 Special-Purpose Address Registries (RFC 6890) and the documentation prefixes (RFC 5737,
// RFC 3849, RFC 9637); the times from the decisions in
// docs/design/2026-12-19-reachability-proof-design.md (30-minute proof, renewal at 20 minutes,
// 60-second ping window, 10-minute generations, 3 pings a round, one round every 30 minutes); the
// false positive bound from the Bloom filter formula (1 - e^(-kn/m))^k with k = 4, n = 100000,
// m = 2^20, about 1 %.

#include "Reachability.h"

#include <cstdio>

using namespace Reachability;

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

static uint32_t V4(unsigned a, unsigned b, unsigned c, unsigned d)
{
	return ( uint32_t( a ) << 24 ) | ( uint32_t( b ) << 16 ) | ( uint32_t( c ) << 8 ) | uint32_t( d );
}

static bool OutV4(uint32_t nAddress)
{
	return IsOutsideV4( nAddress, NULL, 0 );
}

struct V6
{
	uint8_t b[ 16 ];
	V6(unsigned h0, unsigned h1, unsigned h2, unsigned h3, unsigned h4, unsigned h5, unsigned h6, unsigned h7)
	{
		const unsigned h[ 8 ] = { h0, h1, h2, h3, h4, h5, h6, h7 };
		for ( int i = 0; i < 8; ++i )
		{
			b[ 2 * i ] = uint8_t( h[ i ] >> 8 );
			b[ 2 * i + 1 ] = uint8_t( h[ i ] );
		}
	}
};

static bool OutV6(const V6& oAddress)
{
	return IsOutsideV6( oAddress.b, NULL, 0 );
}

static void TestOutsideV4()
{
	Check( OutV4( V4( 8, 8, 8, 8 ) ), "a public resolver is outside" );
	Check( OutV4( V4( 1, 1, 1, 1 ) ), "another public address is outside" );
	Check( ! OutV4( V4( 0, 1, 2, 3 ) ), "0.0.0.0/8 is not" );
	Check( ! OutV4( V4( 10, 1, 2, 3 ) ), "10/8 is private" );
	Check( ! OutV4( V4( 100, 64, 0, 1 ) ), "100.64/10 is shared address space" );
	Check( ! OutV4( V4( 100, 127, 255, 255 ) ), "the end of 100.64/10" );
	Check( OutV4( V4( 100, 128, 0, 0 ) ), "past 100.64/10 is outside" );
	Check( OutV4( V4( 100, 63, 255, 255 ) ), "before 100.64/10 is outside" );
	Check( ! OutV4( V4( 127, 0, 0, 1 ) ), "loopback is not" );
	Check( ! OutV4( V4( 169, 254, 1, 1 ) ), "link-local is not" );
	Check( ! OutV4( V4( 172, 16, 0, 1 ) ), "172.16/12 is private" );
	Check( ! OutV4( V4( 172, 31, 255, 255 ) ), "the end of 172.16/12" );
	Check( OutV4( V4( 172, 32, 0, 1 ) ), "past 172.16/12 is outside" );
	Check( ! OutV4( V4( 192, 0, 0, 1 ) ), "192.0.0/24 is not" );
	Check( ! OutV4( V4( 192, 0, 2, 5 ) ), "TEST-NET-1 is not" );
	Check( ! OutV4( V4( 192, 88, 99, 1 ) ), "the 6to4 relay anycast is not" );
	Check( ! OutV4( V4( 192, 168, 1, 1 ) ), "192.168/16 is private" );
	Check( ! OutV4( V4( 198, 18, 0, 1 ) ), "198.18/15 is not" );
	Check( ! OutV4( V4( 198, 19, 255, 255 ) ), "the end of 198.18/15" );
	Check( OutV4( V4( 198, 20, 0, 0 ) ), "past 198.18/15 is outside" );
	Check( ! OutV4( V4( 198, 51, 100, 7 ) ), "TEST-NET-2 is not" );
	Check( ! OutV4( V4( 203, 0, 113, 9 ) ), "TEST-NET-3 is not" );
	Check( ! OutV4( V4( 224, 0, 0, 1 ) ), "multicast is not" );
	Check( ! OutV4( V4( 239, 255, 255, 250 ) ), "the end of multicast" );
	Check( ! OutV4( V4( 240, 0, 0, 1 ) ), "240/4 is reserved" );
	Check( ! OutV4( V4( 255, 255, 255, 255 ) ), "the limited broadcast is not" );

	const G1UdpIntake::OwnAddress pOwn[ 2 ] = {
		{ V4( 93, 184, 216, 34 ), V4( 255, 255, 255, 0 ) },
		{ V4( 8, 8, 4, 4 ), 0 } };
	Check( ! IsOutsideV4( V4( 93, 184, 216, 34 ), pOwn, 2 ), "an own address is not" );
	Check( ! IsOutsideV4( V4( 93, 184, 216, 99 ), pOwn, 2 ), "a host in an own public subnet is not" );
	Check( IsOutsideV4( V4( 93, 184, 217, 1 ), pOwn, 2 ), "the next subnet is outside" );
	Check( ! IsOutsideV4( V4( 8, 8, 4, 4 ), pOwn, 2 ), "an own address without a mask is not" );
	Check( IsOutsideV4( V4( 8, 8, 4, 5 ), pOwn, 2 ), "its neighbour is, as no subnet is known" );
}

static void TestOutsideV6()
{
	Check( OutV6( V6( 0x2001, 0x4860, 0x4860, 0, 0, 0, 0, 0x8888 ) ), "a public resolver is outside" );
	Check( OutV6( V6( 0x2a00, 0x1450, 0x4001, 0x81c, 0, 0, 0, 0x200e ) ), "another global address is outside" );
	Check( ! OutV6( V6( 0x2001, 0xdb8, 0, 0, 0, 0, 0, 1 ) ), "2001:db8::/32 is documentation" );
	Check( ! OutV6( V6( 0x3fff, 0x0fff, 0, 0, 0, 0, 0, 1 ) ), "3fff::/20 is documentation" );
	Check( OutV6( V6( 0x3fff, 0x1000, 0, 0, 0, 0, 0, 1 ) ), "past 3fff::/20 is outside" );
	Check( ! OutV6( V6( 0x2001, 0, 0, 0, 0, 0, 0, 1 ) ), "2001::/23 is not globally reachable" );
	Check( ! OutV6( V6( 0x2001, 0x1ff, 0, 0, 0, 0, 0, 1 ) ), "the end of 2001::/23" );
	Check( OutV6( V6( 0x2001, 0x200, 0, 0, 0, 0, 0, 1 ) ), "past 2001::/23 is outside" );
	Check( ! OutV6( V6( 0x2002, 0xc000, 0x0204, 0, 0, 0, 0, 1 ) ), "6to4 is not" );
	Check( ! OutV6( V6( 0, 0, 0, 0, 0, 0, 0, 1 ) ), "loopback is not" );
	Check( ! OutV6( V6( 0, 0, 0, 0, 0, 0xffff, 0x0808, 0x0808 ) ), "an IPv4-mapped address is not" );
	Check( ! OutV6( V6( 0xfe80, 0, 0, 0, 0, 0, 0, 1 ) ), "link-local is not" );
	Check( ! OutV6( V6( 0xfc00, 0, 0, 0, 0, 0, 0, 1 ) ), "unique local is not" );
	Check( ! OutV6( V6( 0xff02, 0, 0, 0, 0, 0, 0, 1 ) ), "multicast is not" );
	Check( ! OutV6( V6( 0x4000, 0, 0, 0, 0, 0, 0, 1 ) ), "past 2000::/3 is not" );
	Check( ! OutV6( V6( 0x1fff, 0xffff, 0, 0, 0, 0, 0, 1 ) ), "before 2000::/3 is not" );

	const V6 oOwn( 0x2a00, 0x1450, 0x4001, 0x81c, 0, 0, 0, 0x200e );
	const uint8_t (*pOwn)[ 16 ] = &oOwn.b;
	Check( ! IsOutsideV6( V6( 0x2a00, 0x1450, 0x4001, 0x81c, 0, 0, 0, 0x200e ).b, pOwn, 1 ), "an own address is not" );
	Check( ! IsOutsideV6( V6( 0x2a00, 0x1450, 0x4001, 0x81c, 0xffff, 0, 0, 1 ).b, pOwn, 1 ), "a host in an own /64 is not" );
	Check( IsOutsideV6( V6( 0x2a00, 0x1450, 0x4001, 0x81d, 0, 0, 0, 1 ).b, pOwn, 1 ), "the next /64 is outside" );
}

static const uint8_t* Key4(uint32_t nAddress, uint8_t* pBuffer)
{
	pBuffer[ 0 ] = uint8_t( nAddress >> 24 );
	pBuffer[ 1 ] = uint8_t( nAddress >> 16 );
	pBuffer[ 2 ] = uint8_t( nAddress >> 8 );
	pBuffer[ 3 ] = uint8_t( nAddress );
	return pBuffer;
}

static void TestContactedTable()
{
	ContactedTable oTable;
	uint8_t a[ 4 ], b[ 4 ];
	Key4( V4( 8, 8, 8, 8 ), a );
	Key4( V4( 1, 1, 1, 1 ), b );
	Check( ! oTable.Contains( false, a, 1000 ), "an empty table holds nothing" );
	oTable.Add( false, a, 1000 );
	Check( oTable.Contains( false, a, 1000 ), "an added address is in it" );
	Check( ! oTable.Contains( false, b, 1000 ), "another address is not" );
	const V6 oMapped( 0, 0, 0, 0, 0, 0, 0x0808, 0x0808 );
	Check( ! oTable.Contains( true, oMapped.b, 1000 ), "an IPv6 address with the same bytes is not" );

	oTable.Add( false, b, 1599 );
	Check( oTable.Contains( false, a, 1599 ), "an address stays through its generation" );
	Check( oTable.Contains( false, a, 1600 ), "and through the next one" );
	Check( oTable.Contains( false, a, 2199 ), "to its last second" );
	Check( oTable.Contains( false, b, 2199 ), "an address added late in a generation stays to its end" );
	Check( ! oTable.Contains( false, a, 2200 ), "and is gone two generations after the first" );
	Check( ! oTable.Contains( false, b, 2200 ), "and goes with it" );

	oTable.Add( false, a, 3000 );
	Check( ! oTable.Contains( false, a, 9000 ), "a long pause empties the table" );

	ContactedTable oRefresh;
	oRefresh.Add( false, a, 1000 );
	oRefresh.Refresh( false, a, 1700 );
	oRefresh.Refresh( false, b, 1700 );
	Check( oRefresh.Contains( false, a, 2300 ), "an address that sends again stays" );
	Check( ! oRefresh.Contains( false, a, 2800 ), "until it stops" );
	Check( ! oRefresh.Contains( false, b, 1700 ), "a refresh adds no address that was not there" );

	ContactedTable oWrap;
	oWrap.Add( false, a, 0xFFFFFF00u );
	Check( oWrap.Contains( false, a, 0x00000100u ), "the table holds across the clock wrap" );
	Check( ! oWrap.Contains( false, a, 0x000005C0u ), "and expires across it" );

	ContactedTable oBack;
	oBack.Add( false, a, 5000 );
	Check( oBack.Contains( false, a, 4999 ), "a clock read one second late keeps the table" );
	Check( oBack.Contains( false, a, 5300 ), "and so does the next read" );

	oWrap.Add( false, a, 0x00000200u );
	oWrap.Clear();
	Check( ! oWrap.Contains( false, a, 0x00000200u ), "a cleared table holds nothing" );
}

static void TestFalsePositives()
{
	ContactedTable oTable;
	uint8_t a[ 4 ];
	for ( uint32_t n = 0; n < 100000; ++n )
		oTable.Add( false, Key4( V4( 11, 0, 0, 0 ) + n, a ), 5000 );
	int nFalse = 0;
	for ( uint32_t n = 0; n < 20000; ++n )
		if ( oTable.Contains( false, Key4( V4( 45, 0, 0, 0 ) + n, a ), 5000 ) )
			++nFalse;
	Check( nFalse <= 400, "at most 2 % false positives at 100000 addresses" );
	for ( uint32_t n = 0; n < 100000; n += 997 )
		Check( oTable.Contains( false, Key4( V4( 11, 0, 0, 0 ) + n, a ), 5000 ), "no added address is missing" );
}

static void TestProof()
{
	Proof oProof;
	Check( ! oProof.Valid( 1000 ), "no proof at the start" );
	Check( ! oProof.Valid( 0 ), "nor at time 0" );
	oProof.Record( 1000 );
	Check( oProof.Valid( 1000 ), "a proof is valid when recorded" );
	Check( oProof.Valid( 2799 ), "for 30 minutes" );
	Check( ! oProof.Valid( 2800 ), "and not after" );
	Check( oProof.Age( 2200 ) == 1200, "its age counts from the last proof" );
	oProof.Record( 2000 );
	Check( oProof.Valid( 3799 ), "a new proof restarts the 30 minutes" );
	oProof.Clear();
	Check( ! oProof.Valid( 2001 ), "a cleared proof is gone" );

	Proof oWrap;
	oWrap.Record( 0xFFFFFF00u );
	Check( oWrap.Valid( 0x00000600u ), "valid across the clock wrap" );
	Check( ! oWrap.Valid( 0x00000700u ), "and expires across it" );
}

static void TestPingSent()
{
	PingSent oPing;
	Check( ! oPing.Pending( 1000 ), "no ping sent, nothing pending" );
	Check( ! oPing.Pending( 30 ), "early on the clock too" );
	oPing.Record( 1000 );
	Check( oPing.Pending( 1060 ), "pongs are expected for 60 s" );
	Check( ! oPing.Pending( 1061 ), "and not after" );
	Check( ! oPing.Pending( 990 ), "nor before the ping" );
	oPing.Clear();
	Check( ! oPing.Pending( 1000 ), "a cleared ping is not pending" );
}

static void TestAcceptRelayedPong()
{
	Check( AcceptRelayedPong( true, true, false ), "a pending ping, an outside, uncontacted sender: proof" );
	Check( ! AcceptRelayedPong( false, true, false ), "no pending ping: no proof" );
	Check( ! AcceptRelayedPong( true, false, false ), "a sender that is not outside: no proof" );
	Check( ! AcceptRelayedPong( true, true, true ), "a contacted sender: no proof" );
}

static void TestRelayRoundWithoutProof()
{
	Proof oNone;
	RelayRound oRound;
	Check( oRound.Take( 100, oNone ), "the first ping of a round" );
	Check( oRound.Take( 115, oNone ), "the second" );
	Check( oRound.Take( 130, oNone ), "the third" );
	Check( ! oRound.Take( 145, oNone ), "no fourth" );
	Check( ! oRound.Take( 1899, oNone ), "nor until the round is 30 minutes old" );
	Check( oRound.Take( 1900, oNone ), "a new round then" );
	Check( oRound.Take( 1915, oNone ), "with its second ping" );
	Check( oRound.Take( 1930, oNone ), "and its third" );
	Check( ! oRound.Take( 1945, oNone ), "and no fourth" );
}

static void TestRelayRoundRenewal()
{
	Proof oProof;
	RelayRound oRound;
	Check( oRound.Take( 100, oProof ), "a ping before the proof" );
	oProof.Record( 500 );
	Check( ! oRound.Take( 600, oProof ), "no ping while the proof is young" );
	Check( ! oRound.Take( 1699, oProof ), "until it is 20 minutes old" );
	Check( oRound.Take( 1700, oProof ), "one ping renews it" );
	Check( ! oRound.Take( 1715, oProof ), "only one" );
	oProof.Record( 1720 );
	Check( ! oRound.Take( 2919, oProof ), "the renewed proof is young again" );
	Check( oRound.Take( 2920, oProof ), "and is renewed at 20 minutes" );
	Check( ! oRound.Take( 2935, oProof ), "with one ping" );
	Check( oRound.Take( 3520, oProof ), "an expired proof gets the pings of a round without proof" );
}

static void TestRelayRoundRenewalRules()
{
	// A proof recorded in the second of a round's first ping is renewed at age 20 minutes with
	// one ping, and with no more until another proof is recorded.
	Proof oSame;
	RelayRound oSameRound;
	Check( oSameRound.Take( 100, oSame ), "the first ping of a round without proof" );
	oSame.Record( 100 );
	Check( ! oSameRound.Take( 1299, oSame ), "a proof of the same second stays young to 20 minutes" );
	Check( oSameRound.Take( 1300, oSame ), "and is renewed at 20 minutes" );
	Check( ! oSameRound.Take( 1315, oSame ), "with one ping only" );
	Check( ! oSameRound.Take( 1700, oSame ), "and no second ping until another proof arrives" );

	// A round that renewed a proof ends with that proof: when it expires, the next round is a
	// round without proof, with all its pings.
	Proof oProof;
	RelayRound oRound;
	oProof.Record( 500 );
	Check( oRound.Take( 1700, oProof ), "a renewal ping at 20 minutes" );
	Check( ! oRound.Take( 1715, oProof ), "only one renewal ping" );
	Check( oRound.Take( 2300, oProof ), "the expired proof starts a round without proof: first ping" );
	Check( oRound.Take( 2315, oProof ), "second ping" );
	Check( oRound.Take( 2330, oProof ), "third ping" );
	Check( ! oRound.Take( 2345, oProof ), "and no fourth" );
}

static void TestRelayRoundWrap()
{
	Proof oNone;
	RelayRound oRound;
	Check( oRound.Take( 0xFFFFFF00u, oNone ), "a round starts near the clock wrap" );
	Check( oRound.Take( 0xFFFFFF10u, oNone ), "its second ping" );
	Check( oRound.Take( 0xFFFFFF20u, oNone ), "its third ping" );
	Check( ! oRound.Take( 0x00000100u, oNone ), "no fourth ping across the wrap" );
	Check( ! oRound.Take( 0x00000607u, oNone ), "a round is 30 minutes long across the wrap" );
	Check( oRound.Take( 0x00000608u, oNone ), "and a new one starts then" );

	Proof oProof;
	RelayRound oRenew;
	oProof.Record( 0xFFFFFF00u );
	Check( ! oRenew.Take( 0x000003AFu, oProof ), "a proof is young to 20 minutes across the wrap" );
	Check( oRenew.Take( 0x000003B0u, oProof ), "and is renewed then" );
	Check( ! oRenew.Take( 0x00000410u, oProof ), "with one ping" );
}

static void TestPingSentWrap()
{
	PingSent oPing;
	oPing.Record( 0xFFFFFFE0u );
	Check( oPing.Pending( 0xFFFFFFFFu ), "a ping is pending up to the clock wrap" );
	Check( oPing.Pending( 0x0000001Cu ), "and across it, to 60 s" );
	Check( ! oPing.Pending( 0x0000001Du ), "and not after" );
}

static void TestContactedTableFamilies()
{
	ContactedTable oTable;
	const V6 a( 0x2a00, 0x1450, 0x4001, 0x81c, 0, 0, 0, 0x200e );
	const V6 b( 0x2001, 0x4860, 0x4860, 0, 0, 0, 0, 0x8888 );
	uint8_t k[ 4 ];
	Check( ! oTable.Contains( true, a.b, 1000 ), "an IPv6 address is not in an empty table" );
	oTable.Add( true, a.b, 1000 );
	Check( oTable.Contains( true, a.b, 1000 ), "an added IPv6 address is in it" );
	Check( ! oTable.Contains( true, b.b, 1000 ), "another IPv6 address is not" );
	Check( oTable.Contains( true, a.b, 1599 ), "an IPv6 address stays through its generation" );
	Check( oTable.Contains( true, a.b, 2199 ), "to its last second" );
	Check( ! oTable.Contains( true, a.b, 2200 ), "and is gone two generations after" );

	ContactedTable oMixed;
	oMixed.Add( true, a.b, 1000 );
	oMixed.Add( false, Key4( V4( 8, 8, 8, 8 ), k ), 1000 );
	Check( oMixed.Contains( true, a.b, 1000 ), "a table holds an IPv6 address beside an IPv4 one" );
	Check( oMixed.Contains( false, Key4( V4( 8, 8, 8, 8 ), k ), 1000 ), "and the IPv4 address" );
	Check( ! oMixed.Contains( true, b.b, 1000 ), "not an IPv6 address that was not added" );
	Check( ! oMixed.Contains( false, Key4( V4( 1, 1, 1, 1 ), k ), 1000 ), "nor an IPv4 address that was not added" );
	oMixed.Refresh( true, a.b, 1700 );
	Check( oMixed.Contains( true, a.b, 2300 ), "an IPv6 address that sends again stays" );
	Check( ! oMixed.Contains( false, Key4( V4( 8, 8, 8, 8 ), k ), 2300 ), "while the IPv4 address expires" );

	ContactedTable oWrap;
	oWrap.Add( true, a.b, 0xFFFFFF00u );
	Check( oWrap.Contains( true, a.b, 0x00000100u ), "an IPv6 address stays across the clock wrap" );
	Check( ! oWrap.Contains( true, a.b, 0x000005C0u ), "and expires across it" );
}

static void TestStartupPing()
{
	// To an IPv4 neighbour: what the IPv4 port says, whatever the IPv6 port says
	const StartupPing oHub = PlanStartupPing( false, true, false, false );
	Check( oHub.bAddress && oHub.bRelayed,
		"listening on IPv4 only, to an IPv4 hub: the address, and a relayed ping" );
	const StartupPing oLeaf = PlanStartupPing( false, true, false, true );
	Check( oLeaf.bAddress && ! oLeaf.bRelayed,
		"listening on IPv4 only, to an IPv4 leaf: the address, not a relayed ping" );
	const StartupPing oClosedHub = PlanStartupPing( false, false, true, false );
	Check( ! oClosedHub.bAddress && ! oClosedHub.bRelayed,
		"not listening on IPv4, to an IPv4 hub: no address, no relayed ping" );
	const StartupPing oClosedLeaf = PlanStartupPing( false, false, true, true );
	Check( ! oClosedLeaf.bAddress && ! oClosedLeaf.bRelayed,
		"not listening on IPv4, to an IPv4 leaf: no address, no relayed ping" );

	// To an IPv6 neighbour: what the IPv6 port says, whatever the IPv4 port says
	const StartupPing oHub6 = PlanStartupPing( true, false, true, false );
	Check( oHub6.bAddress && oHub6.bRelayed,
		"listening on IPv6 only, to an IPv6 hub: the address, and a relayed ping" );
	const StartupPing oClosedHub6 = PlanStartupPing( true, true, false, false );
	Check( ! oClosedHub6.bAddress && ! oClosedHub6.bRelayed,
		"listening on IPv4 only, to an IPv6 hub: no address, no relayed ping" );
	const StartupPing oLeaf6 = PlanStartupPing( true, false, true, true );
	Check( oLeaf6.bAddress && ! oLeaf6.bRelayed,
		"listening on IPv6 only, to an IPv6 leaf: the address, not a relayed ping" );
	const StartupPing oClosedLeaf6 = PlanStartupPing( true, true, false, true );
	Check( ! oClosedLeaf6.bAddress && ! oClosedLeaf6.bRelayed,
		"listening on IPv4 only, to an IPv6 leaf: no address, no relayed ping" );

	// Listening in both families, or in neither: the same answer for either neighbour
	const StartupPing oBoth4 = PlanStartupPing( false, true, true, false );
	Check( oBoth4.bAddress && oBoth4.bRelayed, "listening in both families, to an IPv4 hub: the address, and a relayed ping" );
	const StartupPing oBoth6 = PlanStartupPing( true, true, true, false );
	Check( oBoth6.bAddress && oBoth6.bRelayed, "listening in both families, to an IPv6 hub: the address, and a relayed ping" );
	const StartupPing oNone4 = PlanStartupPing( false, false, false, false );
	Check( ! oNone4.bAddress && ! oNone4.bRelayed, "listening in neither family, to an IPv4 hub: no address, no relayed ping" );
	const StartupPing oNone6 = PlanStartupPing( true, false, false, false );
	Check( ! oNone6.bAddress && ! oNone6.bRelayed, "listening in neither family, to an IPv6 hub: no address, no relayed ping" );
}

// The transports in the order FirewalledOnAuto takes them: IPv4 TCP, IPv4 UDP, IPv6 TCP, IPv6 UDP
static bool FirewalledWith(int nCheck, unsigned nOpen)
{
	return FirewalledOnAuto( nCheck, ( nOpen & 1 ) != 0, ( nOpen & 2 ) != 0, ( nOpen & 4 ) != 0, ( nOpen & 8 ) != 0 );
}

static void TestFirewalledOnAuto()
{
	const unsigned kTCP = 1, kUDP = 2, kTCP6 = 4, kUDP6 = 8, kAll = 15;

	Check( ! FirewalledWith( CHECK_BOTH, kTCP | kUDP ), "both: open with IPv4 TCP and UDP open" );
	Check( FirewalledWith( CHECK_BOTH, kTCP ), "both: firewalled with IPv4 UDP closed" );
	Check( FirewalledWith( CHECK_BOTH, kUDP ), "both: firewalled with IPv4 TCP closed" );
	Check( FirewalledWith( CHECK_BOTH, kTCP6 | kUDP6 ), "both: the IPv6 transports do not count" );
	Check( FirewalledWith( CHECK_BOTH, kTCP | kUDP6 ), "both: IPv6 UDP does not stand in for IPv4 UDP" );

	const struct { int nCheck; unsigned nTransport; const char* pszOpen; const char* pszClosed; } pOne[] = {
		{ CHECK_TCP, kTCP, "tcp: open with IPv4 TCP open", "tcp: firewalled with IPv4 TCP closed" },
		{ CHECK_UDP, kUDP, "udp: open with IPv4 UDP open", "udp: firewalled with IPv4 UDP closed" },
		{ CHECK_TCP6, kTCP6, "tcp6: open with IPv6 TCP open", "tcp6: firewalled with IPv6 TCP closed" },
		{ CHECK_UDP6, kUDP6, "udp6: open with IPv6 UDP open", "udp6: firewalled with IPv6 UDP closed" },
	};
	for ( size_t i = 0; i < sizeof( pOne ) / sizeof( pOne[ 0 ] ); ++i )
	{
		Check( ! FirewalledWith( pOne[ i ].nCheck, pOne[ i ].nTransport ), pOne[ i ].pszOpen );
		Check( FirewalledWith( pOne[ i ].nCheck, kAll & ~pOne[ i ].nTransport ), pOne[ i ].pszClosed );
	}

	Check( FirewalledWith( CHECK_IP, kAll ), "ip: no transport answers an address check" );
	Check( FirewalledWith( CHECK_IP6, kAll ), "ip6: no transport answers an address check" );
}

int main()
{
	TestOutsideV4();
	TestOutsideV6();
	TestContactedTable();
	TestFalsePositives();
	TestProof();
	TestPingSent();
	TestAcceptRelayedPong();
	TestRelayRoundWithoutProof();
	TestRelayRoundRenewal();
	TestRelayRoundRenewalRules();
	TestRelayRoundWrap();
	TestPingSentWrap();
	TestContactedTableFamilies();
	TestFirewalledOnAuto();
	TestStartupPing();
	if ( g_nFailed )
	{
		std::printf( "reachability: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "reachability: all %d checks passed\n", g_nChecks );
	return 0;
}
