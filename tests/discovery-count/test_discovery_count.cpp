//
// test_discovery_count.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// The rules DiscoveryCount.h holds, through its public interface:
//   1. With G1 off, the list needs no G1 service, whatever the default list holds.
//   2. With G1 on, it needs 3 G1 services, or fewer when the default list holds fewer.
//   3. Enough: at least 1 web cache, 5 G2 services, 2 server.met files, 1 DC++ hub list,
//      and the G1 services rule 1 or 2 asks for.
//   4. A default list's G1 services are its "1" and "M" lines and its "U" lines that name a
//      uhc: host cache, each address once, read the way AddDefaults() reads the file.
//   5. The shipped Data/DefaultServices.dat holds 2 G1 services, and a list holding its
//      services is enough with G1 on.
//   6. A G1 line of rule 4 that a blocked address is part of, ignoring case, is not counted.
//   7. A default G1 service is an address of a "1" or "M" line, or of a "U" line that names a
//      uhc: host cache, ignoring case.
//   8. A default G1 service that reached the failure limit stays listed while removing it
//      would leave fewer G1 services than the list needs.
//   9. Both shipped G1 web caches are defaults, and with one blocked the list needs one.
//  10. Every line the count of rule 4 includes is a default G1 service of rule 7.
//  11. While a kept service fails, the default G1 services are added again when the list holds
//      fewer G1 services than it needs, and not again while that same shortage lasts.
//  12. The services added are those of rule 4, with their codes, and no others.
//  13. A web cache with an http:// and an https:// line for the same network is one service, and a
//      blocked web address blocks both, as CDiscoveryServices::Add() has it.
// Run from the repository root, as tests/run.sh does, so the shipped list is found.

#include "DiscoveryCount.h"

#include <cstdio>
#include <cstring>
#include <vector>

static int g_nChecks = 0;
static int g_nFailed = 0;

static void CheckInt(int nGot, int nWant, const char* pszWhat)
{
	++g_nChecks;
	if ( nGot == nWant )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s: got %d, want %d\n", pszWhat, nGot, nWant );
}

static void CheckBool(bool bGot, bool bWant, const char* pszWhat)
{
	++g_nChecks;
	if ( bGot == bWant )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s: got %s, want %s\n", pszWhat, bGot ? "true" : "false", bWant ? "true" : "false" );
}

static int CountText(const char* pszText)
{
	return DiscoveryCount::CountDefaultG1( pszText, std::strlen( pszText ) );
}

// A list at every threshold: 1 web cache, 2 server.met, 1 DC++ hub list, 2 G1, 5 G2.
static DiscoveryCount::Counts AtThresholds()
{
	DiscoveryCount::Counts oCounts = { 1, 2, 1, 2, 5 };
	return oCounts;
}

static void TestG1Required()
{
	using DiscoveryCount::G1Required;

	CheckInt( G1Required( false, 0 ), 0, "G1 off, default list without G1" );
	CheckInt( G1Required( false, 2 ), 0, "G1 off, default list with 2 G1" );
	CheckInt( G1Required( false, 10 ), 0, "G1 off, default list with 10 G1" );

	CheckInt( G1Required( true, 0 ), 0, "G1 on, default list without G1" );
	CheckInt( G1Required( true, 1 ), 1, "G1 on, default list with 1 G1" );
	CheckInt( G1Required( true, 2 ), 2, "G1 on, default list with 2 G1" );
	CheckInt( G1Required( true, 3 ), 3, "G1 on, default list with 3 G1" );
	CheckInt( G1Required( true, 10 ), 3, "G1 on, default list with 10 G1" );
}

static void TestEnough()
{
	using DiscoveryCount::Counts;
	using DiscoveryCount::Enough;

	CheckBool( Enough( AtThresholds(), 2 ), true, "every count at its threshold" );
	CheckBool( Enough( AtThresholds(), 0 ), true, "no G1 required" );

	Counts oCounts = AtThresholds();
	oCounts.nWebCache = 0;
	CheckBool( Enough( oCounts, 0 ), false, "no web cache" );

	oCounts = AtThresholds();
	oCounts.nServerMet = 1;
	CheckBool( Enough( oCounts, 0 ), false, "1 server.met" );

	oCounts = AtThresholds();
	oCounts.nDCHubList = 0;
	CheckBool( Enough( oCounts, 0 ), false, "no DC++ hub list" );

	oCounts = AtThresholds();
	oCounts.nG2 = 4;
	CheckBool( Enough( oCounts, 0 ), false, "4 G2 services" );

	oCounts = AtThresholds();
	oCounts.nG1 = 1;
	CheckBool( Enough( oCounts, 2 ), false, "1 G1 service, 2 required" );
	CheckBool( Enough( oCounts, 0 ), true, "1 G1 service, none required" );

	oCounts = AtThresholds();
	oCounts.nG1 = 0;
	CheckBool( Enough( oCounts, 0 ), true, "no G1 service, none required" );
	CheckBool( Enough( oCounts, 3 ), false, "no G1 service, 3 required" );
}

static void TestCountDefaultG1()
{
	CheckInt( CountText( "" ), 0, "empty text" );
	CheckInt( CountText( "1 http://g1.example.com/gwc.php\n" ), 1, "a G1 web cache" );
	CheckInt( CountText( "M http://multi.example.com/gwc.php\n" ), 1, "a multi-network web cache" );
	CheckInt( CountText( "U uhc:uhc.example.com:6346\n" ), 1, "a G1 UDP host cache" );
	CheckInt( CountText( "U UHC:uhc.example.com:6346\n" ), 1, "a G1 UDP host cache, upper case" );
	CheckInt( CountText( "U ukhl:ukhl.example.com:6346\n" ), 0, "a G2 UDP known hub list" );
	CheckInt( CountText( "U gnutella1:host:host.example.com:6346\n" ), 0, "a G1 TCP bootstrap" );
	CheckInt( CountText( "2 http://g2.example.com/gwc.php\n" ), 0, "a G2 web cache" );
	CheckInt( CountText( "D http://example.com/server.met\n" ), 0, "a server.met" );
	CheckInt( CountText( "C http://example.com/hublist.xml.bz2\n" ), 0, "a DC++ hub list" );
	CheckInt( CountText( "X http://g1.example.com/gwc.php\n" ), 0, "a banned address" );
	CheckInt( CountText( "# 1 http://g1.example.com/gwc.php\n" ), 0, "a comment" );
	CheckInt( CountText( "1\n1 \n" ), 0, "a G1 code with no address" );

	CheckInt( CountText( "1 http://a.example.com/gwc.php\r\n"
						 "\r\n"
						 "  M http://b.example.com/gwc.php  \r\n"
						 "\tU uhc:c.example.com:6346\r\n" ), 3, "CRLF lines and surrounding blanks" );

	CheckInt( CountText( "1 http://a.example.com/gwc.php\n"
						 "M HTTP://A.EXAMPLE.COM/gwc.php\n"
						 "1 http://b.example.com/gwc.php\n" ), 2, "the same address listed twice" );

	CheckInt( CountText( "1 http://a.example.com/gwc.php\n"
						 "1 http://b.example.com/gwc.php" ), 1, "a last line with no newline" );
}

static void TestShippedList()
{
	std::vector< char > oText;
	if ( std::FILE* pFile = std::fopen( "Data/DefaultServices.dat", "rb" ) )
	{
		char szBlock[ 4096 ];
		for ( size_t nRead ; ( nRead = std::fread( szBlock, 1, sizeof( szBlock ), pFile ) ) > 0 ; )
			oText.insert( oText.end(), szBlock, szBlock + nRead );
		std::fclose( pFile );
	}
	++g_nChecks;
	if ( oText.empty() )
	{
		++g_nFailed;
		std::printf( "FAIL: cannot read Data/DefaultServices.dat; run from the repository root\n" );
		return;
	}

	const int nDefaultG1 = DiscoveryCount::CountDefaultG1( oText.data(), oText.size() );
	CheckInt( nDefaultG1, 2, "G1 services in the shipped default list" );

	// The shipped list by hand: 13 G2 and 2 G1 web caches, 3 server.met, 2 DC++ hub lists.
	const DiscoveryCount::Counts oShipped = { 15, 3, 2, 2, 13 };
	CheckBool( DiscoveryCount::Enough( oShipped, DiscoveryCount::G1Required( true, 2 ) ), true,
		"the shipped services, G1 on" );
	CheckBool( DiscoveryCount::Enough( oShipped, DiscoveryCount::G1Required( false, 2 ) ), true,
		"the shipped services, G1 off" );

	// Rule 9: both shipped G1 web caches are G1 defaults, and blocking one leaves one to need.
	CheckBool( DiscoveryCount::IsDefaultG1Service( oText.data(), oText.size(), "http://gweb4.4octets.co.uk/" ), true,
		"the first shipped G1 web cache is a default" );
	CheckBool( DiscoveryCount::IsDefaultG1Service( oText.data(), oText.size(), "http://gweb4.4octets.co.uk/gwc.php" ), true,
		"the second shipped G1 web cache is a default" );
	const int nUnblocked = DiscoveryCount::CountDefaultG1( oText.data(), oText.size(), { "gweb4.4octets.co.uk/gwc.php" } );
	CheckInt( nUnblocked, 1, "G1 services in the shipped list with one blocked" );
	const DiscoveryCount::Counts oOneLeft = { 14, 3, 2, 1, 13 };
	CheckBool( DiscoveryCount::Enough( oOneLeft, DiscoveryCount::G1Required( true, nUnblocked ) ), true,
		"the shipped services with one G1 web cache blocked, G1 on" );
}

static int CountBlocked(const char* pszText, const std::vector< const char* >& oBlocked)
{
	return DiscoveryCount::CountDefaultG1( pszText, std::strlen( pszText ), oBlocked );
}

// Rule 6: a default G1 service whose address contains a blocked address, ignoring case, is not
// counted, since CDiscoveryServices::Add() would refuse it.
static void TestBlockedDefaults()
{
	const char* pszTwo = "1 http://a.example.com/gwc.php\n"
						 "M http://b.example.com/gwc.php\n";
	CheckInt( CountBlocked( pszTwo, {} ), 2, "no blocked address" );
	CheckInt( CountBlocked( pszTwo, { "http://a.example.com/gwc.php" } ), 1, "a G1 web cache blocked by its own address" );
	CheckInt( CountBlocked( pszTwo, { "b.example.com" } ), 1, "a multi-network web cache blocked by part of its address" );
	CheckInt( CountBlocked( pszTwo, { "A.EXAMPLE.COM" } ), 1, "a block in another case" );
	CheckInt( CountBlocked( pszTwo, { "example.com" } ), 0, "one block for both" );
	CheckInt( CountBlocked( pszTwo, { "c.example.com", "http://example.org/" } ), 2, "blocks that match neither" );
	CheckInt( CountBlocked( "1 http://a.example.com/gwc.php\n"
							"1 HTTP://A.EXAMPLE.COM/gwc.php\n"
							"1 http://b.example.com/gwc.php\n", { "b.example" } ), 1,
		"a blocked one beside the same address listed twice" );

	const char* pszHostCaches = "U uhc:a.example.com:6346\n"
								"U uhc:b.example.com:6346\n";
	CheckInt( CountBlocked( pszHostCaches, {} ), 2, "two UDP host caches, no blocked address" );
	CheckInt( CountBlocked( pszHostCaches, { "a.example.com" } ), 1, "a UDP host cache blocked by part of its address" );
	CheckInt( CountBlocked( pszHostCaches, { "UHC:B.EXAMPLE.COM:6346" } ), 1, "a UDP host cache blocked in another case" );
	CheckInt( CountBlocked( pszHostCaches, { "example.com" } ), 0, "one block for both UDP host caches" );
}

// Rule 13: one web cache at http:// and https://
static void TestBothSchemes()
{
	CheckInt( CountBlocked( "1 http://a.example.com/gwc.php\n1 https://a.example.com/gwc.php\n", {} ), 1, "one web cache at http and https" );
	CheckInt( CountBlocked( "1 http://a.example.com/gwc.php\n1 https://b.example.com/gwc.php\n", {} ), 2, "two web caches, one at https" );
	CheckInt( CountBlocked( "1 https://a.example.com/gwc.php\n", { "http://a.example.com/gwc.php" } ), 0, "an https web cache blocked at http" );
	CheckInt( CountBlocked( "1 http://a.example.com/gwc.php\n", { "https://a.example.com/" } ), 0, "an http web cache blocked at https" );
	CheckInt( CountBlocked( "1 https://a.example.com/gwc.php\n", { "http://example.com/" } ), 1, "a blocked host of another name" );
	CheckInt( CountBlocked( "2 https://a.example.com/gwc.php\n1 http://a.example.com/gwc.php\n", {} ), 1, "a G1 web cache after its https form for G2" );
	CheckInt( CountBlocked( "1 http://a.example.com/gwc.php\n2 https://a.example.com/gwc.php\n", {} ), 1, "a G1 web cache before its https form for G2" );
}

// Rule 7: whether an address is a G1 service of the default list.
static void TestIsDefaultG1Service()
{
	const char* pszList = "1 http://a.example.com/gwc.php\n"
						  "M http://b.example.com/gwc.php\n"
						  "2 http://c.example.com/gwc.php\n"
						  "X http://d.example.com/gwc.php\n"
						  "# 1 http://e.example.com/gwc.php\n"
						  "U uhc:f.example.com:6346\n"
						  "U UHC:g.example.com:6346\n"
						  "U ukhl:h.example.com:6346\n"
						  "U gnutella1:host:i.example.com:6346\n"
						  "D uhc:j.example.com:6346\n";
	const size_t nLength = std::strlen( pszList );
	using DiscoveryCount::IsDefaultG1Service;
	CheckBool( IsDefaultG1Service( pszList, nLength, "http://a.example.com/gwc.php" ), true, "a G1 line" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "http://b.example.com/gwc.php" ), true, "a multi-network line" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "HTTP://A.example.com/GWC.php" ), true, "another case" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "http://c.example.com/gwc.php" ), false, "a G2 line" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "http://d.example.com/gwc.php" ), false, "a banned line" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "http://e.example.com/gwc.php" ), false, "a comment" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "http://a.example.com/" ), false, "part of a listed address" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "http://a.example.com/gwc.php/x" ), false, "a listed address with more after it" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "uhc:f.example.com:6346" ), true, "a UDP host cache" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "UHC:F.Example.com:6346" ), true, "a UDP host cache in another case" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "uhc:g.example.com:6346" ), true, "a UDP host cache listed in upper case" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "uhc:f.example.com" ), false, "a UDP host cache without its port" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "ukhl:h.example.com:6346" ), false, "a G2 UDP known hub list" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "gnutella1:host:i.example.com:6346" ), false, "a U line that is no UDP host cache" );
	CheckBool( IsDefaultG1Service( pszList, nLength, "uhc:j.example.com:6346" ), false, "a uhc: address on a server.met line" );
}

// Rule 10: each line of a sample list, with whether the count includes it and whether it is a
// default G1 service. Every line counted is a default G1 service.
static void TestCountedAreDefaults()
{
	struct Line
	{
		const char* pszLine;
		const char* pszAddress;
		int nCounted;
		bool bDefault;
	};
	const Line pLines[] =
	{
		{ "1 http://a.example.com/gwc.php\n",			"http://a.example.com/gwc.php",			1, true },
		{ "M http://b.example.com/gwc.php\n",			"http://b.example.com/gwc.php",			1, true },
		{ "U uhc:c.example.com:6346\n",				"uhc:c.example.com:6346",				1, true },
		{ "U Uhc:d.example.com:6346\n",				"uhc:d.example.com:6346",				1, true },
		{ "2 http://e.example.com/gwc.php\n",			"http://e.example.com/gwc.php",			0, false },
		{ "U ukhl:f.example.com:6346\n",				"ukhl:f.example.com:6346",				0, false },
		{ "U gnutella1:host:g.example.com:6346\n",		"gnutella1:host:g.example.com:6346",	0, false },
		{ "U gnutella2:host:h.example.com:6346\n",		"gnutella2:host:h.example.com:6346",	0, false },
		{ "D http://i.example.com/server.met\n",		"http://i.example.com/server.met",		0, false },
		{ "C http://j.example.com/hublist.xml.bz2\n",	"http://j.example.com/hublist.xml.bz2",	0, false },
		{ "X uhc:k.example.com:6346\n",				"uhc:k.example.com:6346",				0, false },
		{ "U uhc.example.com:6346\n",				"uhc.example.com:6346",					0, false },
		{ "U uh\n",									"uh",									0, false },
	};
	for ( const Line& oLine : pLines )
	{
		const size_t nLength = std::strlen( oLine.pszLine );
		const int nCounted = CountText( oLine.pszLine );
		const bool bDefault = DiscoveryCount::IsDefaultG1Service( oLine.pszLine, nLength, oLine.pszAddress );
		CheckInt( nCounted, oLine.nCounted, oLine.pszAddress );
		CheckBool( bDefault, oLine.bDefault, oLine.pszAddress );
		if ( nCounted != 0 )
			CheckBool( bDefault, true, "a counted line is a default G1 service" );
	}
}

// Rule 8: a default G1 service that reaches the failure limit stays listed while removing it
// would leave fewer G1 services than the list needs, since the defaults would be added again.
static void TestKeepFailing()
{
	CheckBool( DiscoveryCount::KeepFailing( true, 2, 2 ), true, "a default, two listed, two needed" );
	CheckBool( DiscoveryCount::KeepFailing( true, 3, 3 ), true, "a default, three listed, three needed" );
	CheckBool( DiscoveryCount::KeepFailing( true, 1, 1 ), true, "a default, the only one listed and needed" );
	CheckBool( DiscoveryCount::KeepFailing( true, 3, 2 ), false, "a default, one more listed than needed" );
	CheckBool( DiscoveryCount::KeepFailing( true, 1, 0 ), false, "a default, none needed (G1 off)" );
	CheckBool( DiscoveryCount::KeepFailing( false, 2, 2 ), false, "not a default" );
	CheckBool( DiscoveryCount::KeepFailing( false, 1, 3 ), false, "not a default, the list already short" );
}

// Rule 11: a kept service that fails does not stop a short list from being refilled, and a
// refill that does not help is not repeated at each failure.
static void TestG1Refill()
{
	{
		DiscoveryCount::G1Refill oRefill;
		CheckBool( oRefill.Due( 2, 2 ), false, "two listed, two needed" );
		CheckBool( oRefill.Due( 1, 2 ), true, "one listed, two needed" );
		oRefill.Done( 2, 2 );
		CheckBool( oRefill.Due( 2, 2 ), false, "the other default is back" );
		CheckBool( oRefill.Due( 1, 2 ), true, "one listed again later" );
	}
	{
		DiscoveryCount::G1Refill oRefill;
		CheckBool( oRefill.Due( 1, 3 ), true, "one listed, three needed" );
		oRefill.Done( 1, 3 );
		CheckBool( oRefill.Due( 1, 3 ), false, "the refill added nothing" );
		CheckBool( oRefill.Due( 1, 3 ), false, "the refill added nothing, a failure later" );
		CheckBool( oRefill.Due( 2, 3 ), true, "still short, but one more is listed" );
		oRefill.Done( 2, 3 );
		CheckBool( oRefill.Due( 2, 3 ), false, "that refill added nothing either" );
	}
	{
		DiscoveryCount::G1Refill oRefill;
		CheckBool( DiscoveryCount::KeepFailing( true, 1, 2 ), true, "a default stays in a short list" );
		CheckBool( oRefill.Due( 1, 2 ), true, "and that list is refilled" );
		oRefill.Done( 1, 2 );
		CheckBool( oRefill.Due( 1, 2 ), false, "a refill that added nothing" );
		CheckBool( oRefill.Due( 1, 3 ), true, "one more is needed" );
		oRefill.Done( 1, 2 );
		CheckBool( oRefill.Due( 2, 2 ), false, "the shortage ended without a refill" );
		CheckBool( oRefill.Due( 1, 2 ), true, "the same shortage again, after it ended" );
	}
	{
		DiscoveryCount::G1Refill oRefill;
		CheckBool( oRefill.Due( 1, 3 ), true, "one listed, three needed, a new list" );
		oRefill.Done( 2, 3 );
		CheckBool( oRefill.Due( 2, 3 ), false, "the refill added what it could" );
	}
	{
		DiscoveryCount::G1Refill oRefill;
		CheckBool( oRefill.Due( 1, 0 ), false, "none needed (G1 off)" );
		CheckBool( oRefill.Due( 0, 0 ), false, "none listed, none needed (G1 off)" );
	}
}

// Rule 12
static void TestForEachDefaultG1()
{
	const char* pszList =
		"2 http://g2.example/gwc.php\n"
		"1 http://g1.example/gwc.php\n"
		"D http://ed2k.example/server.met\n"
		"M http://multi.example/gwc.php\r\n"
		"X http://blocked.example/\n"
		"# comment\n";
	std::vector< char > oGot;
	DiscoveryCount::ForEachDefaultG1( pszList, std::strlen( pszList ),
		[&]( char cCode, const char* pszAddress, size_t nAddress )
		{
			oGot.push_back( cCode );
			oGot.push_back( ' ' );
			oGot.insert( oGot.end(), pszAddress, pszAddress + nAddress );
			oGot.push_back( '\n' );
		} );
	oGot.push_back( '\0' );
	CheckBool( std::strcmp( oGot.data(), "1 http://g1.example/gwc.php\nM http://multi.example/gwc.php\n" ) == 0,
		true, "the G1 services of a mixed list, with their codes" );
}

int main()
{
	TestG1Required();
	TestEnough();
	TestCountDefaultG1();
	TestShippedList();
	TestBlockedDefaults();
	TestBothSchemes();
	TestIsDefaultG1Service();
	TestCountedAreDefaults();
	TestKeepFailing();
	TestG1Refill();
	TestForEachDefaultG1();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed == 0 ? 0 : 1;
}
