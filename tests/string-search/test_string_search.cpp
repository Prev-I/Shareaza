//
// test_string_search.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// StringSearch::FindNoCase, the search behind _tcsnistr: where the first
// nLength characters of the substring start in the string, ignoring case.

#include "StringSearch.h"

#include <cstdio>

static int g_nChecks = 0;
static int g_nFailed = 0;

// The ASCII part of the client's lower-case table: A to Z become a to z.
struct AsciiLower
{
	wchar_t operator()(wchar_t c) const
	{
		return ( c >= L'A' && c <= L'Z' ) ? (wchar_t)( c + 32 ) : c;
	}
};

// nExpected is the offset of the match in pszString, or -1 for no match.
static void Check(const wchar_t* pszString, const wchar_t* pszSubString, size_t nLength, long nExpected)
{
	const wchar_t* pszFound = StringSearch::FindNoCase( pszString, pszSubString, nLength, AsciiLower() );
	const long nFound = pszFound ? (long)( pszFound - pszString ) : -1;
	++g_nChecks;
	if ( nFound == nExpected )
		return;
	++g_nFailed;
	std::printf( "FAIL: \"%ls\" in \"%ls\", %zu characters: got %ld, expected %ld\n",
		pszSubString, pszString, nLength, nFound, nExpected );
}

int main()
{
	// A match at the start, in the middle and at the end.
	Check( L"cat food", L"cat", 3, 0 );
	Check( L"a cat", L"cat", 3, 2 );
	Check( L"concat", L"cat", 3, 3 );
	Check( L"cat", L"cat", 3, 0 );

	// The first match is returned, also when an earlier start fails part way.
	Check( L"cat cat", L"cat", 3, 0 );
	Check( L"ccat", L"cat", 3, 1 );
	Check( L"cacat", L"cat", 3, 2 );

	// Case is ignored on both sides, the first character included.
	Check( L"A CAT", L"cat", 3, 2 );
	Check( L"a cat", L"CAT", 3, 2 );
	Check( L"Cat", L"cAT", 3, 0 );
	Check( L"xCAT", L"Cat", 3, 1 );

	// Only the first nLength characters of the substring are looked for.
	Check( L"catalog", L"catch", 3, 0 );
	Check( L"dogcatch", L"catalog", 3, 3 );
	Check( L"dog", L"og", 1, 1 );
	Check( L"dog", L"g", 1, 2 );

	// No match when only the first character differs.
	Check( L"bat", L"cat", 3, -1 );
	Check( L"fog", L"dog", 3, -1 );
	Check( L"bat cat", L"cat", 3, 4 );
	Check( L"dog", L"x", 1, -1 );

	// No match when the string ends first.
	Check( L"xyz", L"cat", 3, -1 );
	Check( L"ca", L"cat", 3, -1 );
	Check( L"xxca", L"cat", 3, -1 );

	// A substring shorter than nLength never matches.
	Check( L"cat", L"ca", 3, -1 );
	Check( L"ca", L"ca", 3, -1 );

	// Empty inputs never match.
	Check( L"", L"cat", 3, -1 );
	Check( L"cat", L"", 3, -1 );
	Check( L"cat", L"cat", 0, -1 );
	Check( L"", L"", 0, -1 );

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
