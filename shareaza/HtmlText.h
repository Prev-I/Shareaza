//
// HtmlText.h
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

// Plain text as HTML. Header-only and free of MFC, so tests/html-text/ can build it with any
// compiler.

#pragma once

namespace HtmlText
{

// The character reference to write for ch, or NULL when ch stands for itself.
inline const wchar_t* Reference(wchar_t ch)
{
	switch ( ch )
	{
	case L'&':	return L"&#38;";
	case L'<':	return L"&#60;";
	case L'>':	return L"&#62;";
	case L'"':	return L"&#34;";
	case L'\'':	return L"&#39;";
	case L'\\':	return L"&#92;";
	case L'$':	return L"&#36;";
	default:	return 0;
	}
}

// Appends the text to a string that has operator+= for a character and for a string.
template< typename S >
inline void Append(S& strHTML, const wchar_t* pszText)
{
	for ( ; *pszText ; ++pszText )
	{
		if ( const wchar_t* pszReference = Reference( *pszText ) )
			strHTML += pszReference;
		else
			strHTML += *pszText;
	}
}

template< typename S >
inline S Encode(const wchar_t* pszText)
{
	S strHTML;
	Append( strHTML, pszText );
	return strHTML;
}

} // namespace HtmlText
