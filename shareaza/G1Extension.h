//
// G1Extension.h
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


// The extensions that follow a G1 query or query hit result.
// Header-only and free of MFC, so tests/g1-extension/ can build it with any compiler.

#pragma once

#include <cstdint>

namespace G1Extension
{

// Ends a HUGE or XML extension, as a null byte does.
constexpr uint8_t kSeparator = 0x1C;

// Number of bytes in the extension that starts at pData: up to the first separator or null
// byte, or all nRemaining bytes when neither comes first.
inline uint32_t Length(const uint8_t* pData, uint32_t nRemaining)
{
	uint32_t nLength = 0;
	for ( ; nLength < nRemaining && pData[ nLength ] != kSeparator && pData[ nLength ] ; ++nLength );
	return nLength;
}

}	// namespace G1Extension
