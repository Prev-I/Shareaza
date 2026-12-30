//
// test_query_hash.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "QueryHashWord.h"

#include <cstdio>
#include <cwchar>

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(const wchar_t* pszWord, size_t nLength, uint32_t nBits, uint32_t nExpected)
{
	const uint32_t nHash = QueryHash::HashWord( pszWord, nLength, nBits );
	++g_nChecks;
	if ( nHash == nExpected )
		return;
	++g_nFailed;
	std::printf( "FAIL: %zu units", nLength );
	for ( size_t i = 0 ; i < nLength && i < 24 ; ++i )
		std::printf( " %04x", (unsigned)pszWord[ i ] );
	std::printf( ", %u bits: got %u, expected %u\n", (unsigned)nBits, (unsigned)nHash, (unsigned)nExpected );
}

static void CheckDiffers(wchar_t cFirst, wchar_t cSecond)
{
	const uint32_t nFirst = QueryHash::HashWord( &cFirst, 1, 32 );
	const uint32_t nSecond = QueryHash::HashWord( &cSecond, 1, 32 );
	++g_nChecks;
	if ( nFirst != nSecond )
		return;
	++g_nFailed;
	std::printf( "FAIL: %04x and %04x hash alike at 32 bits: %u\n",
		(unsigned)cFirst, (unsigned)cSecond, (unsigned)nFirst );
}

static void CheckAscii(const wchar_t* pszWord, uint32_t nBits, uint32_t nExpected)
{
	Check( pszWord, std::wcslen( pszWord ), nBits, nExpected );
}

static void CheckTable(uint32_t nSize, uint32_t nExpected)
{
	uint32_t nBits = 99;
	++g_nChecks;
	if ( QueryHash::TableBits( nSize, nBits ) && nBits == nExpected )
		return;
	++g_nFailed;
	std::printf( "FAIL: a table of %u slots: got %u bits, expected %u\n",
		(unsigned)nSize, (unsigned)nBits, (unsigned)nExpected );
}

static void CheckNoTable(uint32_t nSize)
{
	uint32_t nBits = 99;
	++g_nChecks;
	if ( ! QueryHash::TableBits( nSize, nBits ) && nBits == 99 )
		return;
	++g_nFailed;
	std::printf( "FAIL: a table of %u slots is taken, with %u bits\n", (unsigned)nSize, (unsigned)nBits );
}

static void CheckTrue(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s\n", pszWhat );
}

// QRP and the Gnutella2 draft of 2003 number the parts of a patch from 1 to their total.
static void TestPatchParts()
{
	QueryHash::PatchParts oParts;
	CheckTrue( oParts.Take( 1, 1 ), "a patch of one part" );
	CheckTrue( oParts.Take( 1, 1 ), "another patch of one part" );

	CheckTrue( oParts.Take( 1, 3 ), "part 1 of 3" );
	CheckTrue( oParts.Take( 2, 3 ), "part 2 of 3" );
	CheckTrue( oParts.Take( 3, 3 ), "part 3 of 3" );
	CheckTrue( oParts.Take( 1, 2 ), "part 1 of the next patch" );
	CheckTrue( oParts.Take( 2, 2 ), "part 2 of the next patch" );

	bool bAll = true;
	for ( int nPart = 1 ; nPart <= 255 ; ++nPart )
		bAll = oParts.Take( (uint8_t)nPart, 255 ) && bAll;
	CheckTrue( bAll, "the longest patch" );
	CheckTrue( oParts.Take( 1, 1 ), "a patch after the longest one" );

	CheckTrue( oParts.Take( 1, 3 ), "part 1 of a patch that does not end" );
	CheckTrue( oParts.Take( 1, 2 ), "a new patch in its place" );
	CheckTrue( oParts.Take( 2, 2 ), "the end of the new patch" );

	CheckTrue( ! oParts.Take( 0, 1 ), "there is no part 0" );
	CheckTrue( ! oParts.Take( 0, 0 ), "there is no patch of 0 parts" );
	CheckTrue( ! oParts.Take( 3, 2 ), "there is no part 3 of 2" );
	CheckTrue( ! oParts.Take( 2, 2 ), "a patch starts with part 1" );

	CheckTrue( oParts.Take( 1, 3 ), "a patch starts after the refused parts" );
	CheckTrue( ! oParts.Take( 3, 3 ), "part 3 does not follow part 1" );

	oParts.Take( 1, 3 );
	CheckTrue( ! oParts.Take( 2, 4 ), "the total stays the same" );

	oParts.Take( 1, 3 );
	oParts.Clear();
	CheckTrue( ! oParts.Take( 2, 3 ), "a cleared patch does not go on" );
	CheckTrue( oParts.Take( 1, 3 ), "a patch starts after a cleared one" );
}

// zlib's compressBound() gives the size of data that does not compress: 131125 bytes for
// 131072, a table of 1048576 slots at one bit each, and 45 for 32, one of 256 slots.
static void TestMaxPatchBytes()
{
	CheckTrue( QueryHash::MaxPatchBytes( 131072 ) >= 131125, "a patch of 131072 bytes that does not compress" );
	CheckTrue( QueryHash::MaxPatchBytes( 32 ) >= 45, "a patch of 32 bytes that does not compress" );
}

static void CheckParts(uint32_t nPatch, uint32_t nBytes, uint32_t nCount)
{
	const uint32_t nGotBytes = QueryHash::PartBytes( nPatch );
	const uint32_t nGotCount = QueryHash::PartCount( nPatch );
	++g_nChecks;
	if ( nGotBytes == nBytes && nGotCount == nCount )
		return;
	++g_nFailed;
	std::printf( "FAIL: a patch of %u bytes: got %u parts of %u bytes, expected %u of %u\n",
		(unsigned)nPatch, (unsigned)nGotCount, (unsigned)nGotBytes, (unsigned)nCount, (unsigned)nBytes );
}

// Shareaza's parts hold 1024 bytes. 131125 bytes is a table of 1048576 slots at one bit
// each that does not compress.
static void TestPartsToSend()
{
	CheckParts( 0, 1024, 0 );
	CheckParts( 1, 1024, 1 );
	CheckParts( 1023, 1024, 1 );
	CheckParts( 1024, 1024, 1 );
	CheckParts( 1025, 1024, 2 );
	CheckParts( 2048, 1024, 2 );
	CheckParts( 131072, 1024, 128 );
	CheckParts( 131125, 1024, 129 );
}

static void TestUpdateSlots()
{
	CheckTrue( QueryHash::PatchSlots( 1048576 ) == 1048576, "a patch counts its table" );
	CheckTrue( QueryHash::PatchSlots( 64 ) == 65536, "the smallest count of a patch" );
	CheckTrue( QueryHash::ResetSlots( 0, 1048576 ) == 1048576, "a first reset counts the new table" );
	CheckTrue( QueryHash::ResetSlots( 1048576, 65536 ) == 1048576, "a reset to a smaller table counts the old one" );
	CheckTrue( QueryHash::ResetSlots( 65536, 1048576 ) == 1048576, "a reset to a larger table counts the new one" );
	CheckTrue( QueryHash::ResetSlots( 0, 64 ) == 65536, "the smallest count of a reset" );
}

const uint32_t kLargest = 16777216;

// WireShare sends at most one update a minute, and Shareaza's updates can be 30 seconds
// apart. A new connection starts with a reset and a patch.
static bool TakesUpdates(uint32_t nSlots, uint32_t nInterval)
{
	QueryHash::UpdateBudget oBudget;
	uint32_t tNow = 1000;
	bool bAll = oBudget.Charge( QueryHash::ResetSlots( 0, nSlots ), tNow );
	for ( const uint32_t tEnd = tNow + 24 * 60 * 60 ; tNow < tEnd ; tNow += nInterval )
		bAll = oBudget.Charge( QueryHash::PatchSlots( nSlots ), tNow ) && bAll;
	return bAll;
}

static void TestBudgetOfARegularNeighbour()
{
	const uint32_t pSizes[] = { 65536, 1048576, 2097152, 8388608 };
	for ( uint32_t nSlots : pSizes )
		CheckTrue( TakesUpdates( nSlots, 30 ), "an update every 30 seconds for a day" );
	CheckTrue( TakesUpdates( kLargest, 60 ), "an update a minute for a day" );
}

static void TestBudgetLimits()
{
	{
		QueryHash::UpdateBudget oBudget;
		bool bAll = true;
		for ( int i = 0 ; i < 4 ; ++i )
			bAll = oBudget.Charge( kLargest, 1000 ) && bAll;
		CheckTrue( bAll, "the budget holds four of the largest table" );
		CheckTrue( ! oBudget.Charge( kLargest, 1000 ), "the budget is used up" );
		CheckTrue( ! oBudget.Charge( kLargest, 1031 ), "31 seconds do not fill one more" );
		CheckTrue( oBudget.Charge( kLargest, 1032 ), "32 seconds fill one more" );
		CheckTrue( ! oBudget.Charge( 65536, 1032 ), "the budget is used up again" );
	}
	{
		QueryHash::UpdateBudget oBudget;
		int nTaken = 0;
		oBudget.Charge( 65536, 1000 );
		while ( nTaken < 10 && oBudget.Charge( kLargest, 1000000 ) )
			++nTaken;
		CheckTrue( nTaken == 4, "a long pause does not raise the budget" );
	}
}

static void TestBudgetClock()
{
	QueryHash::UpdateBudget oBudget;
	for ( int i = 0 ; i < 4 ; ++i )
		oBudget.Charge( kLargest, 0xFFFFFFF0u );
	CheckTrue( ! oBudget.Charge( kLargest, 0xFFFFFFFFu ), "15 seconds later, before the clock wraps" );
	CheckTrue( oBudget.Charge( kLargest, 0x00000010u ), "32 seconds later, after the clock wraps" );
	CheckTrue( oBudget.Charge( kLargest, 5 ), "a clock that goes back fills the budget" );
}

int main()
{
	TestUpdateSlots();
	TestBudgetOfARegularNeighbour();
	TestBudgetLimits();
	TestBudgetClock();
	TestPatchParts();
	TestMaxPatchBytes();
	TestPartsToSend();

	// Expected values: the QRP test vectors published with LimeWire, as kept in
	// gtk-gnutella's src/core/qrp.c, test_hash(). Its non-ASCII cases are listed there
	// as code points; qrp_hashcode() hashes one above U+FFFF as its two UTF-16 surrogates,
	// so U+10400 is D801 DC00 here.
	CheckAscii( L"", 13, 0 );
	CheckAscii( L"eb", 13, 6791 );
	CheckAscii( L"ebc", 13, 7082 );
	CheckAscii( L"ebck", 13, 6698 );
	CheckAscii( L"ebckl", 13, 3179 );
	CheckAscii( L"ebcklm", 13, 3235 );
	CheckAscii( L"ebcklme", 13, 6438 );
	CheckAscii( L"ebcklmen", 13, 1062 );
	CheckAscii( L"ebcklmenq", 13, 3527 );
	CheckAscii( L"", 16, 0 );
	CheckAscii( L"n", 16, 65003 );
	CheckAscii( L"nd", 16, 54193 );
	CheckAscii( L"ndf", 16, 4953 );
	CheckAscii( L"ndfl", 16, 58201 );
	CheckAscii( L"ndfla", 16, 34830 );
	CheckAscii( L"ndflal", 16, 36910 );
	CheckAscii( L"ndflale", 16, 34586 );
	CheckAscii( L"ndflalem", 16, 37658 );
	CheckAscii( L"ndflaleme", 16, 45559 );
	CheckAscii( L"ol2j34lj", 10, 318 );
	CheckAscii( L"asdfas23", 10, 503 );
	CheckAscii( L"9um3o34fd", 10, 758 );
	CheckAscii( L"a234d", 10, 281 );
	CheckAscii( L"a3f", 10, 767 );
	CheckAscii( L"3nja9", 10, 581 );
	CheckAscii( L"2459345938032343", 10, 146 );
	CheckAscii( L"7777a88a8a8a8", 10, 342 );
	CheckAscii( L"asdfjklkj3k", 10, 861 );
	CheckAscii( L"adfk32l", 10, 1011 );
	CheckAscii( L"zzzzzzzzzzz", 10, 944 );

	// QRP hashing is case-insensitive for ASCII.
	CheckAscii( L"EBCKLMENQ", 13, 3527 );
	CheckAscii( L"3NJA9", 10, 581 );
	CheckAscii( L"NDFLALEME", 16, 45559 );
	CheckAscii( L"Zzzzzzzzzzz", 10, 944 );

	// Non-ASCII: only the low byte of each unit counts.
	{ const wchar_t w[] = { 0x30a2, 0x30cb, 0x30e1 }; Check( w, 3, 10, 46 ); }
	{ const wchar_t w[] = { 0x30e9 }; Check( w, 1, 10, 0 ); }
	{ const wchar_t w[] = { 0x58f0, 0x512a }; Check( w, 2, 10, 731 ); }
	{ const wchar_t w[] = { 0xD801, 0xDC00 }; Check( w, 2, 10, 316 ); }
	{ const wchar_t w[] = { 0xD801, 0xDC28 }; Check( w, 2, 10, 658 ); }
	{ const wchar_t w[] = { 0x0001, 0x0028 }; Check( w, 2, 10, 658 ); }
	{ const wchar_t w[] = { 0xff01, 0x9428 }; Check( w, 2, 10, 658 ); }
	{ const wchar_t w[] = { 0x1001, 0x2000 }; Check( w, 2, 10, 316 ); }

	// The values of upstream's HashTest/HashTest.cpp (removed by 6e1a78770): a NUL unit is
	// a real unit, so the length counts.
	{ const wchar_t w[] = { 0x0000 }; Check( w, 1, 10, 0 ); }
	{ const wchar_t w[] = { 0x0001 }; Check( w, 1, 10, 316 ); }
	CheckAscii( L"0123456789", 10, 551 );

	// 32 bits, the width of URN and G2 hashes: no shift, so one unit of value 1 gives the
	// multiplier of the QRP specification.
	{ const wchar_t w[] = { 0x0001 }; Check( w, 1, 32, 0x4F1BBCDC ); }

	// Shareaza's own rule, kept as it is: only ASCII A-Z is lowercased, before the low byte
	// is taken. Lowercasing the low byte instead would make U+0141 hash like "a"; a
	// Unicode-aware lowercase would make U+0141 and U+0142, or U+00C0 and U+00E0, alike.
	CheckDiffers( 0x0141, L'a' );
	CheckDiffers( 0x0141, 0x0142 );
	CheckDiffers( 0x00C0, 0x00E0 );

	// The Gnutella2 draft of 2003: a table of N bits has 2^N entries, 1048576 for 20 bits.
	// The smallest and the largest table are this client's own limits.
	CheckTable( 64, 6 );
	CheckTable( 128, 7 );
	CheckTable( 8192, 13 );
	CheckTable( 65536, 16 );
	CheckTable( 1048576, 20 );
	CheckTable( 8388608, 23 );
	CheckTable( 16777216, 24 );

	CheckNoTable( 32 );
	CheckNoTable( 63 );
	CheckNoTable( 65 );
	CheckNoTable( 1000 );
	CheckNoTable( 65535 );
	CheckNoTable( 65537 );
	CheckNoTable( 16777215 );
	CheckNoTable( 33554432 );

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
