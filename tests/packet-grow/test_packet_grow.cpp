//
// test_packet_grow.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.

#include "PacketGrow.h"

#include <cstdio>

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s\n", pszWhat );
}

// CPacket grows its buffer by at least 128 bytes.
const uint32_t kGrow = 128;

static void CheckSize(uint32_t nLength, uint32_t nBuffer, uint32_t nAdd, uint32_t nExpected, const char* pszWhat)
{
	uint32_t nNewBuffer = 7;
	Check( PacketGrow::NewSize( nLength, nBuffer, nAdd, kGrow, nNewBuffer ), pszWhat );
	Check( nNewBuffer == nExpected, pszWhat );
}

static void TestNoGrowth()
{
	CheckSize( 10, 128, 118, 128, "10 + 118 bytes fill a buffer of 128 exactly" );
	CheckSize( 10, 128, 0, 128, "nothing to add" );
	CheckSize( 0, 0, 0, 0, "nothing to add to an empty packet" );
	CheckSize( 300, 428, 100, 428, "300 + 100 bytes in a buffer of 428" );
}

static void TestGrowthBelowTheStep()
{
	CheckSize( 128, 128, 1, 256, "one byte more than a full buffer of 128" );
	CheckSize( 0, 0, 5, 128, "5 bytes into an empty packet" );
	CheckSize( 120, 128, 9, 256, "120 + 9 bytes in a buffer of 128" );
}

static void TestGrowthByTheStep()
{
	CheckSize( 128, 128, 128, 256, "128 bytes more than a full buffer of 128" );
}

static void TestGrowthAboveTheStep()
{
	CheckSize( 100, 128, 300, 428, "100 + 300 bytes in a buffer of 128" );
	CheckSize( 0, 0, 1000, 1000, "1000 bytes into an empty packet" );
	CheckSize( 256, 256, 129, 385, "129 bytes more than a full buffer of 256" );
}

static void CheckRefusedSize(uint32_t nLength, uint32_t nBuffer, uint32_t nAdd, const char* pszWhat)
{
	uint32_t nNewBuffer = 7;
	Check( ! PacketGrow::NewSize( nLength, nBuffer, nAdd, kGrow, nNewBuffer ), pszWhat );
	Check( nNewBuffer == 7, pszWhat );
}

static void TestRefusal()
{
	// The bytes to hold cannot be counted in 32 bits: 4294967295 + 1, 4294967280 + 32.
	CheckRefusedSize( 0xFFFFFFFF, 0xFFFFFFFF, 1, "1 byte added to a packet of 4294967295" );
	CheckRefusedSize( 0xFFFFFFF0u, 0xFFFFFFF0u, 0x20, "32 bytes added to a packet of 4294967280" );
	// The new buffer cannot be counted in 32 bits: 4294967200 + 128 (step 128), 4294967200 + 200.
	CheckRefusedSize( 4294967200u, 4294967200u, 1, "1 byte more than a full buffer of 4294967200" );
	CheckRefusedSize( 4294967200u, 4294967200u, 200, "200 bytes more than a full buffer of 4294967200" );
	// The largest sizes that can still be counted.
	CheckSize( 0xFFFFFFFF, 0xFFFFFFFF, 0, 0xFFFFFFFF, "nothing added to a packet of 4294967295" );
	CheckSize( 4294967167u, 4294967167u, 1, 4294967295u, "one byte more than a full buffer of 4294967167" );
}

int main()
{
	TestNoGrowth();
	TestGrowthBelowTheStep();
	TestGrowthByTheStep();
	TestGrowthAboveTheStep();
	TestRefusal();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
