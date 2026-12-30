//
// G2HitUrn.h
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

// The kind of hash that a /QH2/H/URN child of a Gnutella2 query hit carries, as CQueryHit::ReadG2Packet
// reads it. Header-only and free of MFC, so tests/g2-hit-urn/ can build it with any compiler.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace G2HitUrn
{

enum class Kind
{
	Invalid,	// Not a label and its hash
	Unknown,	// A label that is not on the list
	SHA1,
	Bitprint,	// SHA1, then Tiger
	Tiger,
	ED2K,
	BTH,
	MD5
};

// The payload is a label, a zero octet and the hash or hashes that the label stands for.
inline Kind Read(const uint8_t* pData, size_t nLength)
{
	const void* pEnd = nLength ? std::memchr( pData, 0, nLength ) : nullptr;
	if ( ! pEnd || pEnd == pData )
		return Kind::Invalid;

	const char* pszLabel = reinterpret_cast< const char* >( pData );
	const size_t nHash = nLength - ( static_cast< const uint8_t* >( pEnd ) - pData ) - 1;

	static const struct { const char* pszLabel; size_t nHash; Kind nKind; } pKnown[] =
	{
		{ "sha1",			20,	Kind::SHA1 },
		{ "bp",				44,	Kind::Bitprint },
		{ "bitprint",		44,	Kind::Bitprint },
		{ "ttr",			24,	Kind::Tiger },
		{ "tree:tiger/",	24,	Kind::Tiger },
		{ "ed2k",			16,	Kind::ED2K },
		{ "btih",			20,	Kind::BTH },
		{ "md5",			16,	Kind::MD5 }
	};

	for ( const auto& oKnown : pKnown )
	{
		if ( std::strcmp( pszLabel, oKnown.pszLabel ) == 0 )
			return nHash >= oKnown.nHash ? oKnown.nKind : Kind::Invalid;
	}

	return Kind::Unknown;
}

} // namespace G2HitUrn
