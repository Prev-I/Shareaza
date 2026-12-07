//
// GGEPRead.h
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

// Reading from the data of a GGEP item, as CGGEPItem::Read does.
// Header-only and free of MFC, so tests/ggep-read/ can build it with any compiler.

#pragma once

#include <cstdint>
#include <cstring>

namespace GGEPRead
{

// Reads nRequest bytes at nPosition from the nLength bytes at pBuffer into pData. Copies
// at most the bytes that remain after nPosition and fills the rest of the nRequest bytes
// with zeros. Returns the number of bytes copied. A request of zero or fewer bytes
// leaves pData untouched.
inline uint32_t Read(const uint8_t* pBuffer, uint32_t nLength, uint32_t nPosition, void* pData, int nRequest)
{
	if ( nRequest <= 0 )
		return 0;

	const uint32_t nWanted = static_cast< uint32_t >( nRequest );
	const uint32_t nRemaining = nPosition < nLength ? nLength - nPosition : 0;
	const uint32_t nCopy = nWanted < nRemaining ? nWanted : nRemaining;

	uint8_t* const pOut = static_cast< uint8_t* >( pData );
	if ( nCopy )
		std::memcpy( pOut, pBuffer + nPosition, nCopy );
	std::memset( pOut + nCopy, 0, nWanted - nCopy );
	return nCopy;
}

}
