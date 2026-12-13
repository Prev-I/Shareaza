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
}

int main()
{
	TestG1Required();
	TestEnough();
	TestCountDefaultG1();
	TestShippedList();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed == 0 ? 0 : 1;
}
