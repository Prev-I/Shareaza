//
// KeywordTest.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2 of
// the License, or (at your option) any later version.
//
// Shareaza is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with Shareaza; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA

// Console test for the keyword helpers of shareaza/Keywords.h: MakeKeywords,
// which turns a search phrase into the keyword string, and BuildWordTable,
// which picks the words and the negative words of a phrase. The cases are the
// rows of cases.tsv, whose header describes the format.
//
//   KeywordTest [cases.tsv]	default: cases.tsv in the directory of this source file
//
// Prints every mismatch and exits 1 if there is one, 2 if the file cannot be
// read, a row is malformed or there is no row, 0 otherwise.

#include "../../shareaza/Keywords.h"
#include "../common/case_table.h"

using namespace casetable;

namespace
{

std::string ToUtf8(const std::wstring& wide)
{
	if ( wide.empty() )
		return std::string();
	const int n = WideCharToMultiByte( CP_UTF8, 0, wide.data(), (int)wide.size(), NULL, 0, NULL, NULL );
	std::string out( (size_t)( n > 0 ? n : 0 ), '\0' );
	if ( n > 0 )
		WideCharToMultiByte( CP_UTF8, 0, wide.data(), (int)wide.size(), &out[0], n, NULL, NULL );
	return out;
}

// The words of a table in set order, joined by '|'.
std::wstring Join(const WordTable& table)
{
	std::wstring out;
	for ( const WordEntry& word : table )
	{
		if ( ! out.empty() )
			out += L'|';
		out.append( word.first, word.second );
	}
	return out;
}

}

int main(int argc, char** argv)
{
	const std::string path = argc > 1 ? argv[1] : SiblingPath( __FILE__, "cases.tsv" );
	std::string text;
	if ( ! ReadFile( path, text ) )
	{
		fprintf( stderr, "cannot read %s\n", path.c_str() );
		return 2;
	}

	int run = 0, failed = 0;
	for ( const Row& row : ParseRows( text ) )
	{
		const std::vector<std::string>& cells = row.cells;
		const bool isMake = cells.size() == 5 && cells[0] == "make";
		const bool isWords = cells.size() == 5 && cells[0] == "words";
		std::wstring phrase, expected, expectedNeg;
		bool ok = ( isMake || isWords ) && ( cells[1] == "intent" || cells[1] == "pinned" ) &&
			Wide( cells[2], phrase ) && Wide( isMake ? cells[4] : cells[3], expected );
		if ( ok && isMake )
			ok = cells[3] == "0" || cells[3] == "1";
		if ( ok && isWords )
			ok = Wide( cells[4], expectedNeg );
		if ( ! ok )
		{
			fprintf( stderr, "%s:%zu: malformed row\n", path.c_str(), row.line );
			return 2;
		}

		++run;
		std::wstring got, gotNeg;
		if ( isMake )
		{
			const CString keywords = MakeKeywords( CString( phrase.c_str() ), cells[3] == "1" );
			got = (LPCTSTR)keywords;
		}
		else
		{
			WordTable words, negWords;
			BuildWordTable( phrase.c_str(), words, negWords );
			got = Join( words );
			gotNeg = Join( negWords );
		}
		if ( got != expected || gotNeg != expectedNeg )
		{
			++failed;
			printf( "FAIL line %zu (%s, %s) \"%s\"%s: expected \"%s\"", row.line, cells[0].c_str(), cells[1].c_str(),
				cells[2].c_str(), isMake ? ( cells[3] == "1" ? " expression" : " plain" ) : "", ToUtf8( expected ).c_str() );
			if ( isWords )
				printf( " / \"%s\"", ToUtf8( expectedNeg ).c_str() );
			printf( ", got \"%s\"", ToUtf8( got ).c_str() );
			if ( isWords )
				printf( " / \"%s\"", ToUtf8( gotNeg ).c_str() );
			printf( "\n" );
		}
	}

	printf( "%d cases, %d failed\n", run, failed );
	if ( run == 0 )
	{
		fprintf( stderr, "%s: no cases\n", path.c_str() );
		return 2;
	}
	return failed ? 1 : 0;
}
