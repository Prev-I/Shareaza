//
// test_inflate_bound.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "InflateBound.h"

#include <cstdio>
#include <vector>

typedef std::vector< uint8_t > Bytes;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszGroup, const char* pszWhat)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s: %s\n", pszGroup, pszWhat );
	std::fflush( stdout );
}

// Allocations above this size fail, as they would when out of memory.
static const uint32_t kOutOfMemory = 64 * 1024 * 1024;

// A limit well above the output of the test streams.
static const uint32_t kLargeLimit = 8 * 1024 * 1024;

// Allocates as CZLib::Decompress does, a fresh buffer for every size, and records each size.
struct Recorder
{
	Bytes				m_oBuffer;
	std::vector< uint32_t >	m_oSizes;

	uint32_t Largest() const
	{
		uint32_t nLargest = 0;
		for ( uint32_t nSize : m_oSizes )
			nLargest = nSize > nLargest ? nSize : nLargest;
		return nLargest;
	}
};

static Bytes Text(size_t nLength)
{
	Bytes oText( nLength );
	uint32_t nState = 12345;
	for ( size_t i = 0 ; i < nLength ; ++i )
	{
		nState = nState * 1103515245u + 12345u;
		oText[ i ] = static_cast< uint8_t >( 'a' + ( nState >> 16 ) % 16 );
	}
	return oText;
}

static Bytes Deflate(const Bytes& oInput, bool bRaw)
{
	z_stream oStream = {};
	deflateInit2( &oStream, Z_BEST_COMPRESSION, Z_DEFLATED, bRaw ? -MAX_WBITS : MAX_WBITS, 9, Z_DEFAULT_STRATEGY );
	Bytes oOutput( deflateBound( &oStream, static_cast< uLong >( oInput.size() ) ) );
	oStream.next_in   = const_cast< Bytef* >( oInput.data() );
	oStream.avail_in  = static_cast< uInt >( oInput.size() );
	oStream.next_out  = oOutput.data();
	oStream.avail_out = static_cast< uInt >( oOutput.size() );
	deflate( &oStream, Z_FINISH );
	oOutput.resize( oStream.total_out );
	deflateEnd( &oStream );
	return oOutput;
}

// Inflates oInput with the limit nMaxOutput the way CZLib::Decompress (zlib data) or
// CBuffer::Ungzip (raw deflate data) does. On success oOutput holds the result.
static bool Run(const Bytes& oInput, uint32_t nMaxOutput, bool bRaw, Recorder& oRecorder, Bytes& oOutput)
{
	const auto fnAllocate = [&oRecorder]( uint32_t nSize ) -> uint8_t*
	{
		oRecorder.m_oSizes.push_back( nSize );
		if ( nSize > kOutOfMemory )
			return nullptr;
		oRecorder.m_oBuffer.assign( nSize, 0 );
		return oRecorder.m_oBuffer.data();
	};
	const auto fnInflate = []( z_streamp pStream, int nFlush ) { return inflate( pStream, nFlush ); };
	const uint8_t* const pInput = oInput.empty() ? nullptr : oInput.data();
	const uint32_t nInput = static_cast< uint32_t >( oInput.size() );
	const auto fnStep = [&]( uint8_t* pOutput, uLongf* pnOutput )
	{
		return bRaw
			? InflateBound::RawInflate( pOutput, pnOutput, pInput, nInput, fnInflate )
			: uncompress( pOutput, pnOutput, pInput, nInput );
	};

	uint32_t nOutput = 0;
	const bool bOK = InflateBound::Inflate( fnAllocate, fnStep, nInput, nMaxOutput, nOutput );
	if ( bOK )
		oOutput.assign( oRecorder.m_oBuffer.begin(), oRecorder.m_oBuffer.begin() + nOutput );
	return bOK;
}

// Checks the limit against oText, which is exactly nCap bytes long.
static void CheckLimit(const char* pszFormat, bool bRaw, const Bytes& oText)
{
	const uint32_t nCap = static_cast< uint32_t >( oText.size() );
	const Bytes oPacked = Deflate( oText, bRaw );

	{
		Recorder oRecorder;
		Bytes oOutput;
		Check( Run( oPacked, nCap, bRaw, oRecorder, oOutput ), pszFormat, "output of exactly the limit inflates" );
		Check( oOutput == oText, pszFormat, "output of exactly the limit is intact" );
		Check( oRecorder.Largest() == nCap, pszFormat, "output of exactly the limit allocates the limit at most" );
	}
	{
		Recorder oRecorder;
		Bytes oOutput;
		Check( ! Run( oPacked, nCap - 1, bRaw, oRecorder, oOutput ), pszFormat, "output of one byte over the limit fails" );
		Check( oRecorder.Largest() == nCap - 1, pszFormat, "output of one byte over the limit allocates the limit at most" );
	}
}

static void CheckFormat(bool bRaw)
{
	const char* const pszFormat = bRaw ? "raw deflate" : "zlib";
	const uint32_t nCap = 100000;
	const Bytes oText = Text( nCap );
	const Bytes oPacked = Deflate( oText, bRaw );

	CheckLimit( pszFormat, bRaw, oText );
	CheckLimit( pszFormat, bRaw, Bytes( 200000, 'z' ) );

	{
		Recorder oRecorder;
		Bytes oOutput;
		Check( ! Run( Bytes(), nCap, bRaw, oRecorder, oOutput ), pszFormat, "an empty input fails" );
		Check( oRecorder.m_oSizes.empty(), pszFormat, "an empty input allocates nothing" );
	}
	{
		Recorder oRecorder;
		Bytes oOutput;
		Check( ! Run( oPacked, 0, bRaw, oRecorder, oOutput ), pszFormat, "a zero limit fails" );
		Check( oRecorder.m_oSizes.empty(), pszFormat, "a zero limit allocates nothing" );
	}
	{
		const Bytes oZeros( 16 * 1024 * 1024, 0 );
		const Bytes oLarge = Deflate( oZeros, bRaw );
		Recorder oRecorder;
		Bytes oOutput;
		Check( ! Run( oLarge, nCap, bRaw, oRecorder, oOutput ), pszFormat, "output far over the limit fails" );
		Check( oRecorder.Largest() <= nCap, pszFormat, "output far over the limit allocates the limit at most" );
	}
	{
		const Bytes oTruncated( oPacked.begin(), oPacked.begin() + oPacked.size() / 2 );
		Recorder oRecorder;
		Bytes oOutput;
		Check( ! Run( oTruncated, kLargeLimit, bRaw, oRecorder, oOutput ), pszFormat, "a truncated stream fails" );
		Check( oRecorder.Largest() < kLargeLimit, pszFormat, "a truncated stream stops before the limit" );
	}
	{
		Bytes oTrailing( oPacked );
		oTrailing.insert( oTrailing.end(), 7, 0xAB );
		Recorder oRecorder;
		Bytes oOutput;
		Check( Run( oTrailing, nCap, bRaw, oRecorder, oOutput ), pszFormat, "bytes after the stream are accepted" );
		Check( oOutput == oText, pszFormat, "bytes after the stream leave the output intact" );
	}
}

// The size arithmetic for inputs near the top of the 32-bit range, and the growth loop
// driven by a step that never fits, without allocating the sizes it asks for.
static void CheckLargeSizes()
{
	const char* const pszFormat = "sizes";
	const uint32_t nTop = 0xFFFFFFFFu;

	Check( InflateBound::FirstSize( nTop, kLargeLimit ) == kLargeLimit, pszFormat, "the first size of the largest input is the limit" );
	Check( InflateBound::FirstSize( 0x55555556u, nTop ) == nTop, pszFormat, "three times the input does not wrap" );
	Check( InflateBound::FirstSize( 1000, nTop ) == 3000, pszFormat, "the first size is three times the input" );
	Check( InflateBound::NextSize( 0x80000001u, nTop ) == nTop, pszFormat, "twice the size does not wrap" );
	Check( InflateBound::NextSize( 3000, 5000 ) == 5000, pszFormat, "the next size stops at the limit" );

	std::vector< uint32_t > oSizes;
	uint8_t nByte = 0;
	const auto fnAllocate = [&]( uint32_t nSize ) -> uint8_t*
	{
		oSizes.push_back( nSize );
		return oSizes.size() < 64 ? &nByte : nullptr;
	};
	const auto fnStep = []( uint8_t*, uLongf* ) { return Z_BUF_ERROR; };

	uint32_t nOutput = 1;
	Check( ! InflateBound::Inflate( fnAllocate, fnStep, nTop - 15, nTop, nOutput ), pszFormat, "a step that never fits fails" );
	Check( nOutput == 0, pszFormat, "a failed inflate reports no output" );
	Check( oSizes.size() == 1 && oSizes[ 0 ] == nTop, pszFormat, "the largest input tries the limit once" );

	oSizes.clear();
	Check( ! InflateBound::Inflate( fnAllocate, fnStep, 0x40000000u, nTop, nOutput ), pszFormat, "a large input that never fits fails" );
	Check( oSizes.size() == 2 && oSizes[ 0 ] == 0xC0000000u && oSizes[ 1 ] == nTop, pszFormat, "a large input grows to the limit and stops" );

	oSizes.clear();
	Check( ! InflateBound::Inflate( fnAllocate, fnStep, 1, kLargeLimit, nOutput ), pszFormat, "a small input that never fits fails" );
	bool bGrowing = ! oSizes.empty() && oSizes.back() == kLargeLimit;
	for ( size_t i = 1 ; i < oSizes.size() ; ++i )
		bGrowing = bGrowing && oSizes[ i ] > oSizes[ i - 1 ] && oSizes[ i ] <= kLargeLimit;
	Check( bGrowing, pszFormat, "a small input grows each time and ends at the limit" );
}

int main()
{
	CheckFormat( false );
	CheckFormat( true );
	CheckLargeSizes();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
