//
// BZipBound.h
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

// Decompressing bzip2 data into a buffer that grows up to a fixed output limit.
// Header-only and free of MFC, so tests/bzip-bound/ can build it with any compiler.

#pragma once

#include "InflateBound.h"
#include "../bzlib/bzlib.h"

namespace BZipBound
{

// Output limits, in bytes, for each kind of bzip2 data.
const uint32_t kDCFileList	= 128 * 1024 * 1024;	// DC file list
const uint32_t kDCHubList	= 8 * 1024 * 1024;		// DC hub list

// The zlib status that InflateBound::Inflate expects for a status of BZ2_bzBuffToBuffDecompress.
inline int ToZlibStatus(int nStatus)
{
	switch ( nStatus )
	{
	case BZ_OK:
		return Z_OK;
	case BZ_OUTBUFF_FULL:
		return Z_BUF_ERROR;
	default:
		return Z_DATA_ERROR;
	}
}

// Decompresses the nInput bytes of bzip2 data at pInput into a buffer from fnAllocate that
// grows until the output fits or reaches nMaxOutput, as InflateBound::Inflate does.
// Returns true with nOutput set when the output fits, false otherwise.
template< class Allocator >
bool Decompress(Allocator fnAllocate, const uint8_t* pInput, uint32_t nInput, uint32_t nMaxOutput, uint32_t& nOutput)
{
	const auto fnStep = [pInput, nInput]( uint8_t* pOutput, uLongf* pnOutput ) -> int
	{
		unsigned int nWritten = static_cast< unsigned int >( *pnOutput );
		const int nResult = BZ2_bzBuffToBuffDecompress( reinterpret_cast< char* >( pOutput ), &nWritten,
			const_cast< char* >( reinterpret_cast< const char* >( pInput ) ), nInput, 0, 0 );
		*pnOutput = nWritten;
		return ToZlibStatus( nResult );
	};
	return InflateBound::Inflate( fnAllocate, fnStep, nInput, nMaxOutput, nOutput );
}

}
