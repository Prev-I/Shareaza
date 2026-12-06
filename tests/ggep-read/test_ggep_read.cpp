//
// test_ggep_read.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "GGEPRead.h"

#include <cstdio>
#include <vector>

typedef std::vector< uint8_t > Bytes;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat, uint32_t nLength, uint32_t nPosition, int nRequest)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s, length %u, position %u, request %d\n", pszWhat, nLength, nPosition, nRequest );
}

static const uint8_t kUntouched = 0xEE;
static const size_t kSlack = 16;

// The item's data: nLength bytes 1, 2, 3 ... in a buffer of exactly nLength bytes.
static Bytes Item(uint32_t nLength)
{
	Bytes oItem( nLength );
	for ( uint32_t i = 0 ; i < nLength ; ++i )
		oItem[ i ] = static_cast< uint8_t >( 1 + i % 255 );
	return oItem;
}

// Reads from an item of nLength bytes and checks the copied count, the destination's
// first nRequest bytes, and that nothing past them changed.
static void CheckRead(uint32_t nLength, uint32_t nPosition, int nRequest, uint32_t nExpectCopied)
{
	const Bytes oItem = Item( nLength );
	const size_t nWanted = nRequest > 0 ? static_cast< size_t >( nRequest ) : 0;
	Bytes oOut( nWanted + kSlack, kUntouched );

	const uint32_t nCopied = GGEPRead::Read( oItem.empty() ? nullptr : oItem.data(), nLength, nPosition, oOut.data(), nRequest );
	Check( nCopied == nExpectCopied, "copies the expected number of bytes", nLength, nPosition, nRequest );

	bool bData = true;
	for ( size_t i = 0 ; i < nWanted ; ++i )
	{
		const uint8_t nExpect = i < nExpectCopied ? oItem[ nPosition + i ] : 0;
		bData = bData && oOut[ i ] == nExpect;
	}
	Check( bData, "copies the item's bytes and zero-fills the rest of the request", nLength, nPosition, nRequest );

	bool bUntouched = true;
	for ( size_t i = nWanted ; i < oOut.size() ; ++i )
		bUntouched = bUntouched && oOut[ i ] == kUntouched;
	Check( bUntouched, "writes nothing past the request", nLength, nPosition, nRequest );
}

static void TestWithinTheItem()
{
	CheckRead( 10, 0, 4, 4 );
	CheckRead( 10, 6, 4, 4 );
	CheckRead( 10, 0, 10, 10 );
	CheckRead( 1, 0, 1, 1 );
}

static void TestBeyondTheRemainder()
{
	CheckRead( 100, 99, 4, 1 );
	CheckRead( 10, 8, 4, 2 );
	CheckRead( 10, 0, 11, 10 );
	CheckRead( 3, 1, 8, 2 );
	CheckRead( 5, 4, 1000, 1 );
}

static void TestAtOrPastTheEnd()
{
	CheckRead( 10, 10, 1, 0 );
	CheckRead( 10, 10, 4, 0 );
	CheckRead( 10, 11, 4, 0 );
	CheckRead( 10, 0xFFFFFFFFu, 4, 0 );
}

static void TestNonPositiveRequest()
{
	CheckRead( 10, 0, 0, 0 );
	CheckRead( 10, 3, -1, 0 );
	CheckRead( 10, 3, -2147483647 - 1, 0 );
}

static void TestZeroLengthItem()
{
	CheckRead( 0, 0, 1, 0 );
	CheckRead( 0, 0, 8, 0 );
	CheckRead( 0, 0, 0, 0 );

	const uint8_t oTerminated[ 1 ] = { 0 };
	uint8_t nByte = kUntouched;
	const uint32_t nCopied = GGEPRead::Read( oTerminated, 0, 0, &nByte, 1 );
	Check( nCopied == 0 && nByte == 0, "a zero-length item with its terminator reads as zero", 0, 0, 1 );
}

// Consecutive reads that advance by the returned count stop at the end of the item.
static void TestConsecutiveReads()
{
	const uint32_t nLength = 14;
	const Bytes oItem = Item( nLength );
	uint32_t nPosition = 0;
	Bytes oAll;
	for ( int nRead = 0 ; nRead < 5 ; ++nRead )
	{
		uint8_t oChunk[ 6 ] = {};
		nPosition += GGEPRead::Read( oItem.data(), nLength, nPosition, oChunk, 6 );
		oAll.insert( oAll.end(), oChunk, oChunk + 6 );
	}
	Check( nPosition == nLength, "consecutive reads advance to the end and no further", nLength, nPosition, 6 );

	bool bData = true;
	for ( size_t i = 0 ; i < oAll.size() ; ++i )
		bData = bData && oAll[ i ] == ( i < nLength ? oItem[ i ] : 0 );
	Check( bData, "consecutive reads return the item's bytes, then zeros", nLength, nPosition, 6 );
}

int main()
{
	TestWithinTheItem();
	TestBeyondTheRemainder();
	TestAtOrPastTheEnd();
	TestNonPositiveRequest();
	TestZeroLengthItem();
	TestConsecutiveReads();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
