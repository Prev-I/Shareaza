//
// test_html_text.cpp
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

// Tests shareaza/HtmlText.h: plain text written into a page shows as it was typed. The expected
// references are the code points of the characters in ASCII, which HTML reads in decimal.

#include "HtmlText.h"

#include <cstdio>
#include <cwchar>

static int g_nChecks = 0;
static int g_nFailed = 0;

// The two operators that HtmlText.h asks for
struct Text
{
	wchar_t szText[ 128 ];
	size_t nLength;

	Text() : nLength( 0 ) { szText[ 0 ] = 0; }

	void operator+=(wchar_t ch)
	{
		szText[ nLength++ ] = ch;
		szText[ nLength ] = 0;
	}

	void operator+=(const wchar_t* psz)
	{
		for ( ; *psz ; ++psz )
			*this += *psz;
	}
};

static void CheckASCII(const wchar_t* pszText, const wchar_t* pszWant, const char* pszWhat)
{
	const Text strHTML = HtmlText::EncodeASCII< Text >( pszText );
	++g_nChecks;
	if ( std::wcscmp( strHTML.szText, pszWant ) == 0 )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s: got %ls\n", pszWhat, strHTML.szText );
}

static void Check(const wchar_t* pszText, const wchar_t* pszWant, const char* pszWhat)
{
	const Text strHTML = HtmlText::Encode< Text >( pszText );
	++g_nChecks;
	if ( std::wcscmp( strHTML.szText, pszWant ) == 0 )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s: got %ls\n", pszWhat, strHTML.szText );
}

int main()
{
	Check( L"", L"", "no text" );
	Check( L"Open File", L"Open File", "a text with no special character" );
	Check( L"caf\x00E9 \x65E5", L"caf\x00E9 \x65E5", "letters outside ASCII stay" );
	Check( L"Rock & Roll", L"Rock &#38; Roll", "ampersand" );
	Check( L"a < b > c", L"a &#60; b &#62; c", "angle brackets" );
	Check( L"12\" disc", L"12&#34; disc", "double quote" );
	Check( L"Don't", L"Don&#39;t", "single quote" );
	Check( L"images\\a.png", L"images&#92;a.png", "backslash" );
	Check( L"5$", L"5&#36;", "dollar sign" );
	Check( L"&lt;", L"&#38;lt;", "a reference that was typed shows as typed" );

	// The code points are those of the Unicode tables, in decimal
	CheckASCII( L"", L"", "ASCII: no text" );
	CheckASCII( L"Rock & Roll", L"Rock&#32;&#38;&#32;Roll", "ASCII: ampersand and spaces" );
	CheckASCII( L"caf\x00E9", L"caf&#233;", "ASCII: a letter of Latin-1" );
	CheckASCII( L"\x65E5", L"&#26085;", "ASCII: a letter above Latin-1" );
	CheckASCII( L"\xD83D\xDE00.", L"&#128512;.", "ASCII: a character of two UTF-16 units" );
	CheckASCII( L"\xD83D.", L"&#65533;.", "ASCII: half a character" );
	CheckASCII( L"a\tb", L"a&#9;b", "ASCII: a tab" );

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed == 0 ? 0 : 1;
}
