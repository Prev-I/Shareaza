//
// PacketGrow.h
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

// The size a packet's buffer must have before more bytes are written to it.
// Header-only and free of MFC, so tests/packet-grow/ can build it with any compiler.

#pragma once

#include <cstdint>

namespace PacketGrow
{

// A buffer of nBuffer bytes holds nLength bytes, and nAdd more are to be written.
// When they fit, nNewBuffer is nBuffer. When they do not, the buffer grows by nAdd or
// by nGrow, whichever is more. Returns false, leaving nNewBuffer alone, when the
// bytes to hold or the new size cannot be counted in 32 bits.
inline bool NewSize(uint32_t nLength, uint32_t nBuffer, uint32_t nAdd, uint32_t nGrow, uint32_t& nNewBuffer)
{
	if ( nAdd > UINT32_MAX - nLength )
		return false;
	if ( nLength + nAdd <= nBuffer )
	{
		nNewBuffer = nBuffer;
		return true;
	}

	const uint32_t nStep = nAdd > nGrow ? nAdd : nGrow;
	if ( nStep > UINT32_MAX - nBuffer )
		return false;

	nNewBuffer = nBuffer + nStep;
	return true;
}

}
