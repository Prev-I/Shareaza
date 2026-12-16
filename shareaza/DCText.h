//
// DCText.h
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

// Converts the text of an NMDC command.
// Header-only and free of MFC. It needs <windows.h>, which the including file provides.

#pragma once

#include <climits>
#include <string>

inline std::string DCEncodeText(const wchar_t* pszText, int nLength, unsigned int nCodePage = CP_ACP)
{
	std::string sBytes;
	if ( pszText == NULL || nLength <= 0 || nLength > INT_MAX / 4 )
		return sBytes;

	const unsigned int nPage = ( nCodePage == CP_ACP ) ? ::GetACP() : nCodePage;

	// One call into a buffer large enough for any code page:
	// none takes more than four bytes for a UTF-16 code unit.
	sBytes.resize( (size_t)nLength * 4 );

	// CP_UTF8 accepts no flag other than WC_ERR_INVALID_CHARS
	const int nBytes = ::WideCharToMultiByte( nPage, ( nPage == CP_UTF8 ) ? 0 : WC_NO_BEST_FIT_CHARS,
		pszText, nLength, &sBytes[ 0 ], (int)sBytes.size(), NULL, NULL );

	sBytes.resize( nBytes > 0 ? nBytes : 0 );

	// In a double-byte code page, check the text one character at a time
	CPINFO pInfo = {};
	if ( ::GetCPInfo( nPage, &pInfo ) && pInfo.MaxCharSize == 2 )
	{
		for ( size_t i = 0; i + 1 < sBytes.size(); ++i )
		{
			if ( ! ::IsDBCSLeadByteEx( nPage, (BYTE)sBytes[ i ] ) )
				continue;

			if ( sBytes[ i + 1 ] == '|' )
				sBytes.replace( i, 2, 1, '?' );
			else
				++i;
		}
	}

	return sBytes;
}
