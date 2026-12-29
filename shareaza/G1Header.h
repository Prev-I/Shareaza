//
// G1Header.h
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

// The 23-octet header that starts every Gnutella packet, as a wrapped G1 packet
// carries it after its G2 children. Header-only and free of MFC, so tests/g1-header/
// can build it with any compiler.

#pragma once

#include <cstddef>
#include <cstdint>

namespace G1Header
{

// GUID (16 octets), type, TTL, hops, then the payload length (4 octets, little-endian).
const size_t kSize = 23;
const size_t kLengthOffset = 19;

// pHeader is the first of nRemaining octets and holds a header. Returns true and
// sets nPayload when the header and the payload its length field announces both
// lie within those octets.
inline bool WrappedLength(const uint8_t* pHeader, size_t nRemaining, uint32_t& nPayload)
{
	if ( nRemaining < kSize )
		return false;

	const uint8_t* pField = pHeader + kLengthOffset;
	const uint32_t nLength = uint32_t( pField[ 0 ] )
		| uint32_t( pField[ 1 ] ) << 8
		| uint32_t( pField[ 2 ] ) << 16
		| uint32_t( pField[ 3 ] ) << 24;
	if ( nLength > nRemaining - kSize )
		return false;

	nPayload = nLength;
	return true;
}

}
