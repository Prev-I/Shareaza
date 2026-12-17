//
// test_bzip_bound.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "BZipBound.h"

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

// Allocates as CBuffer::UnBZip does, a buffer for every size, and records each size.
struct Recorder
{
	Bytes					m_oBuffer;
	std::vector< uint32_t >	m_oSizes;
	bool					m_bFail = false;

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

// Compresses with the bundled bzip2.
static Bytes Compress(const Bytes& oInput)
{
	unsigned int nOutput = static_cast< unsigned int >( oInput.size() + oInput.size() / 100 + 600 );
	Bytes oOutput( nOutput );
	const int nResult = BZ2_bzBuffToBuffCompress( reinterpret_cast< char* >( oOutput.data() ), &nOutput,
		const_cast< char* >( reinterpret_cast< const char* >( oInput.data() ) ),
		static_cast< unsigned int >( oInput.size() ), 9, 0, 0 );
	if ( nResult != BZ_OK )
		return Bytes();
	oOutput.resize( nOutput );
	return oOutput;
}

// Decompresses oInput with the limit nMaxOutput. On success oOutput holds the result.
static bool Run(const Bytes& oInput, uint32_t nMaxOutput, Recorder& oRecorder, Bytes& oOutput)
{
	const auto fnAllocate = [&oRecorder]( uint32_t nSize ) -> uint8_t*
	{
		oRecorder.m_oSizes.push_back( nSize );
		if ( oRecorder.m_bFail || nSize > kOutOfMemory )
			return nullptr;
		oRecorder.m_oBuffer.assign( nSize, 0 );
		return oRecorder.m_oBuffer.data();
	};

	uint32_t nOutput = 12345;
	const bool bOK = BZipBound::Decompress( fnAllocate, oInput.empty() ? nullptr : oInput.data(),
		static_cast< uint32_t >( oInput.size() ), nMaxOutput, nOutput );
	if ( bOK )
		oOutput.assign( oRecorder.m_oBuffer.begin(), oRecorder.m_oBuffer.begin() + nOutput );
	else if ( nOutput != 0 )
		Check( false, "result", "a failure leaves nOutput at 0" );
	return bOK;
}

// Checks the limit against oText, whose length is the limit.
static void CheckLimit(const char* pszGroup, const Bytes& oText)
{
	const uint32_t nCap = static_cast< uint32_t >( oText.size() );
	const Bytes oPacked = Compress( oText );
	Check( ! oPacked.empty(), pszGroup, "test data compresses" );

	{
		Recorder oRecorder;
		Bytes oOutput;
		Check( Run( oPacked, nCap, oRecorder, oOutput ), pszGroup, "output of exactly the limit decompresses" );
		Check( oOutput == oText, pszGroup, "output of exactly the limit is intact" );
		Check( oRecorder.Largest() == nCap, pszGroup, "output of exactly the limit allocates the limit at most" );
	}
	{
		Recorder oRecorder;
		Bytes oOutput;
		Check( ! Run( oPacked, nCap - 1, oRecorder, oOutput ), pszGroup, "output of one byte over the limit fails" );
		Check( oRecorder.Largest() == nCap - 1, pszGroup, "output of one byte over the limit allocates the limit at most" );
	}
	{
		Recorder oRecorder;
		Bytes oOutput;
		Check( Run( oPacked, kLargeLimit, oRecorder, oOutput ), pszGroup, "output under a large limit decompresses" );
		Check( oOutput == oText, pszGroup, "output under a large limit is intact" );
	}
}

int main()
{
	// The limits, as literals.
	Check( BZipBound::kDCFileList == 134217728, "limits", "a DC file list may be 128 MiB" );
	Check( BZipBound::kDCHubList == 8388608, "limits", "a DC hub list may be 8 MiB" );

	// The status mapping.
	Check( BZipBound::ToZlibStatus( BZ_OK ) == Z_OK, "status", "BZ_OK is Z_OK" );
	Check( BZipBound::ToZlibStatus( BZ_OUTBUFF_FULL ) == Z_BUF_ERROR, "status", "BZ_OUTBUFF_FULL is Z_BUF_ERROR" );
	Check( BZipBound::ToZlibStatus( BZ_DATA_ERROR ) == Z_DATA_ERROR, "status", "BZ_DATA_ERROR is Z_DATA_ERROR" );
	Check( BZipBound::ToZlibStatus( BZ_DATA_ERROR_MAGIC ) == Z_DATA_ERROR, "status", "BZ_DATA_ERROR_MAGIC is Z_DATA_ERROR" );
	Check( BZipBound::ToZlibStatus( BZ_UNEXPECTED_EOF ) == Z_DATA_ERROR, "status", "BZ_UNEXPECTED_EOF is Z_DATA_ERROR" );
	Check( BZipBound::ToZlibStatus( BZ_MEM_ERROR ) == Z_DATA_ERROR, "status", "BZ_MEM_ERROR is Z_DATA_ERROR" );
	Check( BZipBound::ToZlibStatus( BZ_PARAM_ERROR ) == Z_DATA_ERROR, "status", "BZ_PARAM_ERROR is Z_DATA_ERROR" );

	// The limit, on text and on data that compresses well.
	CheckLimit( "text", Text( 100000 ) );
	CheckLimit( "repeated", Bytes( 200000, 'z' ) );

	// The buffer grows from a small first size to the size of the output.
	{
		const Bytes oText( 1024 * 1024, 'z' );
		const Bytes oPacked = Compress( oText );
		Recorder oRecorder;
		Bytes oOutput;
		Check( Run( oPacked, kLargeLimit, oRecorder, oOutput ), "growth", "decompresses" );
		Check( oOutput == oText, "growth", "intact" );
		Check( oRecorder.m_oSizes.size() > 1, "growth", "more than one allocation" );
		Check( ! oRecorder.m_oSizes.empty() && oRecorder.m_oSizes.front() == oPacked.size() * 3, "growth", "first size is three times the input" );
	}

	// Data that is not whole bzip2 data fails.
	{
		const Bytes oText = Text( 50000 );
		const Bytes oPacked = Compress( oText );

		Bytes oChanged( oPacked );
		oChanged[ oChanged.size() / 2 ] ^= 0x55;
		Recorder oRecorder1;
		Bytes oOutput;
		Check( ! Run( oChanged, kLargeLimit, oRecorder1, oOutput ), "invalid", "changed data fails" );

		const Bytes oCut( oPacked.begin(), oPacked.begin() + oPacked.size() / 2 );
		Recorder oRecorder2;
		Check( ! Run( oCut, kLargeLimit, oRecorder2, oOutput ), "invalid", "cut data fails" );

		Check( oRecorder2.Largest() < kLargeLimit, "invalid", "cut data stops before the limit" );

		Recorder oRecorder3;
		Check( ! Run( oText, kLargeLimit, oRecorder3, oOutput ), "invalid", "data that is not bzip2 fails" );
		Check( oRecorder3.m_oSizes.size() == 1, "invalid", "data that is not bzip2 allocates once" );
	}

	// Output far over the limit fails at the limit.
	{
		const uint32_t nLimit = 64 * 1024;
		const Bytes oPacked = Compress( Bytes( 16 * 1024 * 1024, 'z' ) );
		Recorder oRecorder;
		Bytes oOutput;
		Check( ! Run( oPacked, nLimit, oRecorder, oOutput ), "far over", "fails" );
		Check( oRecorder.Largest() == nLimit, "far over", "allocates the limit at most" );
	}

	// No input and no room fail without allocating.
	{
		const Bytes oPacked = Compress( Text( 1000 ) );
		Recorder oRecorder1;
		Bytes oOutput;
		Check( ! Run( Bytes(), kLargeLimit, oRecorder1, oOutput ), "empty", "empty input fails" );
		Check( oRecorder1.m_oSizes.empty(), "empty", "empty input allocates nothing" );

		Recorder oRecorder2;
		Check( ! Run( oPacked, 0, oRecorder2, oOutput ), "empty", "a limit of 0 fails" );
		Check( oRecorder2.m_oSizes.empty(), "empty", "a limit of 0 allocates nothing" );
	}

	// A failed allocation fails.
	{
		const Bytes oPacked = Compress( Text( 1000 ) );
		Recorder oRecorder;
		oRecorder.m_bFail = true;
		Bytes oOutput;
		Check( ! Run( oPacked, kLargeLimit, oRecorder, oOutput ), "memory", "a failed allocation fails" );
		Check( oRecorder.m_oSizes.size() == 1, "memory", "it stops at the first failed allocation" );
	}

	if ( g_nFailed )
	{
		std::printf( "%d of %d check(s) failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "all %d bzip-bound checks passed\n", g_nChecks );
	return 0;
}
