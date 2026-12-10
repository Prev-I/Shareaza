//
// QueryHashWord.h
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

// The QRP word hash of Gnutella query routing tables, on UTF-16 units.
// Header-only and free of MFC, so tests/query-hash/ can build it with any compiler.

#pragma once

#include <cctype>
#include <cstddef>
#include <cstdint>

namespace QueryHash
{

inline uint32_t HashWord(const wchar_t* pszString, size_t nLength, uint32_t nBits)
{
	uint32_t nNumber = 0;
	unsigned nByte = 0;

	for ( ; nLength ; --nLength, ++pszString )
	{
		// A known bad using of tolower() with unicode chars but as is...
		nNumber ^= (uint32_t)( std::tolower( (int)*pszString ) & 0xFF ) << ( nByte * 8 );
		nByte = ( nByte + 1 ) & 3;
	}

	return ( nNumber * 0x4F1BBCDCu ) >> ( 32 - nBits );
}

}
