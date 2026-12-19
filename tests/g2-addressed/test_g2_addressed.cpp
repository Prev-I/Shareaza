//
// test_g2_addressed.cpp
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

// Tests shareaza/G2Addressed.h. Expected values are literals: the bytes of a /TO first child
// (control byte 0x48, length 0x10, name "TO", 16 address bytes) and the verdict for each case.

#include "G2Addressed.h"

#include <cstdio>

using G2Addressed::Classify;
using G2Addressed::To;
using G2Addressed::Verdict;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat, const char* pszDetail)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s (%s)\n", pszWhat, pszDetail );
}

// A frame whose address To finds at pExpected: as a push it is forwarded when the address names
// another node, and as any other type it is dropped whoever it names.
static void CheckAddressed(const uint8_t* pFrame, size_t nRemaining, bool bCompound, const uint8_t* pExpected,
	const char* pszDetail)
{
	const uint8_t* pTo = To( pFrame, nRemaining, bCompound );
	Check( pTo == pExpected && Classify( pTo != nullptr, true, true ) == Verdict::Forward,
		"an addressed push", pszDetail );
	Check( pTo == pExpected && Classify( pTo != nullptr, false, true ) == Verdict::Drop,
		"an addressed packet of any other type", pszDetail );
}

// A frame in which To finds no address: it is handled here whatever its type.
static void CheckNoAddress(const uint8_t* pFrame, size_t nRemaining, bool bCompound, const char* pszDetail)
{
	const uint8_t* pTo = To( pFrame, nRemaining, bCompound );
	Check( pTo == nullptr && Classify( pTo != nullptr, true, true ) == Verdict::Local,
		"a packet with no address", pszDetail );
	Check( pTo == nullptr && Classify( pTo != nullptr, false, false ) == Verdict::Local,
		"a packet with no address", pszDetail );
}

static void TestTo()
{
	static const uint8_t oFrame[] = {
		0x48, 0x10, 0x54, 0x4F,
		0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10 };
	CheckAddressed( oFrame, 20, true, oFrame + 4, "20 bytes, compound" );
	CheckNoAddress( oFrame, 19, true, "19 bytes" );

	// Frames with more bytes after the address, as a push carries them: 27 and 45 bytes remain.
	static const uint8_t oLonger[] = {
		0x48, 0x10, 0x54, 0x4F,
		0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
		0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F,
		0x30, 0x31, 0x32, 0x33, 0x34, 0x35, 0x36, 0x37, 0x38, 0x39, 0x3A, 0x3B, 0x3C, 0x3D, 0x3E, 0x3F };
	CheckAddressed( oLonger, 27, true, oLonger + 4, "27 bytes, compound" );
	CheckAddressed( oLonger, 45, true, oLonger + 4, "45 bytes, compound" );
	CheckNoAddress( oFrame, 20, false, "not compound" );

	static const uint8_t oControl4C[] = {
		0x4C, 0x10, 0x54, 0x4F,
		0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10 };
	CheckNoAddress( oControl4C, 20, true, "control byte 4C" );

	static const uint8_t oControl4A[] = {
		0x4A, 0x10, 0x54, 0x4F,
		0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10 };
	CheckNoAddress( oControl4A, 20, true, "control byte 4A" );

	static const uint8_t oLength11[] = {
		0x48, 0x11, 0x54, 0x4F,
		0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10, 0x11 };
	CheckNoAddress( oLength11, 21, true, "length byte 11" );

	static const uint8_t oName546F[] = {
		0x48, 0x10, 0x54, 0x6F,
		0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10 };
	CheckNoAddress( oName546F, 20, true, "name 54 6F" );

	static const uint8_t oOtherFirst[] = {
		0x48, 0x10, 0x58, 0x59,
		0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10,
		0x48, 0x10, 0x54, 0x4F,
		0x01, 0x02, 0x03, 0x04, 0x05, 0x06, 0x07, 0x08, 0x09, 0x0A, 0x0B, 0x0C, 0x0D, 0x0E, 0x0F, 0x10 };
	CheckNoAddress( oOtherFirst, 40, true, "another child first" );

	static const uint8_t oZero[] = {
		0x48, 0x10, 0x54, 0x4F,
		0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 };
	// A zero address names no node: an addressed push is handled here, any other type is dropped.
	const uint8_t* pTo = To( oZero, 20, true );
	Check( pTo == oZero + 4 && Classify( true, true, false ) == Verdict::Local,
		"an addressed push", "zero address" );
	Check( pTo == oZero + 4 && Classify( true, false, false ) == Verdict::Drop,
		"an addressed packet of any other type", "zero address" );
}

static void TestClassify()
{
	// bHasTo, bPush, bForOther
	Check( Classify( false, true, false ) == Verdict::Local, "a push with no address", "handled here" );
	Check( Classify( false, false, false ) == Verdict::Local, "a packet with no address", "handled here" );
	Check( Classify( false, true, true ) == Verdict::Local, "a packet with no address", "handled here" );
	Check( Classify( true, false, false ) == Verdict::Drop, "an addressed packet of any other type", "naming this node" );
	Check( Classify( true, false, true ) == Verdict::Drop, "an addressed packet of any other type", "naming another node" );
	Check( Classify( true, true, false ) == Verdict::Local, "an addressed push", "naming this node" );
	Check( Classify( true, true, true ) == Verdict::Forward, "an addressed push", "naming another node" );
}

int main()
{
	TestTo();
	TestClassify();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
