//
// test_g2_hit_name.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// Interface under test: G2HitName::CNameAndSize, which gets the DN and SZ children of one file of a
// Gnutella2 query hit in the order they come. Rules, from the protocol documents unless noted:
//  1. DN is a 32-bit size and then the name.
//  2. If the file has an SZ child, DN is the name alone and the size is that of SZ, 32 or 64 bits.
//     The documents give no order for the children, so the result is the same in both orders.
//  3. GnucDNA writes four zero octets in front of the name and sends SZ too. They are not a part of
//     the name.
//  4. An SZ child of any other length is not a size: the file is read as if it had none.
//  5. Without SZ, DN holds both a size and a name.
// Integers are little-endian, unless the packet says otherwise.

#include "G2HitName.h"

#include <cstdio>
#include <vector>

using namespace G2HitName;

static int g_nChecks = 0;
static int g_nFailed = 0;
static int g_nCases = 0;
static const char* g_pszCase = "";

static void Case(const char* pszName)
{
	g_pszCase = pszName;
	++g_nCases;
}

static void Check(bool bCondition, const char* pszName)
{
	++g_nChecks;
	if ( ! bCondition )
	{
		++g_nFailed;
		std::printf( "FAIL [%s] %s\n", g_pszCase, pszName );
	}
}

typedef std::vector< uint8_t > Octets;

// The octets of a literal, which may hold zeros, without its terminator
template< size_t N >
static Octets Raw(const char (&sz)[ N ])
{
	return Octets( sz, sz + N - 1 );
}

static Octets operator+(Octets oFirst, const Octets& oSecond)
{
	oFirst.insert( oFirst.end(), oSecond.begin(), oSecond.end() );
	return oFirst;
}

// One file: its children in order, each in a buffer of its exact length
class CFile
{
public:
	explicit CFile(bool bBigEndian = false) : m_oFile( bBigEndian ) {}

	CFile& DN(const Octets& oData)
	{
		m_oName = Octets( oData.begin(), oData.end() );
		m_oFile.OnName( m_oName.data(), m_oName.size() );
		return *this;
	}

	CFile& Again(const Octets& oData)
	{
		m_oOther = Octets( oData.begin(), oData.end() );
		m_oFile.OnName( m_oOther.data(), m_oOther.size() );
		return *this;
	}

	CFile& SZ(const Octets& oData, bool bExpected = true)
	{
		const Octets oSize( oData.begin(), oData.end() );
		Check( m_oFile.OnSize( oSize.data(), oSize.size() ) == bExpected, "SZ taken or refused" );
		return *this;
	}

	void Is(const Octets& oName, uint64_t nSize)
	{
		Check( m_oFile.Finish(), "Finish" );
		Check( m_oFile.HasSize(), "it has a size" );
		Check( m_oFile.Size() == nSize, "size" );
		Check( m_oFile.HasName(), "it has a name" );
		const Octets oGot( m_oFile.Name(), m_oFile.Name() + m_oFile.NameLength() );
		Check( oGot == oName, "name" );
		if ( oGot != oName )
			std::printf( "     name is \"%.*s\", not \"%.*s\"\n", (int)oGot.size(), (const char*)oGot.data(),
				(int)oName.size(), (const char*)oName.data() );
	}

	CNameAndSize m_oFile;

private:
	Octets m_oName;
	Octets m_oOther;
};

static const uint64_t k5GiB = 5368709120u;
static const Octets o5GiB = Raw( "\x00\x00\x00\x40\x01\x00\x00\x00" );

int main()
{
	Case( "size in front of the name" );
	CFile().DN( Raw( "\x00\x00\x30\x00" ) + Raw( "Small file.iso" ) ).Is( Raw( "Small file.iso" ), 3145728 );
	CFile().DN( Raw( "\xFF\xFF\xFF\xFF" ) + Raw( "Limit.iso" ) ).Is( Raw( "Limit.iso" ), 4294967295u );
	CFile().DN( Raw( "\x00\x00\x00\x00" ) + Raw( "Empty.txt" ) ).Is( Raw( "Empty.txt" ), 0 );
	CFile().DN( Raw( "\x01\x00\x00\x00" ) + Raw( "a" ) ).Is( Raw( "a" ), 1 );

	Case( "SZ first, then the name alone" );
	CFile().SZ( o5GiB ).DN( Raw( "Large file.iso" ) ).Is( Raw( "Large file.iso" ), k5GiB );
	CFile().SZ( Raw( "\x00\x00\x30\x00" ) ).DN( Raw( "Small file.iso" ) ).Is( Raw( "Small file.iso" ), 3145728 );
	CFile().SZ( o5GiB ).DN( Raw( "a.7z" ) ).Is( Raw( "a.7z" ), k5GiB );

	Case( "the name alone, then SZ" );
	CFile().DN( Raw( "Large file.iso" ) ).SZ( o5GiB ).Is( Raw( "Large file.iso" ), k5GiB );
	CFile().DN( Raw( "Large file.iso" ) ).SZ( Raw( "\x00\x00\x00\x00\x01\x00\x00\x00" ) ).Is( Raw( "Large file.iso" ), 4294967296u );
	CFile().DN( Raw( "Small file.iso" ) ).SZ( Raw( "\x00\x00\x30\x00" ) ).Is( Raw( "Small file.iso" ), 3145728 );
	CFile().DN( Raw( "\xE9\x9F\xB3\xE6\xA5\xBD.iso" ) ).SZ( o5GiB ).Is( Raw( "\xE9\x9F\xB3\xE6\xA5\xBD.iso" ), k5GiB );
	CFile().DN( Raw( "a.7z" ) ).SZ( o5GiB ).Is( Raw( "a.7z" ), k5GiB );
	CFile().DN( Raw( "a" ) ).SZ( o5GiB ).Is( Raw( "a" ), k5GiB );

	Case( "GnucDNA: four zero octets and the name, with SZ" );
	CFile().DN( Raw( "\x00\x00\x00\x00" ) + Raw( "Large file.iso" ) ).SZ( o5GiB ).Is( Raw( "Large file.iso" ), k5GiB );
	CFile().SZ( o5GiB ).DN( Raw( "\x00\x00\x00\x00" ) + Raw( "Large file.iso" ) ).Is( Raw( "Large file.iso" ), k5GiB );

	Case( "an SZ of another length is not a size" );
	CFile().SZ( Raw( "\x00\x00\x00\x40\x01" ), false ).DN( Raw( "\x00\x00\x30\x00" ) + Raw( "Small file.iso" ) ).Is( Raw( "Small file.iso" ), 3145728 );
	CFile().DN( Raw( "\x00\x00\x30\x00" ) + Raw( "Small file.iso" ) ).SZ( Raw( "" ), false ).Is( Raw( "Small file.iso" ), 3145728 );
	CFile().SZ( o5GiB ).SZ( Raw( "\x01" ), false ).DN( Raw( "Large file.iso" ) ).Is( Raw( "Large file.iso" ), k5GiB );

	Case( "a second DN is ignored" );
	CFile().DN( Raw( "\x00\x00\x30\x00" ) + Raw( "Small file.iso" ) ).Again( Raw( "Other.iso" ) ).Is( Raw( "Small file.iso" ), 3145728 );
	CFile().SZ( o5GiB ).DN( Raw( "Large file.iso" ) ).Again( Raw( "Other.iso" ) ).Is( Raw( "Large file.iso" ), k5GiB );

	Case( "big-endian packets" );
	CFile( true ).DN( Raw( "\x00\x30\x00\x00" ) + Raw( "Small file.iso" ) ).Is( Raw( "Small file.iso" ), 3145728 );
	CFile( true ).DN( Raw( "Large file.iso" ) ).SZ( Raw( "\x00\x00\x00\x01\x40\x00\x00\x00" ) ).Is( Raw( "Large file.iso" ), k5GiB );

	Case( "a DN without a name" );
	Check( ! CFile().DN( Raw( "\x00\x00\x30\x00" ) ).m_oFile.Finish(), "a size only" );
	Check( ! CFile().DN( Raw( "" ) ).m_oFile.Finish(), "empty" );

	Case( "a file without a name" );
	{
		CFile oFile;
		oFile.SZ( o5GiB );
		Check( oFile.m_oFile.Finish(), "accepted" );
		Check( ! oFile.m_oFile.HasName(), "no name" );
		Check( oFile.m_oFile.HasSize() && oFile.m_oFile.Size() == k5GiB, "size" );
		CFile oNone;
		Check( oNone.m_oFile.Finish(), "neither child: accepted" );
		Check( ! oNone.m_oFile.HasSize() && ! oNone.m_oFile.HasName(), "neither child: no name, no size" );
	}

	std::printf( "%d cases, %d checks, %d failed\n", g_nCases, g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
