//
// ExportFormat.h
//
// Copyright (c) Shareaza Development Team, 2027.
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

// Rules for an exported list of files. Header-only and free of MFC, so tests/export-format/ can build it with any compiler.

#pragma once

#include <cstddef>
#include <cwchar>

namespace ExportFormat
{

// A format with a tag in it makes a page, any other one makes plain text.
inline bool IsHTML(const wchar_t* pszFormat)
{
	return std::wcschr( pszFormat, L'<' ) != 0;
}

// An address of a kind that a file's source has.
inline bool IsSource(const wchar_t* pszURL)
{
	static const wchar_t* const pszKinds[] = { L"http://", L"https://", L"ftp://", L"ed2kftp://", L"btc://", L"dchub://" };
	for ( std::size_t nKind = 0 ; nKind < sizeof( pszKinds ) / sizeof( pszKinds[ 0 ] ) ; ++nKind )
	{
		const wchar_t* pszKind = pszKinds[ nKind ];
		const wchar_t* pszChar = pszURL;
		for ( ; *pszKind ; ++pszKind, ++pszChar )
		{
			const wchar_t ch = ( *pszChar >= L'A' && *pszChar <= L'Z' ) ? static_cast< wchar_t >( *pszChar + 32 ) : *pszChar;
			if ( ch != *pszKind )
				break;
		}
		if ( ! *pszKind )
			return true;
	}
	return false;
}

// Writes the format with each token replaced by the value of the same index. S has operator+= for a
// character and for a string, and a cast to const wchar_t*.
template< typename S >
inline S Expand(const wchar_t* pszFormat, const wchar_t* const* ppszTokens, const S* pValues, std::size_t nCount)
{
	S strOutput;
	while ( *pszFormat )
	{
		std::size_t nToken = 0;
		std::size_t nLength = 0;
		for ( ; nToken < nCount ; ++nToken )
		{
			nLength = std::wcslen( ppszTokens[ nToken ] );
			if ( std::wcsncmp( pszFormat, ppszTokens[ nToken ], nLength ) == 0 )
				break;
		}

		if ( nToken < nCount )
		{
			strOutput += static_cast< const wchar_t* >( pValues[ nToken ] );
			pszFormat += nLength;
		}
		else
			strOutput += *pszFormat++;
	}
	return strOutput;
}

} // namespace ExportFormat
