//
// test_collection_page.cpp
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

// Tests shareaza/CollectionPage.h: a title, a name and a description show as they were typed, and
// a row carries the hash of its file. The expected pieces are HTML written by hand.

#include "CollectionPage.h"

#include <cstdio>
#include <cwchar>

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s\n", pszWhat );
}

// The two operators that CollectionPage.h asks for
struct Page
{
	wchar_t sz[ 16384 ];
	size_t nLength;

	Page() : nLength( 0 ) { sz[ 0 ] = 0; }

	void operator+=(wchar_t ch)
	{
		if ( nLength + 1 >= sizeof( sz ) / sizeof( sz[ 0 ] ) )
			return;
		sz[ nLength++ ] = ch;
		sz[ nLength ] = 0;
	}

	void operator+=(const wchar_t* psz)
	{
		for ( ; *psz ; ++psz )
			*this += *psz;
	}

	int Count(const wchar_t* psz) const
	{
		int n = 0;
		for ( const wchar_t* p = std::wcsstr( sz, psz ) ; p ; p = std::wcsstr( p + 1, psz ) )
			++n;
		return n;
	}
};

static const CollectionPage::Look g_oLook = { L"A & B", L"11", L"#ffffff", L"#000000", L"#0000ff", L"#123456", L"#fefefe", L"#eeeeee" };

static void Write(Page& oPage, const wchar_t* pszTitle, const wchar_t* pszAbout, const CollectionPage::Row& oRow, const wchar_t* pszLeftOut)
{
	CollectionPage::Begin( oPage, g_oLook, pszTitle, pszAbout );
	CollectionPage::Add( oPage, L"1", false, oRow );
	CollectionPage::Add( oPage, L"2", true, oRow );
	CollectionPage::End( oPage, pszLeftOut );
}

int main()
{
	const CollectionPage::Row oPlain = { L"urn:sha1:ABC", L"", L"song.mp3", L"3 MB", L"" };
	static Page strPlain;
	Write( strPlain, L"My music", L"", oPlain, L"" );
	Check( strPlain.Count( L"<h1>My music</h1>" ) == 1, "the title is the heading" );
	Check( strPlain.Count( L"font-family: 'A &#38; B'" ) == 1, "the font keeps its name" );
	Check( strPlain.Count( L"<a href=\"#\" urn=\"urn:sha1:ABC\">song.mp3</a>" ) == 2, "a row links its name to its hash" );
	Check( strPlain.Count( L"<td class=\"size\">3 MB</td>" ) == 2, "a row shows the size" );
	Check( strPlain.Count( L"<p" ) == 0 && strPlain.Count( L"<div" ) == 0, "no description, no paragraph" );
	Check( strPlain.Count( L"<tr class=\"odd\">" ) == 1, "every second row has its colour" );

	const CollectionPage::Row oFull = { L"urn:sha1:A&B", L"R&B/", L"a & b's.mp3", L"3 & MB", L"1 < 2\nlive" };
	static Page strFull;
	Write( strFull, L"Rock & Roll", L"The \"best\" of", oFull, L"12" );
	Check( strFull.Count( L"<h1>Rock &#38; Roll</h1>" ) == 1, "the title shows as typed" );
	Check( strFull.Count( L"<p class=\"about\">The &#34;best&#34; of</p>" ) == 1, "the description shows as typed" );
	Check( strFull.Count( L">R&#38;B/a &#38; b&#39;s.mp3</a>" ) == 2, "the path and the name show as typed" );
	Check( strFull.Count( L" urn=\"urn:sha1:A&#38;B\">" ) == 2, "the hash is written as typed" );
	Check( strFull.Count( L"<td class=\"size\">3 &#38; MB</td>" ) == 2, "the size shows as typed" );
	Check( strFull.Count( L"<div class=\"note\">1 &#60; 2 live</div>" ) == 2, "a file's description shows as typed, on one line" );
	Check( strFull.Count( L"... + 12<" ) == 1, "the number of files left out" );

	const CollectionPage::Row oHave = { L"urn:sha1:ABC", L"Album/", L"song.mp3", L"3 MB", L"", true };
	static Page strHave;
	CollectionPage::Add( strHave, L"1", false, oHave );
	CollectionPage::Add( strHave, L"2", false, oPlain );
	Check( strHave.Count( L"<a class=\"have\" href=\"#\" urn=\"urn:sha1:ABC\">&#10003; Album/song.mp3</a>" ) == 1, "a file that is already there has a mark" );
	Check( strHave.Count( L"&#10003;" ) == 1, "another file has none" );
	Check( strPlain.Count( L"a.have { color: #000000; }" ) == 1, "a file that is already there has the colour of the text" );

	// The longest text, with two more characters behind it
	const int nMax = CollectionPage::kMaxText;
	static wchar_t szLong[ CollectionPage::kMaxText + 3 ];
	for ( int i = 0 ; i < nMax ; ++i )
		szLong[ i ] = L'x';
	static Page oWhole, oCut, oPair;
	CollectionPage::Text( oWhole, szLong );
	Check( oWhole.nLength == size_t( nMax ) && oWhole.Count( L"..." ) == 0, "the longest text is whole" );
	szLong[ nMax ] = L'y';
	CollectionPage::Text( oCut, szLong );
	Check( oCut.nLength == size_t( nMax + 3 ) && oCut.Count( L"x..." ) == 1, "a longer text is cut" );
	szLong[ nMax - 1 ] = wchar_t( 0xD83D );
	szLong[ nMax ] = wchar_t( 0xDE00 );
	CollectionPage::Text( oPair, szLong );
	Check( oPair.nLength == size_t( nMax - 1 + 3 ) && oPair.Count( L"x..." ) == 1, "a character of two units is not cut in half" );

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed == 0 ? 0 : 1;
}
