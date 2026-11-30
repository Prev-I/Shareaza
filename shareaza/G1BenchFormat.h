//
// G1BenchFormat.h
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

// Record encoding of the Gnutella 1 bench trace.
// Header-only and free of MFC, so tests/g1-trace/ can build it with any compiler.
//
// File: magic, then records. Record: u64 LE Unix time in ms, u8 kind
// (0 message, 1 annotation).
// Message: u8 flags, 16 bytes peer address (IPv4 in the first 4, rest zero),
// u16 BE port, then the Gnutella message (23-byte header + payload) unchanged.
// Annotation: u16 LE length, then that many bytes of UTF-8.

#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace G1Bench
{

constexpr uint8_t kMagic[8] = { 0x47, 0x31, 0x42, 0x45, 0x4E, 0x43, 0x48, 0x01 };

enum Flag : uint8_t
{
	UDP  = 0x01,
	TCP  = 0x02,
	IPV4 = 0x04,
	IPV6 = 0x08,
	TO   = 0x10,
	CTRL = 0x20
};

inline void AppendMagic(std::vector<uint8_t>& out)
{
	out.insert( out.end(), kMagic, kMagic + sizeof kMagic );
}

inline void AppendTime(std::vector<uint8_t>& out, uint64_t nTimeMs)
{
	for ( int i = 0; i < 8; ++i )
		out.push_back( static_cast<uint8_t>( nTimeMs >> ( 8 * i ) ) );
}

// nAddrLen is 4 or 16; nPort is in host order.
inline void AppendMessage(std::vector<uint8_t>& out, uint64_t nTimeMs, bool bUDP, bool bOutgoing,
	const uint8_t* pAddr, size_t nAddrLen, uint16_t nPort,
	const uint8_t* pMessage, size_t nMessageLen)
{
	const bool bV6 = ( nAddrLen == 16 );
	uint8_t nFlags = static_cast<uint8_t>( ( bUDP ? UDP : TCP ) | ( bV6 ? IPV6 : IPV4 ) | ( bOutgoing ? TO : 0 ) );

	out.reserve( out.size() + 8 + 1 + 19 + nMessageLen );
	AppendTime( out, nTimeMs );
	out.push_back( 0 );
	out.push_back( nFlags );
	for ( size_t i = 0; i < 16; ++i )
		out.push_back( static_cast<uint8_t>( i < nAddrLen ? pAddr[i] : 0 ) );
	out.push_back( static_cast<uint8_t>( nPort >> 8 ) );
	out.push_back( static_cast<uint8_t>( nPort ) );
	out.insert( out.end(), pMessage, pMessage + nMessageLen );
}

// Cuts the text to at most 65535 bytes, at a UTF-8 character boundary.
inline void AppendAnnotation(std::vector<uint8_t>& out, uint64_t nTimeMs, const std::string& sUtf8)
{
	size_t nLen = sUtf8.size();
	if ( nLen > 65535 )
	{
		nLen = 65535;
		// Back up over continuation bytes so the cut lands before a lead byte.
		while ( nLen > 0 && ( static_cast<uint8_t>( sUtf8[ nLen ] ) & 0xC0 ) == 0x80 )
			--nLen;
	}

	out.reserve( out.size() + 8 + 1 + 2 + nLen );
	AppendTime( out, nTimeMs );
	out.push_back( 1 );
	out.push_back( static_cast<uint8_t>( nLen ) );
	out.push_back( static_cast<uint8_t>( nLen >> 8 ) );
	out.insert( out.end(), sUtf8.begin(), sUtf8.begin() + nLen );
}

} // namespace G1Bench
