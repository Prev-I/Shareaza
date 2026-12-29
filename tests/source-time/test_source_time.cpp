//
// test_source_time.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// The rules SourceTime.h holds, through its public interface:
//   1. A computed time is the delay after now, and never 0, which means no time set.
//   2. A source is due once its time has come. A source with no time set is not.
//   3. A source is active with no time set, once it is due, and up to 15 minutes before.
//   4. The rules hold on both sides of 2^32 ms (49.7 days), where a 32-bit clock wraps.

#include "SourceTime.h"

#include <cstdint>
#include <cstdio>

using namespace SourceTime;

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

static const uint64_t WRAP = 4294967296ull;	// 2^32 ms

// Rules 1 to 3, an hour after the system started
static void TestRules()
{
	Check( After( 3600000, 600000 ) == 4200000, true, "10 minutes after 1 hour" );
	Check( After( 3600000, 0 ) == 3600000, true, "no delay" );
	Check( After( 0, 0 ) != 0, true, "a computed time is not 0" );

	Check( Due( 0, 3600000 ), false, "no time set" );
	Check( Due( 3600001, 3600000 ), false, "1 ms early" );
	Check( Due( 3600000, 3600000 ), true, "on time" );
	Check( Due( 3599999, 3600000 ), true, "1 ms late" );

	Check( Active( 0, 3600000 ), true, "active: no time set" );
	Check( Active( 1, 3600000 ), true, "active: due long ago" );
	Check( Active( 3600000, 3600000 ), true, "active: due now" );
	Check( Active( 4500000, 3600000 ), true, "active: due in 15 minutes" );
	Check( Active( 4500001, 3600000 ), false, "active: due in 15 minutes and 1 ms" );
}

// Rule 4
static void TestWrap()
{
	const uint64_t tBefore = WRAP - 60000;		// 1 minute before
	const uint64_t tRetry = After( tBefore, 600000 );
	Check( tRetry == 4295507296ull, true, "10 minutes after a minute before" );
	Check( Due( tRetry, tBefore ), false, "just stored" );
	Check( Due( tRetry, WRAP - 1 ), false, "1 ms before" );
	Check( Due( tRetry, WRAP + 539999 ), false, "1 ms early, after" );
	Check( Due( tRetry, WRAP + 540000 ), true, "on time, after" );
	Check( Active( tRetry, tBefore ), true, "active: 10 minutes ahead, across" );
	Check( Active( After( tBefore, 3600000 ), tBefore ), false, "active: 1 hour ahead, across" );

	Check( Due( WRAP - 60000, WRAP + 1 ), true, "due before, not tried since" );
	Check( Active( WRAP - 60000, WRAP + 1 ), true, "active: due before, not tried since" );
	Check( After( WRAP - 600000, 600000 ) == 4294967296ull, true, "a time that falls on 2^32" );
	Check( Due( After( WRAP - 600000, 600000 ), WRAP - 1 ), false, "1 ms before 2^32" );
	Check( Due( After( WRAP - 600000, 600000 ), WRAP ), true, "on 2^32" );
	Check( After( WRAP + 1, 600000 ) > After( WRAP - 1, 600000 ), true, "the later time is the larger" );
}

int main()
{
	TestRules();
	TestWrap();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed == 0 ? 0 : 1;
}
