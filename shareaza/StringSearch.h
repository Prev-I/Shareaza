//
// StringSearch.h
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

// The case-independent search behind _tcsnistr, with the lower-case mapping
// passed in. Header-only and free of MFC, so tests/string-search/ can build it
// with any compiler.

#pragma once

#include <cstddef>

namespace StringSearch
{

// Finds the first nLength characters of pszSubString in pszString, comparing
// characters after mapping both through lower. Returns where the match starts,
// or NULL if there is none or either string is empty or nLength is 0.
template< typename Lower >
const wchar_t* FindNoCase(const wchar_t* pszString, const wchar_t* pszSubString, size_t nLength, const Lower& lower)
{
	if ( ! *pszString || ! *pszSubString || ! nLength ) return NULL;

	const wchar_t cFirstPatternChar = lower( *pszSubString );

	for ( ; ; ++pszString )
	{
		while ( *pszString && lower( *pszSubString )
			!= cFirstPatternChar ) ++pszString;

		if ( !*pszString )
			return NULL;

		size_t i = 0;
		while ( ++i < nLength )
		{
			if ( const wchar_t cStringChar = lower( pszString[ i ] ) )
			{
				if ( cStringChar != lower( pszSubString[ i ] ) )
					break;
			}
			else
			{
				return NULL;
			}
		}

		if ( i == nLength )
			return pszString;
	}
}

}
