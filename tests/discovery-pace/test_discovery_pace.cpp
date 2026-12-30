//
// test_discovery_pace.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// The rules DiscoveryPace.h holds, through its public interface. They are the proposal of
// https://github.com/gnutella2-community/Shareaza/issues/259, with times in seconds:
//   1. A client with no hub never waits, whatever it asked before and however it ended.
//   2. A leaf that has kept a hub for less than 5 minutes does not wait after a success.
//   3. A leaf that has kept a hub for 5 minutes asks once every 3 hours, counted from its last
//      query, the ones made before it had a hub included. If it never asked, it may ask.
//   4. When the last hub is lost, rule 1 applies at once, and a new hub starts the 5 minutes again.
//   5. With a hub, the wait after a failed query, counted from its start, is 1 minute, and
//      doubles at each failure in a row, up to 3 hours. A success, or the loss of the last hub,
//      ends the row. Failures without a hub do not count.
//   6. A query counts as failed until its success is known.
//   7. The clock may wrap.

#include "DiscoveryPace.h"

#include <cstdio>

using DiscoveryPace::Pace;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bGot, bool bWant, const char* pszWhat)
{
	++g_nChecks;
	if ( bGot == bWant )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s: got %s, want %s\n", pszWhat, bGot ? "true" : "false", bWant ? "true" : "false" );
}

const uint32_t T = 1000000;		// Any start time

static void Query(Pace& oPace, uint32_t tNow, bool bSuccess)
{
	oPace.OnQuery( tNow );
	if ( bSuccess )
		oPace.OnSuccess();
}

// Rule 1
static void TestNoHub()
{
	Pace oPace;
	Check( oPace.MayAsk( T ), true, "a client that just started" );
	oPace.SetLeaf( false, T );
	Query( oPace, T, true );
	Check( oPace.MayAsk( T + 1 ), true, "no hub, a second after a success" );
	for ( int i = 0 ; i < 5 ; ++i )
		Query( oPace, T + 10 * i, false );
	Check( oPace.MayAsk( T + 41 ), true, "no hub, a second after five failures" );
}

// Rules 2 and 3
static void TestLeaf()
{
	{
		Pace oPace;
		Query( oPace, T, true );
		oPace.SetLeaf( true, T + 20 );
		Check( oPace.MayAsk( T + 80 ), true, "a hub for 1 minute" );
		oPace.SetLeaf( true, T + 319 );
		Check( oPace.MayAsk( T + 319 ), true, "a hub for 4 minutes 59 seconds" );
		oPace.SetLeaf( true, T + 320 );
		Check( oPace.MayAsk( T + 320 ), false, "a hub for 5 minutes, asked before it" );
		Check( oPace.MayAsk( T + 1800 ), false, "30 minutes after the query" );
		Check( oPace.MayAsk( T + 10799 ), false, "2 hours 59 minutes 59 seconds after the query" );
		Check( oPace.MayAsk( T + 10800 ), true, "3 hours after the query" );
		Query( oPace, T + 10800, true );
		Check( oPace.MayAsk( T + 12600 ), false, "30 minutes after the second query" );
		Check( oPace.MayAsk( T + 21600 ), true, "3 hours after the second query" );
	}
	{
		Pace oPace;
		oPace.SetLeaf( true, T );
		Check( oPace.MayAsk( T + 7200 ), true, "a hub for 2 hours, never asked" );
		Query( oPace, T + 7200, true );
		Check( oPace.MayAsk( T + 7260 ), false, "a minute after its first query" );
	}
}

// How many queries go out in a day when one a minute is wanted
static void TestDay()
{
	Pace oPace;
	int nQueries = 0;
	for ( uint32_t t = T ; t < T + 24 * 60 * 60 ; t += 60 )
	{
		oPace.SetLeaf( t > T, t );
		if ( ! oPace.MayAsk( t ) )
			continue;
		Query( oPace, t, true );
		++nQueries;
	}
	// One at the start, five in the first 5 minutes with a hub, then seven, one every 3 hours
	Check( nQueries == 13, true, "a leaf with a hub for a day asks 13 times" );
}

// Rule 4
static void TestHubLost()
{
	Pace oPace;
	oPace.SetLeaf( true, T );
	Query( oPace, T + 600, true );
	Check( oPace.MayAsk( T + 660 ), false, "a settled leaf" );
	oPace.SetLeaf( false, T + 661 );
	Check( oPace.MayAsk( T + 661 ), true, "the last hub is lost" );
	oPace.SetLeaf( true, T + 670 );
	Check( oPace.MayAsk( T + 730 ), true, "a new hub for 1 minute" );
	Check( oPace.MayAsk( T + 970 ), false, "the new hub for 5 minutes" );

	Pace oFlap;
	bool bAll = true;
	for ( uint32_t t = T ; t < T + 3000 ; t += 250 )
	{
		oFlap.SetLeaf( true, t );
		Query( oFlap, t, true );
		oFlap.SetLeaf( true, t + 240 );
		bAll = oFlap.MayAsk( t + 240 ) && bAll;
		oFlap.SetLeaf( false, t + 245 );
	}
	Check( bAll, true, "a hub that is lost every 4 minutes" );
}

// Rule 5
static void TestFailures()
{
	Pace oPace;
	oPace.SetLeaf( true, T );
	Query( oPace, T + 10, false );
	Check( oPace.MayAsk( T + 20 ), false, "10 seconds after a failure" );
	Check( oPace.MayAsk( T + 69 ), false, "59 seconds after a failure" );
	Check( oPace.MayAsk( T + 70 ), true, "1 minute after a failure" );
	Query( oPace, T + 70, false );
	Check( oPace.MayAsk( T + 189 ), false, "119 seconds after a second failure" );
	Check( oPace.MayAsk( T + 190 ), true, "2 minutes after a second failure" );
	Query( oPace, T + 190, false );
	Check( oPace.MayAsk( T + 429 ), false, "239 seconds after a third failure" );
	Check( oPace.MayAsk( T + 430 ), true, "4 minutes after a third failure, settled or not" );
	Query( oPace, T + 430, true );
	Check( oPace.MayAsk( T + 730 ), false, "5 minutes after a success, settled" );

	for ( int i = 0 ; i < 40 ; ++i )
		Query( oPace, T + 20000, false );
	Check( oPace.MayAsk( T + 30799 ), false, "40 failures: 2 hours 59 minutes 59 seconds" );
	Check( oPace.MayAsk( T + 30800 ), true, "40 failures: 3 hours" );

	oPace.SetLeaf( false, T + 30800 );
	oPace.SetLeaf( true, T + 30810 );
	Query( oPace, T + 30810, false );
	Check( oPace.MayAsk( T + 30870 ), true, "1 minute after the first failure with a new hub" );

	Pace oOther;
	for ( int i = 0 ; i < 5 ; ++i )
		Query( oOther, T + 10 * i, false );
	oOther.SetLeaf( true, T + 45 );
	Check( oOther.MayAsk( T + 101 ), true, "failures before the hub do not count" );
}

// Rule 6
static void TestNoAnswerYet()
{
	Pace oPace;
	oPace.SetLeaf( true, T );
	oPace.OnQuery( T + 600 );
	Check( oPace.MayAsk( T + 659 ), false, "a query with no answer for 59 seconds" );
	Check( oPace.MayAsk( T + 660 ), true, "a query with no answer for 1 minute" );
	oPace.OnSuccess();
	Check( oPace.MayAsk( T + 670 ), false, "its answer came after 70 seconds" );
	Check( oPace.MayAsk( T + 11400 ), true, "3 hours after that query" );
}

// Rule 7
static void TestClock()
{
	Pace oPace;
	const uint32_t tLate = 0xFFFFFF00u;
	oPace.SetLeaf( true, tLate );
	Query( oPace, tLate, true );
	Check( oPace.MayAsk( tLate + 300 ), false, "5 minutes later, over the end of the clock" );
	Check( oPace.MayAsk( tLate + 10800 ), true, "3 hours later, over the end of the clock" );
}

int main()
{
	TestNoHub();
	TestLeaf();
	TestDay();
	TestHubLost();
	TestFailures();
	TestNoAnswerYet();
	TestClock();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed == 0 ? 0 : 1;
}
