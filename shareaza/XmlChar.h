//
// XmlChar.h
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

// Which characters an XML 1.0 document may hold, as its Char production lists them, for
// Escape() in Strings.cpp. Header-only and free of MFC, so tests/xml-char/ can build it with
// any compiler.

#pragma once

namespace XmlChar
{

const unsigned long kReplacement = 0xFFFD;	// U+FFFD REPLACEMENT CHARACTER

// The code point to write for nCode: nCode itself when XML 1.0 allows it, else kReplacement.
inline unsigned long Allowed(unsigned long nCode)
{
	const bool bAllowed =
		nCode == 0x9 || nCode == 0xA || nCode == 0xD ||
		( nCode >= 0x20 && nCode <= 0xD7FF ) ||
		( nCode >= 0xE000 && nCode <= 0xFFFD ) ||
		( nCode >= 0x10000 && nCode <= 0x10FFFF );
	return bAllowed ? nCode : kReplacement;
}

} // namespace XmlChar
