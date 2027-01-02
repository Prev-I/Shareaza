//
// test_export_format.cpp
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

// Tests shareaza/ExportFormat.h. The expected lines are written by hand from the presets of the export
// dialog.

#include "ExportFormat.h"

#include <cstdio>
#include <cwchar>

static int g_nChecks = 0;
static int g_nFailed = 0;

struct Text
{
	wchar_t szText[ 128 ];
	size_t nLength;

	Text() : nLength( 0 ) { szText[ 0 ] = 0; }
	Text(const wchar_t* psz) : nLength( 0 ) { szText[ 0 ] = 0; *this += psz; }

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

	operator const wchar_t*() const { return szText; }
};

static void Check(bool bPassed, const char* pszWhat)
{
	++g_nChecks;
	if ( bPassed )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s\n", pszWhat );
}

static void CheckLine(const wchar_t* pszFormat, const wchar_t* pszWant, const char* pszWhat)
{
	static const wchar_t* const pszTokens[] = { L"[Name]", L"[NameURI]", L"[Size]" };
	const Text pValues[] = { L"Open File.txt", L"Open%20File.txt", L"" };
	const Text strLine = ExportFormat::Expand( pszFormat, pszTokens, pValues, 3 );
	Check( std::wcscmp( strLine, pszWant ) == 0, pszWhat );
}

int main()
{
	CheckLine( L"", L"", "no format" );
	CheckLine( L"list", L"list", "a format without a token" );
	CheckLine( L"[Name]", L"Open File.txt", "one token" );
	CheckLine( L"<a href=\"[NameURI]\">[Name]</a><br>", L"<a href=\"Open%20File.txt\">Open File.txt</a><br>", "two tokens with text around them" );
	CheckLine( L"[Name] [Name]", L"Open File.txt Open File.txt", "a token that the format has twice" );
	CheckLine( L"([Size])", L"()", "a token without a value" );
	CheckLine( L"[Other] [name] [Name", L"[Other] [name] [Name", "text in brackets that is no token" );

	Check( ! ExportFormat::IsHTML( L"[Magnet]" ), "a format without a tag makes text" );
	Check( ExportFormat::IsHTML( L"[Name]<br>" ), "a format with a tag makes a page" );

	Check( ExportFormat::IsSource( L"http://192.0.2.1:6346/" ), "HTTP source" );
	Check( ExportFormat::IsSource( L"HTTPS://example.com/" ), "HTTPS source, capitals" );
	Check( ExportFormat::IsSource( L"ftp://example.com/a" ), "FTP source" );
	Check( ExportFormat::IsSource( L"ed2kftp://192.0.2.1:4662/" ), "eDonkey source" );
	Check( ExportFormat::IsSource( L"btc://192.0.2.1:6881//" ), "BitTorrent source" );
	Check( ExportFormat::IsSource( L"dchub://example.com:411/" ), "Direct Connect source" );
	Check( ! ExportFormat::IsSource( L"" ), "no source" );

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed == 0 ? 0 : 1;
}
