//
// InflateBound.h
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//
// Shareaza is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with Shareaza; if not, write to the Free Software
// Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
//

// Inflating into a buffer that grows up to a fixed output limit.
// Header-only and free of MFC, so tests/inflate-bound/ can build it with any compiler.

#pragma once

#include <cstdint>
#include <zlib.h>

namespace InflateBound
{

// Output limits, in bytes, for each kind of compressed data.
const uint32_t kGGEPBlock	= 262143;			// Each GGEP item, and all inflated items of one block together
const uint32_t kG1XML		= 65536;			// XML extension of a G1 packet
const uint32_t kQueryHitXML	= 1048576;			// XML block of a G1 query hit
const uint32_t kED2KPacket	= 250000;			// eD2k and Kad packet
const uint32_t kG2Header	= 12;				// Largest G2 packet header, added to the G2 packet size limit
const uint32_t kHTTPBody	= 8 * 1024 * 1024;	// Inflated HTTP response body
const uint32_t kResource	= 8 * 1024 * 1024;	// Compressed resource of a loaded module

// The first output size to try: three times the input, at most nMaxOutput.
inline uint32_t FirstSize(uint32_t nInput, uint32_t nMaxOutput)
{
	const uint64_t nSize = static_cast< uint64_t >( nInput ) * 3;
	return nSize < nMaxOutput ? static_cast< uint32_t >( nSize ) : nMaxOutput;
}

// The output size to try after nSize was too small: twice nSize, at most nMaxOutput.
inline uint32_t NextSize(uint32_t nSize, uint32_t nMaxOutput)
{
	const uint64_t nNext = static_cast< uint64_t >( nSize ) * 2;
	return nNext < nMaxOutput ? static_cast< uint32_t >( nNext ) : nMaxOutput;
}

// Inflates nInput bytes into a buffer that grows until the output fits or reaches nMaxOutput.
//
// fnAllocate( nSize ) returns a buffer of at least nSize bytes, or NULL when out of memory.
// The caller keeps ownership of it. fnStep( pOutput, pnOutput ) inflates into the *pnOutput
// bytes at pOutput, sets *pnOutput to the bytes written and returns a zlib status the way
// uncompress() does: Z_OK, Z_BUF_ERROR when the output does not fit, or another error.
//
// Returns true with nOutput set when the output fits, false otherwise. An empty input and
// a zero limit fail without allocating.
template< class Allocator, class Step >
bool Inflate(Allocator fnAllocate, Step fnStep, uint32_t nInput, uint32_t nMaxOutput, uint32_t& nOutput)
{
	nOutput = 0;
	if ( nInput == 0 || nMaxOutput == 0 )
		return false;

	for ( uint32_t nSize = FirstSize( nInput, nMaxOutput ) ; ; nSize = NextSize( nSize, nMaxOutput ) )
	{
		uint8_t* const pOutput = fnAllocate( nSize );
		if ( ! pOutput )
			return false;

		uLongf nWritten = nSize;
		const int nResult = fnStep( pOutput, &nWritten );
		if ( nResult == Z_OK )
		{
			nOutput = static_cast< uint32_t >( nWritten );
			return true;
		}
		if ( nResult != Z_BUF_ERROR || nSize == nMaxOutput )
			return false;
	}
}

// Inflates the raw deflate data of nInput bytes at pInput into the *pnOutput bytes at
// pOutput, with the status codes of uncompress(): Z_OK when the data ends within the
// output (bytes after its end are ignored), Z_BUF_ERROR when the output is full first,
// Z_DATA_ERROR when the input ends first or is invalid. fnInflate( pStream, nFlush ) is
// called in place of inflate().
template< class InflateFunction >
int RawInflate(uint8_t* pOutput, uLongf* pnOutput, const uint8_t* pInput, uint32_t nInput, InflateFunction fnInflate)
{
	z_stream oStream = {};
	if ( inflateInit2( &oStream, -MAX_WBITS ) != Z_OK )
		return Z_MEM_ERROR;

	oStream.next_in   = const_cast< Bytef* >( pInput );
	oStream.avail_in  = nInput;
	oStream.next_out  = pOutput;
	oStream.avail_out = static_cast< uInt >( *pnOutput );

	const int nResult = fnInflate( &oStream, Z_FINISH );
	const bool bFull = ( oStream.avail_out == 0 );
	*pnOutput = oStream.total_out;
	inflateEnd( &oStream );

	switch ( nResult )
	{
	case Z_STREAM_END:
		return Z_OK;
	case Z_OK:
	case Z_BUF_ERROR:
		return bFull ? Z_BUF_ERROR : Z_DATA_ERROR;
	case Z_NEED_DICT:
		return Z_DATA_ERROR;
	default:
		return nResult;
	}
}

}
