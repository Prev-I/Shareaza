//
// test_xml_char.cpp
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

// Tests shareaza/XmlChar.h. Expected values come from the Char production of XML 1.0 (Fifth
// Edition), section 2.2: #x9 | #xA | #xD | [#x20-#xD7FF] | [#xE000-#xFFFD] | [#x10000-#x10FFFF].

#include "XmlChar.h"

#include <cstdio>

using XmlChar::Allowed;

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

int main()
{
	Check( Allowed( 0x9 ) == 0x9, "tab is allowed" );
	Check( Allowed( 0xA ) == 0xA, "line feed is allowed" );
	Check( Allowed( 0xD ) == 0xD, "carriage return is allowed" );
	Check( Allowed( 0x0 ) == 0xFFFD, "NUL is replaced" );
	Check( Allowed( 0x1 ) == 0xFFFD, "U+0001 is replaced" );
	Check( Allowed( 0x8 ) == 0xFFFD, "backspace is replaced" );
	Check( Allowed( 0xB ) == 0xFFFD, "vertical tab is replaced" );
	Check( Allowed( 0xC ) == 0xFFFD, "form feed is replaced" );
	Check( Allowed( 0xE ) == 0xFFFD, "U+000E is replaced" );
	Check( Allowed( 0x1F ) == 0xFFFD, "U+001F is replaced" );
	Check( Allowed( 0x20 ) == 0x20, "space is allowed" );
	Check( Allowed( 0x7F ) == 0x7F, "DEL is allowed" );
	Check( Allowed( 0xE9 ) == 0xE9, "e with acute is allowed" );
	Check( Allowed( 0xD7FF ) == 0xD7FF, "U+D7FF is allowed" );
	Check( Allowed( 0xD800 ) == 0xFFFD, "a surrogate is replaced" );
	Check( Allowed( 0xDFFF ) == 0xFFFD, "the last surrogate is replaced" );
	Check( Allowed( 0xE000 ) == 0xE000, "U+E000 is allowed" );
	Check( Allowed( 0xFFFD ) == 0xFFFD, "U+FFFD is allowed" );
	Check( Allowed( 0xFFFE ) == 0xFFFD, "U+FFFE is replaced" );
	Check( Allowed( 0xFFFF ) == 0xFFFD, "U+FFFF is replaced" );
	Check( Allowed( 0x10000 ) == 0x10000, "U+10000 is allowed" );
	Check( Allowed( 0x1F600 ) == 0x1F600, "an emoji is allowed" );
	Check( Allowed( 0x10FFFF ) == 0x10FFFF, "U+10FFFF is allowed" );
	Check( Allowed( 0x110000 ) == 0xFFFD, "beyond U+10FFFF is replaced" );
	if ( g_nFailed )
	{
		std::printf( "xml char: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "xml char: all %d checks passed\n", g_nChecks );
	return 0;
}
