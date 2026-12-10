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

#include <stdio.h>
#include <string>
#include <vector>

namespace
{

std::vector<std::string> SplitTabs(const std::string& line)
{
	std::vector<std::string> cells( 1 );
	for ( char c : line )
	{
		if ( c == '\t' )
			cells.emplace_back();
		else
			cells.back() += c;
	}
	return cells;
}

int HexValue(char c)
{
	if ( c >= '0' && c <= '9' ) return c - '0';
	if ( c >= 'a' && c <= 'f' ) return c - 'a' + 10;
	if ( c >= 'A' && c <= 'F' ) return c - 'A' + 10;
	return -1;
}

// %09, %0A and %25 are the only escapes; false on any other.
bool Unescape(const std::string& cell, std::string& out)
{
	out.clear();
	for ( size_t i = 0; i < cell.size(); ++i )
	{
		if ( cell[i] != '%' )
		{
			out += cell[i];
			continue;
		}
		if ( i + 2 >= cell.size() )
			return false;
		const int hi = HexValue( cell[i + 1] ), lo = HexValue( cell[i + 2] );
		const int v = ( hi < 0 || lo < 0 ) ? -1 : hi * 16 + lo;
		if ( v != 0x09 && v != 0x0A && v != 0x25 )
			return false;
		out += (char)v;
		i += 2;
	}
	return true;
}

bool ToWide(const std::string& utf8, std::wstring& out)
{
	out.clear();
	if ( utf8.empty() )
		return true;
	const int n = MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), (int)utf8.size(), NULL, 0 );
	if ( n <= 0 )
		return false;
	out.resize( (size_t)n );
	return MultiByteToWideChar( CP_UTF8, MB_ERR_INVALID_CHARS, utf8.data(), (int)utf8.size(), &out[0], n ) == n;
}

std::string DefaultPath()
{
	std::string path = __FILE__;
	const size_t slash = path.find_last_of( "/\\" );
	return ( slash == std::string::npos ? std::string() : path.substr( 0, slash + 1 ) ) + "cases.tsv";
}

bool ReadFile(const std::string& path, std::string& text)
{
	FILE* f = NULL;
	if ( fopen_s( &f, path.c_str(), "rb" ) != 0 || ! f )
		return false;
	char buf[4096];
	size_t n;
	while ( ( n = fread( buf, 1, sizeof buf, f ) ) > 0 )
		text.append( buf, n );
	fclose( f );
	return true;
}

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
	const std::string path = argc > 1 ? argv[1] : DefaultPath();
	std::string text;
	if ( ! ReadFile( path, text ) )
	{
		fprintf( stderr, "cannot read %s\n", path.c_str() );
		return 2;
	}

	int run = 0, failed = 0;
	size_t lineNo = 0, pos = 0;
	while ( pos < text.size() )
	{
		size_t end = text.find( '\n', pos );
		if ( end == std::string::npos )
			end = text.size();
		std::string line = text.substr( pos, end - pos );
		pos = end + 1;
		++lineNo;
		if ( ! line.empty() && line.back() == '\r' )
			line.pop_back();
		if ( line.empty() || line[0] == '#' )
			continue;

		const std::vector<std::string> cells = SplitTabs( line );
		const bool isMatch = cells.size() >= 5 && cells[0] == "match";
		const bool isSplit = cells.size() >= 5 && cells[0] == "split";
		std::string raw;
		std::wstring pattern, subject;
		std::vector<std::wstring> groups;
		bool ok = ( isMatch || isSplit ) && ( cells[1] == "ecma" || cells[1] == "pinned" ) && Unescape( cells[2], raw ) && ToWide( raw, pattern ) &&
			Unescape( cells[3], raw ) && ToWide( raw, subject );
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
				ok = Unescape( cells[5 + i], raw ) && ToWide( raw, group );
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
