//
// test_inflate_stream.cpp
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
#include <cstring>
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

// Text that compresses a little, as most traffic does.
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

// Text that compresses well: one sentence over and over.
static Bytes Phrase(size_t nLength)
{
	static const char szPhrase[] = "The quick brown fox jumps over the lazy dog. ";
	Bytes oText( nLength );
	for ( size_t i = 0 ; i < nLength ; ++i )
		oText[ i ] = static_cast< uint8_t >( szPhrase[ i % ( sizeof( szPhrase ) - 1 ) ] );
	return oText;
}

// zlib data of oInput. Z_FINISH ends the stream; Z_SYNC_FLUSH leaves it open, as a link does.
static Bytes Deflate(const Bytes& oInput, int nFlush)
{
	z_stream oStream = {};
	deflateInit( &oStream, Z_BEST_COMPRESSION );
	Bytes oOutput( deflateBound( &oStream, static_cast< uLong >( oInput.size() ) ) + 64 );
	oStream.next_in   = const_cast< Bytef* >( oInput.data() );
	oStream.avail_in  = static_cast< uInt >( oInput.size() );
	oStream.next_out  = oOutput.data();
	oStream.avail_out = static_cast< uInt >( oOutput.size() );
	deflate( &oStream, nFlush );
	oOutput.resize( oStream.total_out );
	deflateEnd( &oStream );
	return oOutput;
}

// What plain zlib makes of oInput in one call with room to spare.
static Bytes Reference(const Bytes& oInput)
{
	z_stream oStream = {};
	inflateInit( &oStream );
	Bytes oOutput( 1024 * 1024 );
	oStream.next_in   = const_cast< Bytef* >( oInput.data() );
	oStream.avail_in  = static_cast< uInt >( oInput.size() );
	oStream.next_out  = oOutput.data();
	oStream.avail_out = static_cast< uInt >( oOutput.size() );
	inflate( &oStream, Z_SYNC_FLUSH );
	oOutput.resize( oStream.total_out );
	inflateEnd( &oStream );
	return oOutput;
}

// A target that grows by at most m_nChunk bytes at a time, and records how large it got.
struct Target
{
	Bytes		m_oData;
	size_t		m_nLength = 0;
	size_t		m_nLargest = 0;
	uint32_t	m_nChunk = 1000;
	int			m_nReserves = 0;
	bool		m_bOutOfMemory = false;

	uint8_t* Reserve(uint32_t nMax, uint32_t& nRoom)
	{
		++m_nReserves;
		if ( m_bOutOfMemory )
			return nullptr;
		nRoom = nMax < m_nChunk ? nMax : m_nChunk;
		m_oData.resize( m_nLength + nRoom );
		m_nLargest = m_oData.size() > m_nLargest ? m_oData.size() : m_nLargest;
		return m_oData.data() + m_nLength;
	}

	void Commit(uint32_t nWritten)
	{
		m_nLength += nWritten;
		m_oData.resize( m_nLength );
	}
};

struct Stream
{
	z_stream m_oStream;

	Stream() : m_oStream() { inflateInit( &m_oStream ); }
	~Stream() { inflateEnd( &m_oStream ); }
};

// One step on the input in oSource, which loses the bytes the step consumed.
static int Step(Stream& oStream, Bytes& oSource, Target& oTarget, uint32_t nAllowance)
{
	const auto fnReserve = [&oTarget]( uint32_t nMax, uint32_t& nRoom ) { return oTarget.Reserve( nMax, nRoom ); };
	const auto fnCommit  = [&oTarget]( uint32_t nWritten ) { oTarget.Commit( nWritten ); };
	const auto fnInflate = []( z_streamp pStream, int nFlush ) { return inflate( pStream, nFlush ); };

	uint32_t nConsumed = 0;
	const int nResult = InflateBound::StreamStep( &oStream.m_oStream, oSource.empty() ? nullptr : oSource.data(),
		static_cast< uint32_t >( oSource.size() ), nAllowance, fnReserve, fnCommit, fnInflate, nConsumed );

	Check( nConsumed <= oSource.size(), "step", "a step consumes no more than its input" );
	oSource.erase( oSource.begin(), oSource.begin() + ( nConsumed <= oSource.size() ? nConsumed : oSource.size() ) );
	return nResult;
}

// Feeds oPacked in slices of nSlice bytes and steps with nAllowance until the stream ends,
// fails, or stops making progress. Returns the last result.
static int Run(const Bytes& oPacked, size_t nSlice, uint32_t nAllowance, Target& oTarget, Bytes& oSource, bool& bWithinAllowance)
{
	Stream oStream;
	size_t nFed = 0;
	bWithinAllowance = true;
	for ( int nGuard = 0 ; nGuard < 1000000 ; ++nGuard )
	{
		const size_t nAdd = oPacked.size() - nFed < nSlice ? oPacked.size() - nFed : nSlice;
		oSource.insert( oSource.end(), oPacked.begin() + nFed, oPacked.begin() + nFed + nAdd );
		nFed += nAdd;

		const size_t nBefore = oTarget.m_nLength;
		const int nResult = Step( oStream, oSource, oTarget, nAllowance );
		bWithinAllowance = bWithinAllowance && oTarget.m_nLength - nBefore <= nAllowance;
		if ( nResult != Z_OK )
			return nResult;
		if ( nAdd == 0 && oTarget.m_nLength == nBefore )
			return nResult;
	}
	return Z_OK;
}

static void CheckResume()
{
	const char* const pszGroup = "resume";
	const Bytes oText = Text( 200000 );
	const Bytes oPacked = Deflate( oText, Z_FINISH );

	{
		Target oTarget;
		Bytes oSource;
		bool bWithin = false;
		Check( Run( oPacked, oPacked.size(), 7000, oTarget, oSource, bWithin ) == Z_STREAM_END, pszGroup, "steps over the whole input reach the end of the stream" );
		Check( oTarget.m_oData == oText, pszGroup, "steps over the whole input give the text" );
		Check( bWithin, pszGroup, "steps over the whole input keep to the allowance" );
		Check( oSource.empty(), pszGroup, "steps over the whole input consume it" );
	}
	{
		Target oTarget;
		Bytes oSource;
		bool bWithin = false;
		Check( Run( oPacked, 1500, 7000, oTarget, oSource, bWithin ) == Z_STREAM_END, pszGroup, "steps over arriving input reach the end of the stream" );
		Check( oTarget.m_oData == oText, pszGroup, "steps over arriving input give the text" );
		Check( bWithin, pszGroup, "steps over arriving input keep to the allowance" );
	}
	{
		const Bytes oSmall = Phrase( 20000 );
		Target oTarget;
		Bytes oSource;
		bool bWithin = false;
		Check( Run( Deflate( oSmall, Z_FINISH ), 100000, 3, oTarget, oSource, bWithin ) == Z_STREAM_END, pszGroup, "steps of three bytes reach the end of the stream" );
		Check( oTarget.m_oData == oSmall, pszGroup, "steps of three bytes give the text" );
		Check( bWithin, pszGroup, "steps of three bytes keep to the allowance" );
	}
	{
		Target oTarget;
		Bytes oSource;
		bool bWithin = false;
		Check( Run( Deflate( oText, Z_SYNC_FLUSH ), 4000, 7000, oTarget, oSource, bWithin ) == Z_OK, pszGroup, "an open stream stays open" );
		Check( oTarget.m_oData == oText, pszGroup, "an open stream gives the text" );
		Check( oSource.empty(), pszGroup, "an open stream consumes its input" );
	}
}

static void CheckAllowance()
{
	const char* const pszGroup = "allowance";
	const Bytes oText = Text( 100000 );
	const Bytes oPacked = Deflate( oText, Z_FINISH );

	{
		Stream oStream;
		Bytes oSource( oPacked );
		Target oTarget;
		Check( Step( oStream, oSource, oTarget, 4096 ) == Z_OK, pszGroup, "a step that fills its allowance keeps the stream open" );
		Check( oTarget.m_nLength == 4096, pszGroup, "a step writes exactly its allowance" );
		Check( oTarget.m_nLength >= 4096 && std::memcmp( oTarget.m_oData.data(), oText.data(), 4096 ) == 0, pszGroup, "a step writes the start of the text" );
		Check( oTarget.m_nLargest <= 4096, pszGroup, "a step grows the target by its allowance at most" );
		Check( ! oSource.empty(), pszGroup, "a step that fills its allowance leaves input" );
	}
	{
		Stream oStream;
		Bytes oSource( oPacked );
		Target oTarget;
		Check( Step( oStream, oSource, oTarget, 0 ) == Z_OK, pszGroup, "a zero allowance keeps the stream open" );
		Check( oTarget.m_nLength == 0 && oTarget.m_nReserves == 0, pszGroup, "a zero allowance writes and reserves nothing" );
		Check( oSource.size() == oPacked.size(), pszGroup, "a zero allowance consumes nothing" );
	}
	{
		Stream oStream;
		Bytes oSource( oPacked );
		Target oTarget;
		oTarget.m_nChunk = 0xFFFFFFFFu;
		int nResult = Step( oStream, oSource, oTarget, static_cast< uint32_t >( oText.size() ) );
		Check( oTarget.m_oData == oText, pszGroup, "an allowance of exactly the text holds it" );
		if ( nResult == Z_OK )
		{
			nResult = Step( oStream, oSource, oTarget, 1000 );
			Check( oTarget.m_oData == oText, pszGroup, "the step after the whole text writes nothing" );
		}
		Check( nResult == Z_STREAM_END, pszGroup, "an allowance of exactly the text reaches the end of the stream" );
	}
}

// Output that zlib still holds after the input is used up comes out of a step with no input.
static void CheckHeldOutput()
{
	const char* const pszGroup = "held output";
	const Bytes oPacked = Deflate( Phrase( 6000 ), Z_SYNC_FLUSH );

	int nWrong = 0, nHeld = 0;
	for ( size_t nPrefix = 1 ; nPrefix <= oPacked.size() ; ++nPrefix )
	{
		const Bytes oPrefix( oPacked.begin(), oPacked.begin() + nPrefix );
		const Bytes oExpected = Reference( oPrefix );

		Stream oStream;
		Bytes oSource( oPrefix );
		Target oTarget;
		Step( oStream, oSource, oTarget, 64 );
		if ( oSource.empty() && oTarget.m_nLength < oExpected.size() )
			++nHeld;

		for ( int nGuard = 0 ; nGuard < 10000 ; ++nGuard )
		{
			const size_t nBefore = oTarget.m_nLength;
			if ( Step( oStream, oSource, oTarget, 64 ) != Z_OK || oTarget.m_nLength == nBefore )
				break;
		}
		if ( oTarget.m_oData != oExpected )
			++nWrong;
	}
	Check( nHeld > 0, pszGroup, "some input is used up while zlib holds output" );
	Check( nWrong == 0, pszGroup, "steps with no input deliver what zlib holds" );

	Stream oStream;
	Bytes oSource;
	Target oTarget;
	Check( Step( oStream, oSource, oTarget, 64 ) == Z_OK, pszGroup, "a fresh stream with no input stays open" );
	Check( oTarget.m_nLength == 0, pszGroup, "a fresh stream with no input writes nothing" );
}

static void CheckEndOfStream()
{
	const char* const pszGroup = "end of stream";
	const Bytes oText = Text( 50000 );
	const Bytes oAfter = { 0x01, 0x23, 0x45, 0x67, 0x89, 0xAB, 0xCD, 0xEF };
	Bytes oPacked = Deflate( oText, Z_FINISH );
	oPacked.insert( oPacked.end(), oAfter.begin(), oAfter.end() );

	for ( uint32_t nAllowance : { 1000u, 1024u * 1024u } )
	{
		Target oTarget;
		Bytes oSource;
		bool bWithin = false;
		Check( Run( oPacked, oPacked.size(), nAllowance, oTarget, oSource, bWithin ) == Z_STREAM_END, pszGroup, "a stream with bytes after it ends" );
		Check( oTarget.m_oData == oText, pszGroup, "a stream with bytes after it gives the text" );
		Check( oSource == oAfter, pszGroup, "the bytes after the stream stay in the input" );
	}
}

static void CheckErrors()
{
	const char* const pszGroup = "errors";

	// RFC 1950 header 78 9C, then a final block of type 3, which RFC 1951 reserves.
	const Bytes oBlockType = { 0x78, 0x9C, 0x07, 0x00 };
	// RFC 1950 header 78 BB, which asks for a preset dictionary.
	const Bytes oDictionary = { 0x78, 0xBB, 0x00, 0x00, 0x00, 0x01 };
	// Text that is no zlib data at all.
	const Bytes oPlain = { 'h', 'e', 'l', 'l', 'o', ' ', 'w', 'o', 'r', 'l', 'd' };
	// A stream whose RFC 1950 Adler-32 check is wrong.
	Bytes oCheck = Deflate( Text( 5000 ), Z_FINISH );
	oCheck.back() ^= 0x01;

	const Bytes* const pInputs[] = { &oBlockType, &oDictionary, &oPlain, &oCheck };
	for ( const Bytes* pInput : pInputs )
	{
		Stream oStream;
		Bytes oSource( *pInput );
		Target oTarget;
		Check( Step( oStream, oSource, oTarget, 1024 * 1024 ) == Z_DATA_ERROR, pszGroup, "invalid data is a data error" );
	}

	{
		Stream oStream;
		Bytes oSource( Deflate( Text( 5000 ), Z_FINISH ) );
		Target oTarget;
		oTarget.m_bOutOfMemory = true;
		Check( Step( oStream, oSource, oTarget, 1024 ) == Z_MEM_ERROR, pszGroup, "a target out of memory is a memory error" );
		Check( oTarget.m_nLength == 0, pszGroup, "a target out of memory gets nothing" );
	}
}

int main()
{
	CheckResume();
	CheckAllowance();
	CheckHeldOutput();
	CheckEndOfStream();
	CheckErrors();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
