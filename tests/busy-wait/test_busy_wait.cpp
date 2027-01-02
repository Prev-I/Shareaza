//
// test_busy_wait.cpp
//
// Copyright (c) Shareaza Development Team, 2027.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// The rules BusyWait.h holds, through its public interface:
//   1. At step 0 the wait is the stated time.
//   2. At the other steps the wait is the one in the checks below.
//   3. With no time stated there is no wait to use.

#include "BusyWait.h"

#include <cstdint>
#include <cstdio>

using BusyWait::Seconds;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(uint32_t nGot, uint32_t nWant, const char* pszWhat)
{
	++g_nChecks;
	if ( nGot == nWant )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s: got %u, want %u\n", pszWhat, unsigned( nGot ), unsigned( nWant ) );
}

int main()
{
	Check( Seconds( 30, 0 ), 30, "30 s, step 0" );
	Check( Seconds( 30, 1 ), 60, "30 s, step 1" );
	Check( Seconds( 30, 3 ), 240, "30 s, step 3" );
	Check( Seconds( 30, 6 ), 1920, "30 s, step 6" );
	Check( Seconds( 30, 7 ), 3600, "30 s, step 7" );
	Check( Seconds( 3600, 0 ), 3600, "3600 s, step 0" );
	Check( Seconds( 3600, 5 ), 3600, "3600 s, step 5" );
	Check( Seconds( 7200, 0 ), 7200, "7200 s, step 0" );
	Check( Seconds( 7200, 5 ), 7200, "7200 s, step 5" );
	Check( Seconds( 0, 0 ), 0, "no time stated, step 0" );
	Check( Seconds( 0, 5 ), 0, "no time stated, step 5" );

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed == 0 ? 0 : 1;
}
