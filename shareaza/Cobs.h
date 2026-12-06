//
// Cobs.h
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

// Consistent Overhead Byte Stuffing, as GGEP uses it for items flagged COBS.
// Header-only and free of MFC, so tests/cobs/ can build it with any compiler.

#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace Cobs
{

// A group is a code byte n followed by n - 1 non-zero bytes, and stands for those bytes
// and a zero. A full group, code 0xFF, carries 254 bytes and no zero. The zero the last
// group stands for is not part of the data.
const uint8_t kFullGroup = 0xFF;

// Returns the encoding, which holds no zero byte. When the data ends with a full group,
// no group follows it.
inline std::vector< uint8_t > Encode(const uint8_t* pData, size_t nLength)
{
	std::vector< uint8_t > oEncoded;
	oEncoded.reserve( nLength + nLength / 254 + 1 );
	size_t nCodeAt = 0;
	oEncoded.push_back( 1 );
	bool bFullGroupClosed = false;

	for ( const uint8_t* pIn = pData ; pIn != pData + nLength ; ++pIn )
	{
		if ( *pIn != 0 )
		{
			oEncoded.push_back( *pIn );
			++oEncoded[ nCodeAt ];
		}
		if ( *pIn == 0 || oEncoded[ nCodeAt ] == kFullGroup )
		{
			bFullGroupClosed = oEncoded[ nCodeAt ] == kFullGroup;
			nCodeAt = oEncoded.size();
			oEncoded.push_back( 1 );
		}
	}

	if ( bFullGroupClosed && oEncoded[ nCodeAt ] == 1 )
		oEncoded.pop_back();

	return oEncoded;
}

// Returns exactly the bytes Encode was given. False when the input is malformed:
// a zero code byte, or a group that runs past the end.
inline bool Decode(const uint8_t* pData, size_t nLength, std::vector< uint8_t >& oDecoded)
{
	oDecoded.clear();
	for ( size_t nPos = 0 ; nPos < nLength ; )
	{
		const uint8_t nCode = pData[ nPos ];
		if ( nCode == 0 || nCode > nLength - nPos )
			return false;

		oDecoded.insert( oDecoded.end(), pData + nPos + 1, pData + nPos + nCode );
		nPos += nCode;

		if ( nCode != kFullGroup && nPos < nLength )
			oDecoded.push_back( 0 );
	}
	return true;
}

}
