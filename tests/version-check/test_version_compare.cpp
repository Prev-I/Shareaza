// Tests VersionCompare::IsNewer, the order the update check uses to decide whether the
// version it found is newer than the running one. Each case is two version numbers
// written out; the expected answer is the version order as written, not computed.

#include "VersionCompare.h"

#include <cstdio>

typedef unsigned short WORD;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( ! bOK )
	{
		++g_nFailed;
		std::printf( "FAIL: %s\n", pszWhat );
	}
}

// older is strictly older than newer: newer is offered over older, never the other way.
static void Ordered(const WORD (&older)[4], const WORD (&newer)[4], const char* pszWhat)
{
	char szLine[ 160 ];
	std::snprintf( szLine, sizeof( szLine ), "%s: offered when running the older one", pszWhat );
	Check( VersionCompare::IsNewer( older, newer ), szLine );
	std::snprintf( szLine, sizeof( szLine ), "%s: not offered when running the newer one", pszWhat );
	Check( ! VersionCompare::IsNewer( newer, older ), szLine );
	std::snprintf( szLine, sizeof( szLine ), "%s: the older one is not offered over itself", pszWhat );
	Check( ! VersionCompare::IsNewer( older, older ), szLine );
	std::snprintf( szLine, sizeof( szLine ), "%s: the newer one is not offered over itself", pszWhat );
	Check( ! VersionCompare::IsNewer( newer, newer ), szLine );
}

int main()
{
	// Across version lines: the maintenance release, then the first release of the next line.
	{ const WORD a[ 4 ] = { 2, 7, 11, 10 }, b[ 4 ] = { 2, 8, 0, 0 }; Ordered( a, b, "2.7.11.10 -> 2.8.0.0" ); }
	{ const WORD a[ 4 ] = { 2, 9, 0, 9 }, b[ 4 ] = { 2, 10, 0, 0 }; Ordered( a, b, "2.9.0.9 -> 2.10.0.0" ); }
	// Within a line, past a one-digit fourth number.
	{ const WORD a[ 4 ] = { 2, 10, 0, 9 }, b[ 4 ] = { 2, 10, 0, 10 }; Ordered( a, b, "2.10.0.9 -> 2.10.0.10" ); }
	{ const WORD a[ 4 ] = { 2, 7, 11, 9 }, b[ 4 ] = { 2, 7, 11, 10 }; Ordered( a, b, "2.7.11.9 -> 2.7.11.10" ); }
	// A later part never outweighs an earlier one.
	{ const WORD a[ 4 ] = { 2, 7, 11, 99 }, b[ 4 ] = { 2, 8, 0, 0 }; Ordered( a, b, "2.7.11.99 -> 2.8.0.0" ); }
	{ const WORD a[ 4 ] = { 2, 12, 0, 0 }, b[ 4 ] = { 3, 0, 0, 0 }; Ordered( a, b, "2.12.0.0 -> 3.0.0.0" ); }
	{ const WORD a[ 4 ] = { 2, 11, 9, 0 }, b[ 4 ] = { 2, 11, 10, 0 }; Ordered( a, b, "2.11.9.0 -> 2.11.10.0" ); }
	{ const WORD a[ 4 ] = { 2, 7, 11, 255 }, b[ 4 ] = { 2, 7, 11, 256 }; Ordered( a, b, "2.7.11.255 -> 2.7.11.256" ); }

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
