//
// RegExpTest.cpp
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
//

// Console test for RegExp.dll: RegExp::Match and RegExp::Split on the patterns
// the client uses (album series detection, search filters). The cases are the
// rows of cases.tsv, whose header describes the format; check_cases.mjs checks
// the source=ecma rows against Node.
//
//   RegExpTest [cases.tsv]	default: cases.tsv in the directory of this source file
//
// Prints every mismatch and exits 1 if there is one, 2 if the file cannot be
// read, a row is malformed or there is no row, 0 otherwise.

#include <windows.h>

#include "../../RegExp/RegExp.h"
#include "../common/case_table.h"

using namespace casetable;

namespace
{

// Returns an empty string on success, otherwise what differs.
std::string RunMatch(const std::wstring& pattern, const std::wstring& subject, bool expected)
{
	const bool actual = RegExp::Match( pattern.c_str(), subject.c_str() ) != FALSE;
	if ( actual == expected )
		return std::string();
	return std::string( "expected " ) + ( expected ? "match" : "no match" ) + ", got " + ( actual ? "match" : "no match" );
}

std::string RunSplit(const std::wstring& pattern, const std::wstring& subject, const std::vector<std::wstring>& expected)
{
	LPTSTR buffer = reinterpret_cast<LPTSTR>( 1 );
	const size_t count = RegExp::Split( pattern.c_str(), subject.c_str(), &buffer );
	std::string error;
	if ( count != expected.size() )
		error = "expected " + std::to_string( expected.size() ) + " groups, got " + std::to_string( count );
	else if ( count == 0 )
	{
		if ( buffer != NULL )
			error = "count 0 but the result pointer is not NULL";
	}
	else if ( buffer == NULL )
		error = "count " + std::to_string( count ) + " but the result pointer is NULL";
	else
	{
		LPCTSTR p = buffer;
		for ( size_t i = 0; i < count && error.empty(); ++i )
		{
			const std::wstring group( p );
			p += group.size() + 1;
			if ( group != expected[i] )
				error = "group " + std::to_string( i ) + " differs, got length " + std::to_string( group.size() );
		}
	}
	if ( count != 0 && buffer != NULL )
		GlobalFree( buffer );
	return error;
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
		const size_t lineNo = row.line;
		const std::vector<std::string>& cells = row.cells;
		const bool isMatch = cells.size() >= 5 && cells[0] == "match";
		const bool isSplit = cells.size() >= 5 && cells[0] == "split";
		std::wstring pattern, subject;
		std::vector<std::wstring> groups;
		bool ok = ( isMatch || isSplit ) && ( cells[1] == "ecma" || cells[1] == "pinned" ) && Wide( cells[2], pattern ) &&
			Wide( cells[3], subject );
		size_t count = 0;
		if ( ok && isMatch )
			ok = cells.size() == 5 && ( cells[4] == "0" || cells[4] == "1" );
		if ( ok && isSplit )
		{
			ok = ! cells[4].empty() && cells[4].size() <= 3 &&
				cells[4].find_first_not_of( "0123456789" ) == std::string::npos;
			count = ok ? (size_t)strtoul( cells[4].c_str(), NULL, 10 ) : 0;
			ok = ok && cells.size() == 5 + count;
			for ( size_t i = 0; ok && i < count; ++i )
			{
				std::wstring group;
				ok = Wide( cells[5 + i], group );
				groups.push_back( group );
			}
		}
		if ( ! ok )
		{
			fprintf( stderr, "%s:%zu: malformed row\n", path.c_str(), lineNo );
			return 2;
		}

		++run;
		const std::string error = isMatch ? RunMatch( pattern, subject, cells[4] == "1" ) : RunSplit( pattern, subject, groups );
		if ( ! error.empty() )
		{
			++failed;
			printf( "FAIL line %zu (%s, %s) /%s/ on \"%s\": %s\n", lineNo, cells[0].c_str(), cells[1].c_str(),
				cells[2].c_str(), cells[3].c_str(), error.c_str() );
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
