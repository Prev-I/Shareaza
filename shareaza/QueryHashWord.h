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

// Rules of query routing tables: the QRP word hash, on UTF-16 units, the table size,
// the parts of a table patch, and the budget for table updates.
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

// The limits this client keeps: 64 to 16777216 slots.
const uint32_t kMinTableBits = 6;
const uint32_t kMaxTableBits = 24;

// A table has a power of two slots. Sets nBits to that power, the width of the hashes
// that index the table. Returns false, leaving nBits alone, for any other size.
inline bool TableBits(uint32_t nSize, uint32_t& nBits)
{
	for ( uint32_t nTry = kMinTableBits ; nTry <= kMaxTableBits ; ++nTry )
	{
		if ( nSize == 1u << nTry )
		{
			nBits = nTry;
			return true;
		}
	}
	return false;
}

// The parts of a patch come in order from 1, each with the same total.
class PatchParts
{
public:
	PatchParts() : m_nLast( 0 ), m_nTotal( 0 ) {}

	// Whether the next part may be nPart of nTotal. Part 1 starts a new patch.
	bool Take(uint8_t nPart, uint8_t nTotal)
	{
		if ( nPart < 1 || nPart > nTotal )
			return false;
		if ( nPart > 1 && ( nPart != m_nLast + 1 || nTotal != m_nTotal ) )
			return false;

		m_nLast = static_cast< uint8_t >( nPart < nTotal ? nPart : 0 );
		m_nTotal = nTotal;
		return true;
	}

	// Forgets a patch that has not ended.
	void Clear()
	{
		m_nLast = 0;
	}

private:
	uint8_t m_nLast;		// 0 when no patch is under way
	uint8_t m_nTotal;
};

// The most bytes that the parts of a patch may hold together, compressed or not, when the
// patch is nExpected bytes long uncompressed. The margin is wider than the few bytes that
// deflate adds to data that does not compress.
inline uint32_t MaxPatchBytes(uint32_t nExpected)
{
	return nExpected + nExpected / 8 + 1024;
}

const uint32_t kPartBytes = 1024;
const uint32_t kMaxParts = 255;

// The bytes of each part but the last, when this client sends a patch of nPatch bytes:
// a multiple of kPartBytes.
inline uint32_t PartBytes(uint32_t nPatch)
{
	const uint32_t nMost = kPartBytes * kMaxParts;
	return kPartBytes * ( nPatch / nMost + ( nPatch % nMost || ! nPatch ? 1 : 0 ) );
}

// The number of those parts.
inline uint32_t PartCount(uint32_t nPatch)
{
	const uint32_t nPart = PartBytes( nPatch );
	return nPatch / nPart + ( nPatch % nPart ? 1 : 0 );
}

// The budget counts table slots. An update counts for at least kMinSlots of them.
const uint32_t kMinSlots = 1u << 16;

inline uint32_t PatchSlots(uint32_t nSlots)
{
	return nSlots > kMinSlots ? nSlots : kMinSlots;
}

// A reset counts for the larger of the old and the new table.
inline uint32_t ResetSlots(uint32_t nOldSlots, uint32_t nNewSlots)
{
	return PatchSlots( nOldSlots > nNewSlots ? nOldSlots : nNewSlots );
}

const uint64_t kBurst = 4ull << kMaxTableBits;				// Four updates of the largest table
const uint64_t kPerSecond = 1ull << ( kMaxTableBits - 5 );	// One more every 32 seconds

// The budget for table updates. Times are seconds on a clock that
// may wrap; a clock that goes back fills the budget again.
class UpdateBudget
{
public:
	UpdateBudget() : m_nLeft( kBurst ), m_tLast( 0 ) {}

	// Whether the budget covers nSlots at tNow. If it does not, nothing is taken.
	bool Charge(uint32_t nSlots, uint32_t tNow)
	{
		m_nLeft += uint32_t( tNow - m_tLast ) * kPerSecond;
		if ( m_nLeft > kBurst )
			m_nLeft = kBurst;
		m_tLast = tNow;

		if ( nSlots > m_nLeft )
			return false;
		m_nLeft -= nSlots;
		return true;
	}

private:
	uint64_t m_nLeft;
	uint32_t m_tLast;
};

}
