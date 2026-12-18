// Tests VersionCompare::FromFirstDigit and VersionCompare::ReadVersion, which read a release
// name into the four parts the update check compares. The expected parts are the ones written
// in each name, not computed.

#include "VersionCompare.h"

#include <cstdio>
#include <cwchar>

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

static bool Same(const wchar_t* pszA, const wchar_t* pszB)
{
	return pszA && pszB && std::wcscmp( pszA, pszB ) == 0;
}

// The release name as the update check reads it: from its first digit on, then four parts.
static bool Read(const wchar_t* pszName, WORD (&nVersion)[4])
{
	const wchar_t* pszVersion = VersionCompare::FromFirstDigit( pszName );
	return pszVersion && VersionCompare::ReadVersion( pszVersion, nVersion );
}

static void Gives(const wchar_t* pszName, WORD a, WORD b, WORD c, WORD d, const char* pszWhat)
{
	WORD nVersion[ 4 ] = { 9, 9, 9, 9 };
	const bool bRead = Read( pszName, nVersion );
	Check( bRead, pszWhat );
	if ( bRead )
	{
		char szLine[ 160 ];
		std::snprintf( szLine, sizeof( szLine ), "%s: gives %u.%u.%u.%u, not %u.%u.%u.%u", pszWhat,
			a, b, c, d, nVersion[ 0 ], nVersion[ 1 ], nVersion[ 2 ], nVersion[ 3 ] );
		Check( nVersion[ 0 ] == a && nVersion[ 1 ] == b && nVersion[ 2 ] == c && nVersion[ 3 ] == d, szLine );
	}
}

static void GivesNone(const wchar_t* pszName, const char* pszWhat)
{
	WORD nVersion[ 4 ] = {};
	Check( ! Read( pszName, nVersion ), pszWhat );
}

// The update check read the version with "%hu.%hu.%hu.%hu" before. Over every name of up to
// eight characters from "019.x", ReadVersion gives the same four parts wherever that read four
// parts of at most 65535 each, and no version elsewhere.
static void SameAsScanf()
{
	const char szAlphabet[] = "019.x";
	long nNames = 0, nDiffer = 0;
	char szName[ 9 ];
	for ( int nLength = 1 ; nLength <= 8 ; ++nLength )
	{
		long nCount = 1;
		for ( int i = 0 ; i < nLength ; ++i ) nCount *= 5;
		for ( long n = 0 ; n < nCount ; ++n )
		{
			long m = n;
			for ( int i = 0 ; i < nLength ; ++i, m /= 5 ) szName[ i ] = szAlphabet[ m % 5 ];
			szName[ nLength ] = 0;
			unsigned int nScan[ 4 ];
			const bool bScan = std::sscanf( szName, "%u.%u.%u.%u", &nScan[ 0 ], &nScan[ 1 ], &nScan[ 2 ], &nScan[ 3 ] ) == 4 &&
				nScan[ 0 ] <= 65535 && nScan[ 1 ] <= 65535 && nScan[ 2 ] <= 65535 && nScan[ 3 ] <= 65535;
			WORD nVersion[ 4 ] = {};
			const bool bRead = VersionCompare::ReadVersion( szName, nVersion );
			++nNames;
			if ( bRead != bScan || ( bRead && ( nVersion[ 0 ] != nScan[ 0 ] || nVersion[ 1 ] != nScan[ 1 ] ||
				nVersion[ 2 ] != nScan[ 2 ] || nVersion[ 3 ] != nScan[ 3 ] ) ) )
			{
				if ( nDiffer++ < 5 ) std::printf( "  differs: \"%s\"\n", szName );
			}
		}
	}
	Check( nNames > 400000 && nDiffer == 0, "the same parts as the scanf read for every name of the grid" );
}

int main()
{
	// The fork's release names, with and without the tag's "v", and the first release of a line.
	Gives( L"v2.7.11.10-previ.15", 2, 7, 11, 10, "v2.7.11.10-previ.15" );
	Gives( L"2.7.11.10-previ.15", 2, 7, 11, 10, "2.7.11.10-previ.15" );
	Gives( L"2.8.0.0", 2, 8, 0, 0, "2.8.0.0" );
	Gives( L"Shareaza v2.10.0.12", 2, 10, 0, 12, "a word before the version" );
	Gives( L"v2.7.11.65535", 2, 7, 11, 65535, "a part of 65535" );

	// Text after the fourth part is not read.
	Gives( L"2.7.11.10.1", 2, 7, 11, 10, "a fifth part" );
	Gives( L"2.7.11.10 (test)", 2, 7, 11, 10, "text after the version" );

	// FromFirstDigit keeps the name from its first digit, wherever that digit is.
	Check( Same( VersionCompare::FromFirstDigit( L"v2.8.0.0" ), L"2.8.0.0" ), "FromFirstDigit drops the v" );
	Check( Same( VersionCompare::FromFirstDigit( L"r5 2.8.0.0" ), L"5 2.8.0.0" ), "FromFirstDigit stops at the first digit" );
	Check( VersionCompare::FromFirstDigit( L"Shareaza" ) == nullptr, "FromFirstDigit of a name without digits" );
	Check( VersionCompare::FromFirstDigit( L"" ) == nullptr, "FromFirstDigit of an empty name" );
	Check( Same( VersionCompare::FromFirstDigit( L"\x0663.1.1.1" ), L"1.1.1" ), "FromFirstDigit skips a digit that is not ASCII" );

	// Names that give no version.
	GivesNone( L"r5 2.8.0.0", "a digit before the version" );
	GivesNone( L"2.8.0", "three parts" );
	GivesNone( L"v2.8", "two parts" );
	GivesNone( L"2.8.0.-previ.15", "a fourth part without digits" );
	GivesNone( L"2.7.11.65536", "a part of 65536" );
	GivesNone( L"2.70000.0.0", "a part above 65535" );
	GivesNone( L"2.7.11.99999999999999999999", "a part that overflows any integer" );
	GivesNone( L"Shareaza", "no digits" );
	GivesNone( L"", "an empty name" );
	// The "%hu" read before skipped spaces and took a sign before a part. No release name has
	// either, and ReadVersion takes neither.
	GivesNone( L"2. 7.11.10", "a space before a part" );
	GivesNone( L"2.+7.11.10", "a sign before a part" );

	SameAsScanf();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
