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

// Limits for a stream inflated a step at a time. A step stops when its target holds the step
// limit. A caller that parses the target and still holds the stall limit gives up the stream.
const uint32_t kMaximumPacket	= 256 * 1024;		// Largest value of the Gnutella.MaximumPacket setting
const uint32_t kNeighbourStep	= 2 * 1024 * 1024;	// Inflated input of a neighbour link
const uint32_t kNeighbourStall	= 1024 * 1024;		// Unparsed inflated input that closes a neighbour link
const uint32_t kBrowseStep		= 32 * 1024 * 1024;	// Inflated content of a host browse
const uint32_t kBrowseStall		= 0xFFFFFF + kG2Header + 1;	// Unparsed inflated content that stops a host browse: the largest G2 packet a browse can frame, with its header, and one byte

static_assert( kNeighbourStall > kMaximumPacket + kG2Header, "a neighbour link holds a packet of the largest size" );
static_assert( kBrowseStall >= 8 * kMaximumPacket, "a host browse holds a G1 packet of the largest size it accepts" );
static_assert( kBrowseStall > 0xFFFFFF + kG2Header, "a host browse holds a G2 packet of the largest size it can frame" );
static_assert( kNeighbourStall < kNeighbourStep && kBrowseStall < kBrowseStep, "each step has room for more output" );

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

// One step of a stream inflate with a bounded output.
//
// Inflates the nInput bytes at pInput with pStream, a stream set up by inflateInit(), into
// room at the end of a target, until the input is used up, the stream ends, or nAllowance
// bytes are written. fnReserve( nMax, nRoom ) makes room at the end of the target, sets nRoom
// to its size, from 1 to nMax bytes, and returns where it starts, or NULL when out of memory.
// fnCommit( nWritten ) adds the nWritten bytes written there to the target. fnInflate( pStream,
// nFlush ) is called in place of inflate().
//
// Sets nConsumed to the input bytes used; the caller removes them from its input. Output the
// stream still holds when the step stops comes out in the next step, even with no input.
// Returns Z_OK when the step stops with the stream open, Z_STREAM_END when the stream ends
// (bytes after its end are not consumed), or an error: Z_DATA_ERROR, Z_MEM_ERROR or
// Z_STREAM_ERROR.
template< class Reserve, class Commit, class InflateFunction >
int StreamStep(z_streamp pStream, const uint8_t* pInput, uint32_t nInput, uint32_t nAllowance,
	Reserve fnReserve, Commit fnCommit, InflateFunction fnInflate, uint32_t& nConsumed)
{
	nConsumed = 0;
	pStream->next_in  = const_cast< Bytef* >( pInput );
	pStream->avail_in = nInput;

	for ( uint32_t nWritten = 0 ; nWritten < nAllowance ; )
	{
		uint32_t nRoom = 0;
		uint8_t* const pOutput = fnReserve( nAllowance - nWritten, nRoom );
		if ( ! pOutput )
			return Z_MEM_ERROR;

		pStream->next_out  = pOutput;
		pStream->avail_out = nRoom;

		// Even with no input, inflate() delivers the output the stream still holds
		const int nResult = fnInflate( pStream, Z_SYNC_FLUSH );
		const uint32_t nOutput = nRoom - pStream->avail_out;
		fnCommit( nOutput );
		nWritten += nOutput;
		nConsumed = nInput - pStream->avail_in;

		switch ( nResult )
		{
		case Z_STREAM_END:
			return Z_STREAM_END;
		case Z_OK:
		case Z_BUF_ERROR:
			// Room left over means the input is used up and the stream holds nothing more
			if ( pStream->avail_out != 0 )
				return Z_OK;
			break;
		case Z_NEED_DICT:
			return Z_DATA_ERROR;
		default:
			return nResult;
		}
	}
	return Z_OK;
}

}
