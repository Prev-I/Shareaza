//
// test_g1_header.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.

#include "G1Header.h"

#include <cstdio>
#include <vector>

typedef std::vector< uint8_t > Bytes;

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

// A header followed by nAfter octets. The GUID, type, TTL and hops octets are 0x11;
// the four length octets are given as they appear on the wire.
static Bytes Header(uint8_t n0, uint8_t n1, uint8_t n2, uint8_t n3, size_t nAfter)
{
	Bytes oBytes( 19, 0x11 );
	oBytes.push_back( n0 );
	oBytes.push_back( n1 );
	oBytes.push_back( n2 );
	oBytes.push_back( n3 );
	oBytes.resize( oBytes.size() + nAfter, 0x22 );
	return oBytes;
}

static void CheckAccepted(const Bytes& oBytes, size_t nRemaining, uint32_t nExpected, const char* pszWhat)
{
	uint32_t nPayload = 0xABCD;
	const bool bOK = G1Header::WrappedLength( oBytes.data(), nRemaining, nPayload );
	Check( bOK, pszWhat );
	Check( nPayload == nExpected, pszWhat );
}

static void CheckRefused(const Bytes& oBytes, size_t nRemaining, const char* pszWhat)
{
	uint32_t nPayload = 0;
	Check( ! G1Header::WrappedLength( oBytes.data(), nRemaining, nPayload ), pszWhat );
}

static void TestHeaderOnly()
{
	const Bytes oBytes = Header( 0x00, 0x00, 0x00, 0x00, 0 );
	CheckAccepted( oBytes, 23, 0, "a header with no payload, and nothing after it" );
}

static void TestPayloadFillsTheRest()
{
	const Bytes oBytes = Header( 0x05, 0x00, 0x00, 0x00, 5 );
	CheckAccepted( oBytes, 28, 5, "a payload of 5 octets in the 5 octets after the header" );
}

static void TestPayloadOneOctetLonger()
{
	const Bytes oBytes = Header( 0x06, 0x00, 0x00, 0x00, 5 );
	CheckRefused( oBytes, 28, "a payload of 6 octets with 5 after the header" );

	const Bytes oEmpty = Header( 0x01, 0x00, 0x00, 0x00, 0 );
	CheckRefused( oEmpty, 23, "a payload of 1 octet with none after the header" );
}

static void TestShorterThanHeader()
{
	// Buffers of exactly the size given, so that a read past them is caught under the sanitizers.
	const Bytes oShort( 22, 0x11 );
	CheckRefused( oShort, oShort.size(), "22 octets, one fewer than a header" );
	const Bytes oOne( 1, 0x11 );
	CheckRefused( oOne, 0, "no octets" );
}

static void TestTrailingOctets()
{
	const Bytes oBytes = Header( 0x04, 0x00, 0x00, 0x00, 10 );
	CheckAccepted( oBytes, 33, 4, "a payload of 4 octets with 10 after the header" );

	const Bytes oNone = Header( 0x00, 0x00, 0x00, 0x00, 3 );
	CheckAccepted( oNone, 26, 0, "no payload with 3 octets after the header" );
}

static void TestLittleEndian()
{
	// 02 01 00 00 is 0x0102, 258 octets.
	const Bytes oBytes = Header( 0x02, 0x01, 0x00, 0x00, 258 );
	CheckAccepted( oBytes, 281, 258, "length 02 01 00 00 with 258 octets after the header" );
	CheckRefused( oBytes, 280, "length 02 01 00 00 with 257 octets after the header" );

	// 01 02 00 00 is 0x0201, 513 octets: more than the 258 that follow.
	const Bytes oSwapped = Header( 0x01, 0x02, 0x00, 0x00, 258 );
	CheckRefused( oSwapped, 281, "length 01 02 00 00 with 258 octets after the header" );

	// 00 00 01 00 is 0x010000, 65536 octets.
	const Bytes oThird = Header( 0x00, 0x00, 0x01, 0x00, 65536 );
	CheckAccepted( oThird, 65559, 65536, "length 00 00 01 00 with 65536 octets after the header" );
	CheckRefused( oThird, 65558, "length 00 00 01 00 with 65535 octets after the header" );
}

static void TestUpperLengthOctet()
{
	// 00 00 00 01 is 0x01000000, 16777216 octets: more than the 5 that follow.
	const Bytes oBytes = Header( 0x00, 0x00, 0x00, 0x01, 5 );
	CheckRefused( oBytes, 28, "length 00 00 00 01 with 5 octets after the header" );
}

int main()
{
	TestHeaderOnly();
	TestPayloadFillsTheRest();
	TestPayloadOneOctetLonger();
	TestShorterThanHeader();
	TestTrailingOctets();
	TestLittleEndian();
	TestUpperLengthOctet();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
