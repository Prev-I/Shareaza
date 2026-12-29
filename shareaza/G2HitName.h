//
// G2HitName.h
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

// The name and the size of a file in a Gnutella2 query hit, as CQueryHit::ReadG2Packet reads them from
// the children of /QH2/H. Header-only and free of MFC, so tests/g2-hit-name/ can build it with any
// compiler.

#pragma once

#include <cstddef>
#include <cstdint>

namespace G2HitName
{

const size_t	kInlineSize	= 4;	// The size in front of the name

// Gets the DN and SZ children of one file in the order they come, and tells the two forms of DN apart
// once all are read: the protocol documents give no order. The results are valid after Finish.
class CNameAndSize
{
public:
	explicit CNameAndSize(bool bBigEndian)
		: m_bBigEndian( bBigEndian ), m_pName( nullptr ), m_nName( 0 ), m_bName( false ), m_bSize( false ), m_nSize( 0 ) {}

	// The payload of DN. The data must stay in place until the name is read. A file has one DN: any other is ignored.
	void OnName(const uint8_t* pData, size_t nLength)
	{
		if ( m_bName )
			return;
		m_pName = pData;
		m_nName = nLength;
		m_bName = true;
	}

	// The payload of SZ. False if it is not a size.
	bool OnSize(const uint8_t* pData, size_t nLength)
	{
		if ( nLength != 4 && nLength != 8 )
			return false;
		m_nSize = Integer( pData, nLength );
		m_bSize = true;
		return true;
	}

	// Call once, after the last child. False if DN is not valid.
	bool Finish()
	{
		if ( ! m_bName )
			return true;

		if ( ! m_bSize )
		{
			// No SZ: DN is the size and the name
			if ( m_nName <= kInlineSize )
				return false;
			m_nSize = Integer( m_pName, kInlineSize );
			m_bSize = true;
		}
		else if ( m_nName < kInlineSize || Integer( m_pName, kInlineSize ) != 0 )
			return true;	// SZ: DN is the name alone
		// else GnucDNA, which writes four zero octets in front of the name and sends SZ too

		m_pName += kInlineSize;
		m_nName -= kInlineSize;
		return true;
	}

	bool			HasName() const		{ return m_bName; }
	const uint8_t*	Name() const		{ return m_pName; }
	size_t			NameLength() const	{ return m_nName; }
	bool			HasSize() const		{ return m_bSize; }
	uint64_t		Size() const		{ return m_nSize; }

private:
	uint64_t Integer(const uint8_t* pData, size_t nLength) const
	{
		uint64_t nValue = 0;
		for ( size_t i = 0 ; i < nLength ; ++i )
			nValue = ( nValue << 8 ) | pData[ m_bBigEndian ? i : nLength - 1 - i ];
		return nValue;
	}

	const bool		m_bBigEndian;
	const uint8_t*	m_pName;
	size_t			m_nName;
	bool			m_bName;
	bool			m_bSize;
	uint64_t		m_nSize;
};

} // namespace G2HitName
