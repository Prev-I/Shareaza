//
// test_external_address.cpp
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

// Tests shareaza/ExternalAddress.h. Expected values: the address classes come from the IANA IPv4
// and IPv6 Special-Purpose Address Registries and RFC 1918; the numbers (two networks of /16,
// 30 minutes, 4 addresses at once, 16 local and 8 held addresses per family) from the rules at
// the top of the header.

#include "ExternalAddress.h"

#include <cstdio>

using namespace ExternalAddress;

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

static AddressV6 V6(uint8_t b0, uint8_t b1, uint8_t b15)
{
	AddressV6 a = {};
	a.b[ 0 ] = b0;
	a.b[ 1 ] = b1;
	a.b[ 15 ] = b15;
	return a;
}

static bool Is(const Result& r, Verdict nVerdict, bool bReplaced)
{
	return r.nVerdict == nVerdict && r.bReplaced == bReplaced;
}

// Public addresses, and reporters in distinct /16 networks.
static const uint32_t A = V4( 81, 2, 69, 160 );
static const uint32_t B = V4( 82, 3, 4, 5 );
static const uint32_t C = V4( 83, 4, 5, 6 );
static const uint32_t D = V4( 84, 5, 6, 7 );
static const uint32_t E = V4( 85, 6, 7, 8 );
static const uint32_t X = V4( 86, 7, 8, 9 );
static const uint32_t N1 = V4( 11, 1, 0, 1 );
static const uint32_t N1b = V4( 11, 1, 200, 2 );	// same /16 as N1
static const uint32_t N2 = V4( 12, 2, 0, 1 );
static const uint32_t N3 = V4( 13, 3, 0, 1 );
static const uint32_t N4 = V4( 14, 4, 0, 1 );
static const uint32_t N5 = V4( 15, 5, 0, 1 );
static const uint32_t N6 = V4( 16, 6, 0, 1 );
static const uint32_t N7 = V4( 17, 7, 0, 1 );
static const uint32_t T0 = 1000;

// A tracker whose current address A is confirmed by a local source.
static Tracker WithLocalA()
{
	Tracker o;
	o.Report( AddressSource::Local, A, 0, 0, T0 );
	return o;
}

static void TestLocal()
{
	Tracker o;
	Check( Is( o.Report( AddressSource::Local, A, 0, 0, T0 ), Verdict::Adopt, false ), "1: a public address from a local source is adopted" );
	Check( o.Confirmed( A ), "1: and confirmed" );
	Check( o.Contains( A ), "1: and in the own list" );
	Check( Is( o.Report( AddressSource::Local, A, 0, A, T0 ), Verdict::Ignore, false ), "1: the same address again changes nothing" );
	Check( Is( o.Report( AddressSource::Local, B, 0, A, T0 ), Verdict::Adopt, true ), "1: another local address replaces a confirmed one at once" );
	Check( o.Confirmed( B ) && ! o.Confirmed( A ), "1: confirmed is per address" );

	Tracker oUnconfirmed;
	oUnconfirmed.Report( AddressSource::Connection, A, N1, 0, T0 );
	Check( Is( oUnconfirmed.Report( AddressSource::Local, A, 0, A, T0 ), Verdict::Ignore, false ), "1: a local source naming the current address keeps it" );
	Check( oUnconfirmed.Confirmed( A ), "1: and confirms it" );
}

static void TestOther()
{
	Tracker o;
	Check( Is( o.Report( AddressSource::Other, A, N1, 0, T0 ), Verdict::Ignore, false ), "2: a report from another source is ignored" );
	Check( ! o.Contains( A ), "2: and leaves no own address" );

	Tracker oA = WithLocalA();
	oA.Report( AddressSource::Other, B, N1, A, T0 );
	Check( Is( oA.Report( AddressSource::Connection, B, N2, A, T0 ), Verdict::Pending, false ), "2: and does not count for its address" );
}

static void TestNotPublic()
{
	const uint32_t pNot[] = {
		V4( 0, 0, 0, 0 ), V4( 10, 1, 2, 3 ), V4( 100, 64, 0, 1 ), V4( 127, 0, 0, 1 ),
		V4( 169, 254, 1, 1 ), V4( 172, 16, 0, 1 ), V4( 192, 168, 1, 2 ), V4( 192, 0, 2, 1 ),
		V4( 224, 0, 0, 1 ), V4( 255, 255, 255, 255 ),
	};
	for ( size_t i = 0; i < sizeof( pNot ) / sizeof( pNot[ 0 ] ); ++i )
	{
		Tracker o;
		Check( o.Report( AddressSource::Local, pNot[ i ], 0, 0, T0 ).nVerdict == Verdict::Ignore, "3: a local address that is not public is ignored" );
		Check( o.Report( AddressSource::Connection, pNot[ i ], N1, 0, T0 ).nVerdict == Verdict::Ignore, "3: a reported address that is not public is ignored" );
		Check( ! o.Contains( pNot[ i ] ) && ! o.Confirmed( pNot[ i ] ), "3: and leaves no trace" );
	}
	Tracker o;
	Check( o.Report( AddressSource::Connection, A, 0, 0, T0 ).nVerdict == Verdict::Ignore, "3: a report without a reporter is ignored" );
	Check( IsPublic( A ) && ! IsPublic( V4( 192, 168, 1, 2 ) ), "3: IsPublic" );
}

static void TestUnknownCurrent()
{
	Tracker o;
	Check( Is( o.Report( AddressSource::Connection, A, N1, 0, T0 ), Verdict::Adopt, false ), "4: with no current address, one report adopts" );
	Check( ! o.Confirmed( A ), "4: unconfirmed" );
	Check( o.Contains( A ), "4: the adopted address is an own address" );

	const uint32_t nLan = V4( 192, 168, 1, 5 );
	Tracker oLan;
	Check( Is( oLan.Report( AddressSource::Connection, A, N1, nLan, T0 ), Verdict::Adopt, false ), "4: a current address that is not public is not replaced as known" );
	Check( oLan.Contains( nLan ), "4: but it stays an own address" );
}

static void TestUnconfirmedReplaced()
{
	Tracker o;
	o.Report( AddressSource::Connection, A, N1, 0, T0 );
	Check( Is( o.Report( AddressSource::Connection, B, N2, A, T0 + 1 ), Verdict::Adopt, false ), "5: an unconfirmed address is replaced by the latest report, not counted as a replacement" );
	Check( ! o.Confirmed( B ), "5: and the new address is unconfirmed" );
	Check( o.Contains( A ) && o.Contains( B ), "5: both were current, both are own addresses" );

	Tracker o2;
	o2.Report( AddressSource::Connection, A, N1, 0, T0 );
	Check( Is( o2.Report( AddressSource::Connection, B, N2, A, T0 + 1 ), Verdict::Adopt, false ), "5: unconfirmed addresses that alternate are not counted as replacements" );
	Check( Is( o2.Report( AddressSource::Connection, A, N1b, B, T0 + 2 ), Verdict::Adopt, false ), "5: either way" );
	Check( ! o2.Confirmed( A ) && ! o2.Confirmed( B ), "5: and neither is confirmed" );

	Tracker o3;
	Check( Is( o3.Report( AddressSource::Connection, A, N1, 0, T0 ), Verdict::Adopt, false ), "5: a first address is adopted" );
	Check( Is( o3.Report( AddressSource::Connection, B, N2, A, T0 + 1 ), Verdict::Adopt, false ), "5: an unconfirmed address that replaces it is not counted yet" );
	Check( Is( o3.Report( AddressSource::Connection, B, N3, B, T0 + 2 ), Verdict::Ignore, true ), "5: the replacement counts once the new address is confirmed" );
	Check( Is( o3.Report( AddressSource::Connection, B, N4, B, T0 + 3 ), Verdict::Ignore, false ), "5: and counts once" );

	Tracker o4;
	o4.Report( AddressSource::Connection, A, N1, 0, T0 );
	o4.Report( AddressSource::Connection, B, N2, A, T0 + 1 );
	Check( Is( o4.Report( AddressSource::Local, B, 0, B, T0 + 2 ), Verdict::Ignore, true ), "5: a local source confirms the replacement" );
}

static void TestConfirmCurrent()
{
	Tracker o;
	o.Report( AddressSource::Connection, A, N1, 0, T0 );
	Check( Is( o.Report( AddressSource::Connection, A, N1b, A, T0 + 1 ), Verdict::Ignore, false ), "6: the current address again from the same /16 is ignored" );
	Check( ! o.Confirmed( A ), "6: and does not confirm it" );
	Check( Is( o.Report( AddressSource::Connection, A, N2, A, T0 + 2 ), Verdict::Ignore, false ), "6: the current address from another /16 is ignored" );
	Check( o.Confirmed( A ), "6: and confirms it" );
}

static void TestConfirmedChange()
{
	Tracker o;
	o.Report( AddressSource::Connection, A, N1, 0, T0 );
	o.Report( AddressSource::Connection, A, N2, A, T0 );
	Check( Is( o.Report( AddressSource::Connection, B, N3, A, T0 + 10 ), Verdict::Pending, false ), "7: one report does not replace a confirmed address" );

	Tracker o2 = WithLocalA();
	Check( Is( o2.Report( AddressSource::Connection, B, N1, A, T0 ), Verdict::Pending, false ), "7: first report pending" );
	Check( Is( o2.Report( AddressSource::Connection, B, N1b, A, T0 + 5 ), Verdict::Pending, false ), "7: a second report from the same /16 stays pending" );
	Check( Is( o2.Report( AddressSource::Connection, B, N2, A, T0 + 1799 ), Verdict::Adopt, true ), "7: a report from another /16 within 30 minutes replaces it" );
	Check( o2.Confirmed( B ), "7: and the new address is confirmed" );

	Tracker o3 = WithLocalA();
	o3.Report( AddressSource::Connection, B, N1, A, T0 );
	Check( Is( o3.Report( AddressSource::Connection, B, N2, A, T0 + 1800 ), Verdict::Pending, false ), "7: a report 30 minutes old does not count" );

	Tracker o4 = WithLocalA();
	o4.Report( AddressSource::Connection, B, N1, A, T0 );
	o4.Report( AddressSource::Connection, B, N1, A, T0 + 1700 );
	Check( Is( o4.Report( AddressSource::Connection, B, N2, A, T0 + 1900 ), Verdict::Adopt, true ), "7: a newer report from the same /16 counts from its own time" );
}

static void TestMovedReport()
{
	Tracker o = WithLocalA();
	o.Report( AddressSource::Connection, B, N1, A, T0 );
	o.Report( AddressSource::Connection, C, N1, A, T0 + 1 );
	Check( Is( o.Report( AddressSource::Connection, B, N2, A, T0 + 2 ), Verdict::Pending, false ), "8: a /16 that reports another address counts only for the newer one" );
	Check( Is( o.Report( AddressSource::Connection, C, N3, A, T0 + 3 ), Verdict::Adopt, true ), "8: it counts for the second" );
}

static void TestSlots()
{
	Tracker o = WithLocalA();
	o.Report( AddressSource::Connection, B, N1, A, T0 );
	o.Report( AddressSource::Connection, C, N2, A, T0 + 1 );
	o.Report( AddressSource::Connection, D, N3, A, T0 + 2 );
	o.Report( AddressSource::Connection, E, N4, A, T0 + 3 );
	Check( Is( o.Report( AddressSource::Connection, B, N5, A, T0 + 4 ), Verdict::Adopt, true ), "9: three other addresses do not displace a pending one" );

	Tracker o2 = WithLocalA();
	o2.Report( AddressSource::Connection, B, N1, A, T0 );
	for ( unsigned i = 0; i < 100; ++i )
		o2.Report( AddressSource::Connection, V4( 90, 1, 0, i ), N2, A, T0 + 1 + i );
	Check( Is( o2.Report( AddressSource::Connection, B, N3, A, T0 + 200 ), Verdict::Adopt, true ), "9: one /16 holds one address at a time" );

	// B is reported again, so C holds the oldest newest report when a fifth address comes.
	Tracker o3 = WithLocalA();
	o3.Report( AddressSource::Connection, B, N1, A, T0 );
	o3.Report( AddressSource::Connection, C, N2, A, T0 + 1 );
	o3.Report( AddressSource::Connection, D, N3, A, T0 + 2 );
	o3.Report( AddressSource::Connection, E, N4, A, T0 + 3 );
	o3.Report( AddressSource::Connection, B, N1b, A, T0 + 4 );
	Check( Is( o3.Report( AddressSource::Connection, X, N5, A, T0 + 5 ), Verdict::Pending, false ), "9: a fifth address is pending" );
	Check( Is( o3.Report( AddressSource::Connection, B, N6, A, T0 + 6 ), Verdict::Adopt, true ), "9: it displaces the address reported least recently, not a newer one" );
	Check( Is( o3.Report( AddressSource::Connection, C, N7, B, T0 + 7 ), Verdict::Pending, false ), "9: the displaced address lost its report" );
}

static void TestReporterCap()
{
	// X keeps the newest 4 of 5 networks; the other 4 then report Z, and X has none left.
	const uint32_t Z = V4( 87, 8, 9, 10 );
	const uint32_t pNet[] = { N1, N2, N3, N4, N5 };
	Tracker o = WithLocalA();
	uint32_t nCurrent = A;
	for ( unsigned i = 0; i < 5; ++i )
	{
		if ( o.Report( AddressSource::Connection, X, pNet[ i ], nCurrent, T0 + i ).nVerdict == Verdict::Adopt )
			nCurrent = X;
	}
	Check( nCurrent == X, "9: five networks confirm an address" );
	for ( unsigned i = 1; i < 5; ++i )
	{
		if ( o.Report( AddressSource::Connection, Z, pNet[ i ], nCurrent, T0 + 10 + i ).nVerdict == Verdict::Adopt )
			nCurrent = Z;
	}
	Check( nCurrent == Z && o.Confirmed( Z ), "9: four of them confirm another" );
	Check( Is( o.Report( AddressSource::Connection, X, N6, Z, T0 + 20 ), Verdict::Pending, false ), "9: an address keeps the reports of 4 networks, the oldest leaves first" );
}

static void TestCurrentKeepsPending()
{
	Tracker o = WithLocalA();
	o.Report( AddressSource::Connection, B, N1, A, T0 );
	Check( Is( o.Report( AddressSource::Connection, A, N2, A, T0 + 1 ), Verdict::Ignore, false ), "10: reports of the current address are ignored" );
	o.Report( AddressSource::Connection, A, N3, A, T0 + 2 );
	Check( Is( o.Report( AddressSource::Connection, B, N4, A, T0 + 3 ), Verdict::Adopt, true ), "10: and keep the reports of a pending address" );
}

static void TestKeptThroughReplacement()
{
	Tracker o;
	o.Report( AddressSource::Connection, A, N1, 0, T0 );
	o.Report( AddressSource::Connection, X, N2, A, T0 + 1 );
	Check( Is( o.Report( AddressSource::Connection, A, N3, X, T0 + 2 ), Verdict::Adopt, true ), "11: an address that was current, reported again, is adopted" );
	Check( o.Confirmed( A ), "11: with its first report it is confirmed" );
}

static void TestWrap()
{
	Tracker o;
	o.Report( AddressSource::Local, A, 0, 0, 0xFFFFFF00u );
	o.Report( AddressSource::Connection, B, N1, A, 0xFFFFFF00u );
	Check( Is( o.Report( AddressSource::Connection, B, N2, A, 0x00000100u ), Verdict::Adopt, true ), "12: reports agree across the clock wrap" );

	Tracker o2;
	o2.Report( AddressSource::Local, A, 0, 0, 0xFFFFFF00u );
	o2.Report( AddressSource::Connection, B, N1, A, 0xFFFFFF00u );
	Check( Is( o2.Report( AddressSource::Connection, B, N2, A, 0x00000700u ), Verdict::Pending, false ), "12: and expire across it" );
}

static void TestNotOwn()
{
	Tracker o = WithLocalA();
	o.Report( AddressSource::Connection, B, N1, A, T0 );
	Check( ! o.Contains( B ), "13: a pending address is not an own address" );
	o.Report( AddressSource::Other, C, N2, A, T0 );
	Check( ! o.Contains( C ), "13: an ignored address is not an own address" );
	Check( ! o.Contains( N1 ) && ! o.Contains( N2 ), "13: a reporter is not an own address" );
}

static void TestLocalRetires()
{
	Tracker o;
	o.Report( AddressSource::Connection, A, N1, 0, T0 );
	o.Report( AddressSource::Connection, A, N2, A, T0 + 1 );
	Check( Is( o.Report( AddressSource::Local, B, 0, A, T0 + 2 ), Verdict::Adopt, true ), "15: a local source replaces an address that reports confirmed" );
	Check( Is( o.Report( AddressSource::Connection, A, N3, B, T0 + 3 ), Verdict::Pending, false ), "15: the reports of the replaced address are dropped" );
	Check( Is( o.Report( AddressSource::Connection, A, N4, B, T0 + 4 ), Verdict::Adopt, true ), "15: newer reports count for it as for any address" );

	Tracker o2;
	o2.Report( AddressSource::Connection, A, N1, 0, T0 );
	o2.Report( AddressSource::Local, B, 0, A, T0 + 1 );
	Check( Is( o2.Report( AddressSource::Connection, A, N2, B, T0 + 2 ), Verdict::Pending, false ), "15: also when the replaced address was not confirmed" );

	Tracker o3 = WithLocalA();
	o3.Report( AddressSource::Connection, C, N1, A, T0 );
	o3.Report( AddressSource::Local, B, 0, A, T0 + 1 );
	Check( Is( o3.Report( AddressSource::Connection, C, N2, B, T0 + 2 ), Verdict::Adopt, true ), "15: the reports of other addresses are kept" );

	Tracker o4 = WithLocalA();
	o4.Report( AddressSource::Connection, B, N1, A, T0 );
	o4.Report( AddressSource::Local, A, 0, A, T0 + 1 );
	Check( Is( o4.Report( AddressSource::Connection, B, N2, A, T0 + 2 ), Verdict::Adopt, true ), "15: a local source naming the current address keeps all reports" );
}

// The own addresses among a.b.c.nFrom to a.b.c.nTo.
static unsigned CountOwn(const Tracker& o, unsigned a, unsigned b, unsigned c, unsigned nFrom, unsigned nTo)
{
	unsigned n = 0;
	for ( unsigned d = nFrom; d <= nTo; ++d )
		n += o.Contains( V4( a, b, c, d ) ) ? 1 : 0;
	return n;
}

static void TestBounds()
{
	// Local addresses: the newest 16; held addresses: the newest 8.
	Tracker o;
	uint32_t nCurrent = 0;
	for ( unsigned i = 0; i < 20; ++i )
	{
		const uint32_t n = V4( 91, 0, 0, i + 1 );
		o.Report( AddressSource::Local, n, 0, nCurrent, T0 );
		nCurrent = n;
	}
	Check( ! o.Contains( V4( 91, 0, 0, 4 ) ), "14: the oldest local addresses leave the list" );
	Check( o.Contains( V4( 91, 0, 0, 5 ) ) && o.Contains( V4( 91, 0, 0, 20 ) ), "14: the newest 16 local addresses stay" );
	Check( CountOwn( o, 91, 0, 0, 1, 20 ) == 16, "14: 16 local addresses" );
	Check( o.OwnV4().Count() == 24u, "14: 16 local and 8 held addresses" );

	Tracker oHeld;
	nCurrent = 0;
	for ( unsigned i = 0; i < 10; ++i )
	{
		const uint32_t n = V4( 92, 0, 0, i + 1 );
		oHeld.Report( AddressSource::Connection, n, V4( 20 + i, 1, 0, 1 ), nCurrent, T0 + i );
		nCurrent = n;
	}
	Check( ! oHeld.Contains( V4( 92, 0, 0, 2 ) ), "14: the oldest held addresses leave the list" );
	Check( oHeld.Contains( V4( 92, 0, 0, 3 ) ) && oHeld.Contains( V4( 92, 0, 0, 10 ) ), "14: the newest 8 held addresses stay" );
	Check( CountOwn( oHeld, 92, 0, 0, 1, 10 ) == 8, "14: 8 held addresses" );
	Check( oHeld.OwnV4().Count() == 8u, "14: no local address was added" );

	// The families are bounded apart.
	AddressV6 oCurrent6 = {};
	for ( unsigned i = 0; i < 20; ++i )
	{
		const AddressV6 a = V6( 0x2A, 0x01, uint8_t( i + 1 ) );
		o.Report( AddressSource::Local, a, oCurrent6 );
		oCurrent6 = a;
	}
	Check( ! o.Contains( V6( 0x2A, 0x01, 4 ) ) && o.Contains( V6( 0x2A, 0x01, 5 ) ), "14: IPv6 addresses keep their own bound" );
	Check( CountOwn( o, 91, 0, 0, 1, 20 ) == 16 && o.OwnV4().Count() == 24u, "14: and leave the IPv4 addresses alone" );

	// The lists filled directly keep the same bounds.
	Tracker oDirect;
	for ( unsigned i = 0; i < 30; ++i )
	{
		oDirect.OwnV4().AddLocal( V4( 192, 168, 0, i + 1 ) );
		oDirect.OwnV4().AddHeld( V4( 10, 0, 0, i + 1 ) );
	}
	Check( oDirect.OwnV4().Count() == 24u, "14: direct additions are bounded" );
	Check( CountOwn( oDirect, 192, 168, 0, 1, 30 ) == 16, "14: 16 local" );
	Check( CountOwn( oDirect, 10, 0, 0, 1, 30 ) == 8, "14: 8 held" );
	Check( oDirect.Contains( V4( 192, 168, 0, 30 ) ) && ! oDirect.Contains( V4( 192, 168, 0, 14 ) ), "14: local, oldest out" );
	Check( oDirect.Contains( V4( 10, 0, 0, 30 ) ) && ! oDirect.Contains( V4( 10, 0, 0, 22 ) ), "14: held, oldest out" );

	// An address added again counts as the newest.
	Tracker oSeen;
	for ( unsigned i = 0; i < 16; ++i )
		oSeen.OwnV4().AddLocal( V4( 192, 168, 0, i + 1 ) );
	for ( unsigned i = 0; i < 8; ++i )
		oSeen.OwnV4().AddHeld( V4( 10, 0, 0, i + 1 ) );
	oSeen.OwnV4().AddLocal( V4( 192, 168, 0, 1 ) );
	oSeen.OwnV4().AddHeld( V4( 10, 0, 0, 1 ) );
	Check( oSeen.OwnV4().Count() == 24u, "14: an address added again is kept once" );
	oSeen.OwnV4().AddLocal( V4( 192, 168, 0, 17 ) );
	oSeen.OwnV4().AddHeld( V4( 10, 0, 0, 9 ) );
	Check( oSeen.Contains( V4( 192, 168, 0, 1 ) ) && ! oSeen.Contains( V4( 192, 168, 0, 2 ) ), "14: local, the address seen least recently leaves first" );
	Check( oSeen.Contains( V4( 10, 0, 0, 1 ) ) && ! oSeen.Contains( V4( 10, 0, 0, 2 ) ), "14: held, the address seen least recently leaves first" );
}

static void TestIPv6()
{
	const AddressV6 oNone = {};
	const AddressV6 a = V6( 0x2A, 0x01, 1 );
	const AddressV6 b = V6( 0x2A, 0x02, 2 );
	Tracker o;
	Check( Is( o.Report( AddressSource::Connection, a, oNone ), Verdict::Ignore, false ), "IPv6: a reported address is ignored" );
	Check( Is( o.Report( AddressSource::Other, a, oNone ), Verdict::Ignore, false ), "IPv6: from any source" );
	Check( ! o.Contains( a ), "IPv6: and leaves no trace" );
	Check( Is( o.Report( AddressSource::Local, a, oNone ), Verdict::Adopt, false ), "IPv6: a public local address is adopted" );
	Check( o.Contains( a ), "IPv6: and is an own address" );
	Check( Is( o.Report( AddressSource::Local, a, a ), Verdict::Ignore, false ), "IPv6: the same address changes nothing" );
	Check( Is( o.Report( AddressSource::Local, b, a ), Verdict::Adopt, true ), "IPv6: another replaces it" );
	Check( Is( o.Report( AddressSource::Local, V6( 0xFE, 0x80, 1 ), b ), Verdict::Ignore, false ), "IPv6: link-local is not public" );
	Check( Is( o.Report( AddressSource::Local, V6( 0xFD, 0x00, 1 ), b ), Verdict::Ignore, false ), "IPv6: unique-local is not public" );
}

// A local address that is not public is an own address, never adopted and never given out as
// an internet address.
static void TestNotPublicV6()
{
	const AddressV6 a = V6( 0x2A, 0x01, 1 );
	const AddressV6 oUnique = V6( 0xFD, 0x00, 1 );
	const AddressV6 oLink = V6( 0xFE, 0x80, 1 );
	Tracker o;
	Check( Is( o.Report( AddressSource::Local, oUnique, a ), Verdict::Ignore, false ), "IPv6 not public: a local one is not adopted" );
	Check( o.Contains( oUnique ), "IPv6 not public: a local one is an own address" );
	Check( o.OwnV6().Count() == 1u, "IPv6 not public: and only an own address" );
	Check( Is( o.Report( AddressSource::Local, oLink, oUnique ), Verdict::Ignore, false ), "IPv6 not public: link-local too" );
	Check( o.Contains( oLink ) && o.OwnV6().Count() == 2u, "IPv6 not public: link-local is an own address" );

	Tracker oOther;
	Check( Is( oOther.Report( AddressSource::Connection, oUnique, a ), Verdict::Ignore, false ), "IPv6 not public: a connection report is ignored" );
	Check( Is( oOther.Report( AddressSource::Other, oLink, a ), Verdict::Ignore, false ), "IPv6 not public: any other report is ignored" );
	Check( ! oOther.Contains( oUnique ) && ! oOther.Contains( oLink ) && oOther.OwnV6().Count() == 0u, "IPv6 not public: and leaves no trace" );

	// The same address of a public host is not touched.
	Tracker oPublic;
	Check( Is( oPublic.Report( AddressSource::Local, a, AddressV6() ), Verdict::Adopt, false ), "IPv6 not public: a public one is adopted" );
	Check( Is( oPublic.Report( AddressSource::Local, oUnique, a ), Verdict::Ignore, false ), "IPv6 not public: the public one stays current" );
	Check( oPublic.Contains( a ) && oPublic.Contains( oUnique ) && oPublic.OwnV6().Count() == 3u, "IPv6 not public: both are own addresses (the public one also held)" );

	// Bounded as the other local addresses.
	Tracker oMany;
	for ( unsigned i = 1; i <= kLocal + 4; ++i )
		oMany.Report( AddressSource::Local, V6( 0xFD, 0x00, uint8_t( i ) ), a );
	Check( oMany.OwnV6().Count() == size_t( 16u ), "IPv6 not public: at most 16 addresses" );
	Check( ! oMany.Contains( V6( 0xFD, 0x00, 1 ) ) && oMany.Contains( V6( 0xFD, 0x00, kLocal + 4 ) ), "IPv6 not public: the one seen least recently leaves first" );
}

// Which own addresses may be given out.
static void TestGiveable()
{
	const AddressV6 a = V6( 0x2A, 0x01, 1 );
	const AddressV6 oUnique = V6( 0xFD, 0x00, 1 );
	const AddressV6 oLink = V6( 0xFE, 0x80, 1 );
	AddressV6 oDoc = V6( 0x20, 0x01, 1 );	// 2001:db8::1, reserved for documentation, not local
	oDoc.b[ 2 ] = 0x0D;
	oDoc.b[ 3 ] = 0xB8;
	Check( Giveable( a, true ), "Giveable: a public internet address" );
	Check( ! Giveable( oUnique, true ), "Giveable: not a unique-local internet address" );
	Check( ! Giveable( oLink, true ), "Giveable: not a link-local internet address" );
	Check( Giveable( oUnique, false ), "Giveable: an address of a local network is not filtered" );
	Check( Giveable( oLink, false ), "Giveable: a link-local address of a local network is not filtered" );
	Check( ! Giveable( V6( 0x00, 0x00, 1 ), true ), "Giveable: not a reserved internet address" );
	Check( ! Giveable( oDoc, true ), "Giveable: not a reserved, non-local internet address" );
	Check( Giveable( oDoc, false ), "Giveable: a reserved address of a local network is not filtered" );
}

static void TestReset()
{
	Tracker o = WithLocalA();
	o.Report( AddressSource::Connection, B, N1, A, T0 );
	o.Reset();
	Check( ! o.Contains( A ) && ! o.Confirmed( A ), "Reset: forgets the address" );
	o.Report( AddressSource::Local, A, 0, 0, T0 );
	Check( Is( o.Report( AddressSource::Connection, B, N2, A, T0 + 1 ), Verdict::Pending, false ), "Reset: forgets all reports" );

	Tracker o2;
	o2.Report( AddressSource::Connection, A, N1, 0, T0 );
	o2.Report( AddressSource::Connection, B, N2, A, T0 + 1 );
	o2.Reset();
	o2.Report( AddressSource::Connection, B, N3, B, T0 + 2 );
	Check( Is( o2.Report( AddressSource::Connection, B, N4, B, T0 + 3 ), Verdict::Ignore, false ), "Reset: forgets a replacement not yet counted" );
}

int main()
{
	TestLocal();
	TestOther();
	TestNotPublic();
	TestUnknownCurrent();
	TestUnconfirmedReplaced();
	TestConfirmCurrent();
	TestConfirmedChange();
	TestMovedReport();
	TestSlots();
	TestReporterCap();
	TestCurrentKeepsPending();
	TestKeptThroughReplacement();
	TestWrap();
	TestNotOwn();
	TestLocalRetires();
	TestBounds();
	TestIPv6();
	TestNotPublicV6();
	TestGiveable();
	TestReset();
	if ( g_nFailed )
	{
		std::printf( "external-address: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "external-address: all %d checks passed\n", g_nChecks );
	return 0;
}
