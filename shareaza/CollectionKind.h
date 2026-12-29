//
// CollectionKind.h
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

// Which format CCollectionFile reads a file as, from its name, and when a file whose format did
// not load is read as a plain list of links instead. Header-only and free of MFC, so
// tests/collection-kind/ can build it with any compiler.

#pragma once

#include <cstddef>
#include <cwctype>
#include <vector>

namespace CollectionKind
{

namespace Detail
{

// Whether pszName is longer than pszExt and ends in it, ignoring case. pszExt is lower case.
inline bool EndsWith(const wchar_t* pszName, const wchar_t* pszExt)
{
	size_t nName = 0, nExt = 0;
	while ( pszName[ nName ] ) ++nName;
	while ( pszExt[ nExt ] ) ++nExt;
	if ( nName <= nExt )
		return false;
	for ( size_t i = 0 ; i < nExt ; ++i )
	{
		if ( static_cast< wchar_t >( std::towlower( pszName[ nName - nExt + i ] ) ) != pszExt[ i ] )
			return false;
	}
	return true;
}

} // namespace Detail

enum Kind
{
	Shareaza,	// .co or .collection
	EMule,		// .emulecollection
	DCList,		// .xml.bz2, a DC file list
	DCHubList,	// hublist.xml.bz2, a DC hub list: no collection
	Other
};

const unsigned long long kTextMax = 4 * 1024 * 1024;	// bytes read as a list of links
const size_t kLineMax = 64 * 1024;						// characters in one line of a list of links

// The format a file name gives, by its extension, ignoring case. The extension alone is no name.
inline Kind FromName(const wchar_t* pszName)
{
	if ( Detail::EndsWith( pszName, L".co" ) || Detail::EndsWith( pszName, L".collection" ) )
		return Shareaza;
	if ( Detail::EndsWith( pszName, L".emulecollection" ) )
		return EMule;
	if ( Detail::EndsWith( pszName, L"hublist.xml.bz2" ) )
		return DCHubList;
	if ( Detail::EndsWith( pszName, L".xml.bz2" ) )
		return DCList;
	return Other;
}

// Whether a file of nSize bytes whose own format did not load is read as a list of links: not a
// DC file list, which is compressed, and not a file larger than kTextMax.
inline bool ReadAsText(Kind nKind, unsigned long long nSize)
{
	return nKind != DCList && nKind != DCHubList && nSize <= kTextMax;
}

// Splits text read in pieces into lines. A line ends at '\n', which is not part of it. A line
// longer than kLineMax characters is left out whole.
class LineSplitter
{
public:
	LineSplitter() : m_bLong( false ) {}

	// Adds nText characters; calls oLine( const wchar_t* pLine, size_t nLine ) for each line they
	// complete.
	template< typename F >
	void Add(const wchar_t* pText, size_t nText, F oLine)
	{
		for ( size_t i = 0 ; i < nText ; ++i )
		{
			if ( pText[ i ] == L'\n' )
			{
				if ( ! m_bLong )
					oLine( m_pLine.data(), m_pLine.size() );
				m_pLine.clear();
				m_bLong = false;
			}
			else if ( m_bLong )
			{
			}
			else if ( m_pLine.size() == kLineMax )
			{
				m_pLine.clear();
				m_bLong = true;
			}
			else
			{
				m_pLine.push_back( pText[ i ] );
			}
		}
	}

	// Ends the text: calls oLine for a last line that has no '\n'.
	template< typename F >
	void End(F oLine)
	{
		if ( ! m_bLong && ! m_pLine.empty() )
			oLine( m_pLine.data(), m_pLine.size() );
		m_pLine.clear();
		m_bLong = false;
	}

private:
	std::vector< wchar_t >	m_pLine;
	bool					m_bLong;	// the current line is longer than kLineMax
};

} // namespace CollectionKind
