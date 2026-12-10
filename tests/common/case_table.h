//
// case_table.h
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

// Reader for the cases.tsv tables of the Windows console tests: UTF-8,
// tab-separated, one case per line, blank lines and lines starting with #
// ignored. A cell that holds a tab, a newline or a percent sign writes %09,
// %0A or %25; no other escape exists. Include <windows.h> first.

#pragma once

#include <stdio.h>
#include <string>
#include <vector>

namespace casetable
{

struct Row
{
	size_t line;	// 1-based line number in the file
	std::vector<std::string> cells;
};

inline std::vector<std::string> SplitTabs(const std::string& line)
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

inline int HexValue(char c)
{
	if ( c >= '0' && c <= '9' ) return c - '0';
	if ( c >= 'a' && c <= 'f' ) return c - 'a' + 10;
	if ( c >= 'A' && c <= 'F' ) return c - 'A' + 10;
	return -1;
}

// %09, %0A and %25 are the only escapes; false on any other.
inline bool Unescape(const std::string& cell, std::string& out)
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

inline bool ToWide(const std::string& utf8, std::wstring& out)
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

// A cell as a wide string: unescaped, then decoded from UTF-8.
inline bool Wide(const std::string& cell, std::wstring& out)
{
	std::string raw;
	return Unescape( cell, raw ) && ToWide( raw, out );
}

// The path of a file next to a source file, from __FILE__.
inline std::string SiblingPath(const char* source, const char* name)
{
	const std::string path = source;
	const size_t slash = path.find_last_of( "/\\" );
	return ( slash == std::string::npos ? std::string() : path.substr( 0, slash + 1 ) ) + name;
}

inline bool ReadFile(const std::string& path, std::string& text)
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

// The rows of a table: no blank or comment lines, CRLF line ends accepted.
inline std::vector<Row> ParseRows(const std::string& text)
{
	std::vector<Row> rows;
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
		rows.push_back( Row{ lineNo, SplitTabs( line ) } );
	}
	return rows;
}

}
