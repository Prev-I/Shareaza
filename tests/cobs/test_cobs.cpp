//
// test_cobs.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "Cobs.h"

#include <cstdio>
#include <vector>

typedef std::vector< uint8_t > Bytes;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat, const Bytes& oInput)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s, input", pszWhat );
	for ( size_t i = 0 ; i < oInput.size() && i < 24 ; ++i )
		std::printf( " %02x", oInput[ i ] );
	if ( oInput.size() > 24 )
		std::printf( " ... (%zu bytes)", oInput.size() );
	std::printf( "\n" );
}

static Bytes Encode(const Bytes& oData)
{
	return Cobs::Encode( oData.data(), oData.size() );
}

static bool Decode(const Bytes& oEncoded, Bytes& oDecoded)
{
	return Cobs::Decode( oEncoded.data(), oEncoded.size(), oDecoded );
}

// xorshift32: the test's random buffers come out the same on every run.
static uint32_t Random()
{
	static uint32_t nState = 20261206;
	nState ^= nState << 13;
	nState ^= nState >> 17;
	nState ^= nState << 5;
	return nState;
}

static Bytes Run(uint8_t nFirst, size_t nCount)
{
	Bytes oRun;
	for ( size_t i = 0 ; i < nCount ; ++i )
		oRun.push_back( static_cast< uint8_t >( 1 + ( nFirst - 1 + i ) % 255 ) );
	return oRun;
}

static Bytes Cat(Bytes oFirst, const Bytes& oSecond)
{
	oFirst.insert( oFirst.end(), oSecond.begin(), oSecond.end() );
	return oFirst;
}

// Encode gives exactly the expected bytes, and Decode turns them back into the input.
static void CheckVector(const Bytes& oData, const Bytes& oEncoded)
{
	Check( Encode( oData ) == oEncoded, "encode gives the standard encoding", oData );
	Bytes oDecoded;
	Check( Decode( oEncoded, oDecoded ) && oDecoded == oData, "decode gives the original bytes", oEncoded );
}

// Decode returns exactly the bytes Encode was given, and the encoding holds no zero byte.
static void CheckRoundTrip(const Bytes& oData)
{
	const Bytes oEncoded = Encode( oData );
	bool bNoZero = true;
	for ( uint8_t nByte : oEncoded )
		bNoZero = bNoZero && nByte != 0;
	Check( bNoZero, "encoding holds no zero byte", oData );
	Check( oEncoded.size() <= oData.size() + oData.size() / 254 + 1, "encoding stays within the overhead bound", oData );
	Bytes oDecoded;
	Check( Decode( oEncoded, oDecoded ) && oDecoded == oData, "round trip gives the original bytes", oData );
}

static void CheckMalformed(const Bytes& oEncoded)
{
	Bytes oDecoded;
	Check( ! Decode( oEncoded, oDecoded ), "malformed input is rejected", oEncoded );
}

static void TestStandardVectors()
{
	CheckVector( { 0x00 }, { 0x01, 0x01 } );
	CheckVector( { 0x00, 0x00 }, { 0x01, 0x01, 0x01 } );
	CheckVector( { 0x00, 0x11, 0x00 }, { 0x01, 0x02, 0x11, 0x01 } );
	CheckVector( { 0x11, 0x22, 0x00, 0x33 }, { 0x03, 0x11, 0x22, 0x02, 0x33 } );
	CheckVector( { 0x11, 0x22, 0x33, 0x44 }, { 0x05, 0x11, 0x22, 0x33, 0x44 } );
	CheckVector( { 0x11, 0x00, 0x00, 0x00 }, { 0x02, 0x11, 0x01, 0x01, 0x01 } );
	CheckVector( { 0x11, 0x22, 0x33, 0x00 }, { 0x04, 0x11, 0x22, 0x33, 0x01 } );
	CheckVector( { 0x11, 0x00, 0x33, 0x44 }, { 0x02, 0x11, 0x03, 0x33, 0x44 } );

	// 254 non-zero bytes fill one group; no group follows it.
	CheckVector( Run( 0x01, 254 ), Cat( { 0xFF }, Run( 0x01, 254 ) ) );
	CheckVector( Cat( { 0x00 }, Run( 0x01, 254 ) ), Cat( { 0x01, 0xFF }, Run( 0x01, 254 ) ) );
	CheckVector( Run( 0x01, 255 ), Cat( Cat( { 0xFF }, Run( 0x01, 254 ) ), { 0x02, 0xFF } ) );
	CheckVector( Cat( Run( 0x02, 254 ), { 0x00 } ), Cat( Cat( { 0xFF }, Run( 0x02, 254 ) ), { 0x01, 0x01 } ) );
	CheckVector( Cat( Run( 0x03, 253 ), { 0x00, 0x01 } ), Cat( Cat( { 0xFE }, Run( 0x03, 253 ) ), { 0x02, 0x01 } ) );
}

static void TestDecodeOnlyForms()
{
	// A final empty group after a full group adds nothing.
	Bytes oDecoded;
	const Bytes oEncoded = Cat( Cat( { 0xFF }, Run( 0x01, 254 ) ), { 0x01 } );
	Check( Decode( oEncoded, oDecoded ) && oDecoded == Run( 0x01, 254 ), "a trailing 01 after a full group decodes to nothing", oEncoded );
	Check( Decode( {}, oDecoded ) && oDecoded.empty(), "empty input decodes to nothing", {} );
	Check( Decode( { 0x01 }, oDecoded ) && oDecoded.empty(), "01 decodes to nothing", { 0x01 } );
	Check( Decode( { 0x02, 0x11 }, oDecoded ) && oDecoded == Bytes{ 0x11 }, "a final group stands for no data zero", { 0x02, 0x11 } );
	Check( Decode( { 0x03, 0x11, 0x00 }, oDecoded ) && oDecoded == Bytes{ 0x11, 0x00 }, "a zero byte inside a group is data", { 0x03, 0x11, 0x00 } );
}

static void TestMalformed()
{
	CheckMalformed( { 0x00 } );
	CheckMalformed( { 0x02, 0x11, 0x00, 0x01 } );
	CheckMalformed( { 0x03, 0x11 } );
	CheckMalformed( { 0x02, 0x11, 0x05, 0x22, 0x33 } );
	CheckMalformed( Cat( { 0xFF }, Run( 0x01, 253 ) ) );
}

static void TestRoundTrips()
{
	CheckRoundTrip( {} );
	const size_t nRuns[] = { 1, 252, 253, 254, 255, 256, 507, 508, 509 };
	for ( size_t nRun : nRuns )
	{
		const Bytes oRun = Run( 0x01, nRun );
		CheckRoundTrip( oRun );
		CheckRoundTrip( Cat( oRun, { 0x00 } ) );
		CheckRoundTrip( Cat( { 0x00 }, oRun ) );
		CheckRoundTrip( Cat( Cat( { 0x00 }, oRun ), { 0x00 } ) );
		CheckRoundTrip( Cat( Cat( oRun, { 0x00, 0x00 } ), oRun ) );
	}

	for ( int nCase = 0 ; nCase < 20000 ; ++nCase )
	{
		const size_t nLength = Random() % 800;
		const unsigned nZeroPerMille = Random() % 3 == 0 ? 0 : Random() % 400;
		Bytes oData( nLength );
		for ( uint8_t& nByte : oData )
			nByte = Random() % 1000 < nZeroPerMille ? 0 : static_cast< uint8_t >( 1 + Random() % 255 );
		if ( nLength && nCase % 2 )
			oData.back() = 0;
		CheckRoundTrip( oData );
	}
}

int main()
{
	TestStandardVectors();
	TestDecodeOnlyForms();
	TestMalformed();
	TestRoundTrips();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
