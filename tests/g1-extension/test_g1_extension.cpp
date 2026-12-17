//
// test_g1_extension.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "G1Extension.h"

#include <cstdio>
#include <cstring>
#include <memory>

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s\n", pszWhat );
	std::fflush( stdout );
}

// Measures the extension at the start of a buffer that holds exactly the given bytes,
// allocated on its own so that AddressSanitizer reports any read past its end.
static uint32_t Measure(const char* pszBytes, uint32_t nSize)
{
	std::unique_ptr< uint8_t[] > pData( new uint8_t[ nSize ] );
	std::memcpy( pData.get(), pszBytes, nSize );
	return G1Extension::Length( pData.get(), nSize );
}

int main()
{
	Check( Measure( "abcd\x1C" "efgh", 9 ) == 4, "stops at the separator" );
	Check( Measure( "abcd\0efgh", 9 ) == 4, "stops at a null byte" );
	Check( Measure( "\x1C" "abc", 4 ) == 0, "a separator first gives an empty extension" );
	Check( Measure( "\0abc", 4 ) == 0, "a null byte first gives an empty extension" );
	Check( Measure( "abc\x1C", 4 ) == 3, "a separator as the last byte ends the extension" );
	Check( Measure( "abc\0", 4 ) == 3, "a null byte as the last byte ends the extension" );
	Check( Measure( "abcdefgh", 8 ) == 8, "takes all the bytes when no separator or null byte comes" );
	Check( Measure( "a", 1 ) == 1, "takes a single byte" );
	Check( Measure( "", 0 ) == 0, "nothing remaining gives an empty extension" );

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
