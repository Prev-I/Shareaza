//
// test_collection_kind.cpp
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

// Tests shareaza/CollectionKind.h. Expected values are the file extensions CCollectionFile has
// always read, and the 4 MiB text limit this change sets, stated as literals.

#include "CollectionKind.h"

#include <cstdio>
#include <cwchar>
#include <vector>

using namespace CollectionKind;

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

static void TestFromName()
{
	Check( FromName( L"album.co" ) == Shareaza, ".co is a Shareaza collection" );
	Check( FromName( L"album.CO" ) == Shareaza, ".CO, any case" );
	Check( FromName( L"album.collection" ) == Shareaza, ".collection is a Shareaza collection" );
	Check( FromName( L"set.emulecollection" ) == EMule, ".emulecollection is an eMule collection" );
	Check( FromName( L"set.eMuleCollection" ) == EMule, ".eMuleCollection, any case" );
	Check( FromName( L"files.xml.bz2" ) == DCList, ".xml.bz2 is a DC file list" );
	Check( FromName( L"Files.XML.BZ2" ) == DCList, ".XML.BZ2, any case" );
	Check( FromName( L"archive.tar.bz2" ) == Other, "another double extension is Other" );
	Check( FromName( L"archive.bz2" ) == Other, "another single extension is Other" );
	Check( FromName( L"links.txt" ) == Other, "a text file has no format of its own" );
	Check( FromName( L".co" ) == Other, "the extension alone is no name" );
	Check( FromName( L".xml.bz2" ) == Other, "the DC list extension alone is no name" );
	Check( FromName( L"album.co.txt" ) == Other, "only the last extension counts" );
	Check( FromName( L"album.colection" ) == Other, "a misspelt extension" );
	Check( FromName( L"" ) == Other, "an empty name" );
	// The DC hub list name, as CShareazaApp::Open tells it from a file list
	Check( FromName( L"public_hublist.xml.bz2" ) == DCHubList, "a name ending in hublist.xml.bz2 is a DC hub list" );
	Check( FromName( L"hublist.xml.bz2" ) == DCList, "the hub list ending alone is no hub list name" );
	Check( FromName( L"PublicHubList.XML.BZ2" ) == DCHubList, "a name ending in hublist.xml.bz2, any case" );
	Check( FromName( L"files.xml.bz2" ) == DCList, "another .xml.bz2 stays a file list" );
}

static void TestReadAsText()
{
	Check( ReadAsText( Other, 0 ), "an empty file is read as text" );
	Check( ReadAsText( Other, 4194304 ), "4 MiB is read as text" );
	Check( ! ReadAsText( Other, 4194305 ), "more than 4 MiB is not read as text" );
	Check( ReadAsText( Shareaza, 1000 ), "a Shareaza collection that did not load is read as text" );
	Check( ReadAsText( EMule, 1000 ), "an eMule collection that did not load is read as text" );
	Check( ! ReadAsText( Shareaza, 4194305 ), "the limit holds for every format" );
	Check( ! ReadAsText( DCList, 1000 ), "the DC list format is not read as text" );
	Check( ! ReadAsText( DCList, 0 ), "the DC list format is not read as text, even empty" );
	Check( ! ReadAsText( DCHubList, 1000 ), "a DC hub list is not read as text" );
}

typedef std::vector< wchar_t > Text;

struct Lines
{
	std::vector< Text >* p;
	void operator()(const wchar_t* pLine, size_t nLine) const { p->push_back( Text( pLine, pLine + nLine ) ); }
};

static Text T(const wchar_t* psz)
{
	return Text( psz, psz + std::wcslen( psz ) );
}

static Text operator+(Text a, const Text& b)
{
	a.insert( a.end(), b.begin(), b.end() );
	return a;
}

static std::vector< Text > Split(const std::vector< Text >& oPieces)
{
	std::vector< Text > oOut;
	LineSplitter oSplitter;
	Lines oLines = { &oOut };
	for ( size_t i = 0 ; i < oPieces.size() ; ++i )
		oSplitter.Add( oPieces[ i ].data(), oPieces[ i ].size(), oLines );
	oSplitter.End( oLines );
	return oOut;
}

static void TestLineSplitter()
{
	// As CStdioFile::ReadString gives lines: without their '\n', the last one without a '\n' too
	std::vector< Text > o = Split( { T( L"magnet:?a\nmagnet:?b\n" ) } );
	Check( o.size() == 2 && o[ 0 ] == T( L"magnet:?a" ) && o[ 1 ] == T( L"magnet:?b" ), "two lines, each without its line feed" );
	o = Split( { T( L"magnet:?a\nmagnet:?b" ) } );
	Check( o.size() == 2 && o[ 1 ] == T( L"magnet:?b" ), "a last line without a line feed is a line" );
	o = Split( { T( L"mag" ), T( L"net:?a\nmagnet" ), T( L":?b\n" ) } );
	Check( o.size() == 2 && o[ 0 ] == T( L"magnet:?a" ) && o[ 1 ] == T( L"magnet:?b" ), "lines that cross pieces" );
	o = Split( { T( L"a\n\nb\n" ) } );
	Check( o.size() == 3 && o[ 1 ].empty(), "an empty line is a line" );
	o = Split( { T( L"" ) } );
	Check( o.empty(), "no text, no line" );

	const Text sMax( kLineMax, L'x' );
	o = Split( { sMax + T( L"\nnext\n" ) } );
	Check( o.size() == 2 && o[ 0 ].size() == kLineMax && o[ 1 ] == T( L"next" ), "a line of kLineMax characters is kept" );
	o = Split( { sMax + T( L"x\nnext\n" ) } );
	Check( o.size() == 1 && o[ 0 ] == T( L"next" ), "a longer line is left out whole, the next is kept" );
	o = Split( { sMax, T( L"x" ), T( L"yz\nnext" ) } );
	Check( o.size() == 1 && o[ 0 ] == T( L"next" ), "a longer line across pieces is left out whole" );
	o = Split( { sMax + T( L"x" ) } );
	Check( o.empty(), "a longer last line without a line feed is left out" );
	Check( kLineMax == 65536, "a line holds 64 Ki characters" );
}

int main()
{
	TestFromName();
	TestReadAsText();
	TestLineSplitter();
	if ( g_nFailed )
	{
		std::printf( "collection kind: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "collection kind: all %d checks passed\n", g_nChecks );
	return 0;
}
