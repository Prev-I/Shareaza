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

inline std::vector< uint8_t > Encode(const uint8_t* pData, size_t nLength)
{
	std::vector< uint8_t > oEncoded;
	const uint8_t* pRange = nullptr;
	size_t nRange = 0;
	for ( const uint8_t* pIn = pData ; pIn != pData + nLength ; ++pIn )
	{
		if ( *pIn == 0 )
		{
			if ( pRange )
			{
				oEncoded.push_back( static_cast< uint8_t >( nRange + 1 ) );
				oEncoded.insert( oEncoded.end(), pRange, pRange + nRange );
				pRange = nullptr;
				nRange = 0;
			}
			else
			{
				oEncoded.push_back( 1 );
			}
		}
		else if ( pRange )
		{
			if ( ++nRange == 254 )
			{
				oEncoded.push_back( 255 );
				oEncoded.insert( oEncoded.end(), pRange, pRange + 254 );
				pRange = nullptr;
				nRange = 0;
			}
		}
		else
		{
			pRange = pIn;
			nRange = 1;
		}
	}

	if ( pRange )
	{
		oEncoded.push_back( static_cast< uint8_t >( nRange + 1 ) );
		oEncoded.insert( oEncoded.end(), pRange, pRange + nRange );
	}

	return oEncoded;
}

// False when the input is malformed: a zero code byte, or a group that runs past the end.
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

		if ( nCode != 0xFF )
			oDecoded.push_back( 0 );
	}
	return true;
}

}
