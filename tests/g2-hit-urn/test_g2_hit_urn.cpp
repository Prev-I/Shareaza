//
// test_g2_hit_urn.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// Interface under test: G2HitUrn::Read, which tells what a /QH2/H/URN child of a Gnutella2 query hit
// carries. Rules:
//  1. The payload is a label, a zero octet and the hash or hashes that the label stands for.
//  2. A label that is not on the list is Unknown. It is not an error: the reader goes on with the next
//     child.
//  3. A payload that is not a label and its hash is Invalid.

#include "G2HitUrn.h"

#include <cstdio>
#include <cstring>
#include <vector>

using G2HitUrn::Kind;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bCondition, const char* pszName)
{
	++g_nChecks;
	if ( ! bCondition )
	{
		++g_nFailed;
		std::printf( "FAIL %s\n", pszName );
	}
}

// One child: the label, its zero octet and a hash of nHash octets, in a buffer of the exact length
static std::vector< uint8_t > Urn(const char* pszLabel, size_t nHash)
{
	std::vector< uint8_t > oData( pszLabel, pszLabel + std::strlen( pszLabel ) + 1 );
	oData.insert( oData.end(), nHash, 0xA5 );
	return std::vector< uint8_t >( oData.begin(), oData.end() );
}

static Kind Read(const std::vector< uint8_t >& oData)
{
	return G2HitUrn::Read( oData.data(), oData.size() );
}

typedef std::vector< std::vector< uint8_t > > Result;	// The URN children of one result

// Reads the children of all the results in order. False when one is Invalid, else oKinds holds the
// known kinds of each result.
static bool ReadAll(const std::vector< Result >& oResults, std::vector< std::vector< Kind > >& oKinds)
{
	oKinds.clear();
	for ( const Result& oResult : oResults )
	{
		oKinds.emplace_back();
		for ( const auto& oChild : oResult )
		{
			const Kind nKind = Read( oChild );
			if ( nKind == Kind::Invalid )
				return false;
			if ( nKind != Kind::Unknown )
				oKinds.back().push_back( nKind );
		}
	}
	return true;
}

static void TestKnownLabels()
{
	Check( Read( Urn( "sha1", 20 ) ) == Kind::SHA1, "sha1" );
	Check( Read( Urn( "bp", 44 ) ) == Kind::Bitprint, "bp" );
	Check( Read( Urn( "bitprint", 44 ) ) == Kind::Bitprint, "bitprint" );
	Check( Read( Urn( "ttr", 24 ) ) == Kind::Tiger, "ttr" );
	Check( Read( Urn( "tree:tiger/", 24 ) ) == Kind::Tiger, "tree:tiger/" );
	Check( Read( Urn( "ed2k", 16 ) ) == Kind::ED2K, "ed2k" );
	Check( Read( Urn( "btih", 20 ) ) == Kind::BTH, "btih" );
	Check( Read( Urn( "md5", 16 ) ) == Kind::MD5, "md5" );
}

static void TestUnknownLabels()
{
	Check( Read( Urn( "example", 10 ) ) == Kind::Unknown, "a label that is not on the list" );
	Check( Read( Urn( "example", 0 ) ) == Kind::Unknown, "a label that is not on the list, alone" );
	Check( Read( Urn( "sha1x", 20 ) ) == Kind::Unknown, "a longer label that starts as a known one" );
	Check( Read( Urn( "sha", 20 ) ) == Kind::Unknown, "a shorter label that starts as a known one" );
	Check( Read( Urn( "SHA1", 20 ) ) == Kind::Unknown, "labels are case-sensitive" );
}

static void TestUnknownBesideKnown()
{
	const auto oKnown = Urn( "sha1", 20 );
	const auto oOther = Urn( "example", 10 );
	const std::vector< Kind > oSHA1( 1, Kind::SHA1 );
	std::vector< std::vector< Kind > > oKinds;

	Check( ReadAll( { { oOther, oKnown } }, oKinds ) && oKinds[ 0 ] == oSHA1, "one result, the unknown label first" );
	Check( ReadAll( { { oKnown, oOther } }, oKinds ) && oKinds[ 0 ] == oSHA1, "one result, the unknown label last" );

	Check( ReadAll( { { oKnown }, { oOther, oKnown }, { Urn( "bp", 44 ) } }, oKinds )
		&& oKinds.size() == 3 && oKinds[ 0 ] == oSHA1 && oKinds[ 1 ] == oSHA1
		&& oKinds[ 2 ] == std::vector< Kind >( 1, Kind::Bitprint ),
		"three results, an unknown label in the second" );
}

static void TestInvalid()
{
	Check( Read( Urn( "sha1", 19 ) ) == Kind::Invalid, "sha1 of 19 octets" );
	Check( Read( Urn( "bp", 43 ) ) == Kind::Invalid, "bp of 43 octets" );
	Check( Read( Urn( "bitprint", 43 ) ) == Kind::Invalid, "bitprint of 43 octets" );
	Check( Read( Urn( "ttr", 23 ) ) == Kind::Invalid, "ttr of 23 octets" );
	Check( Read( Urn( "tree:tiger/", 23 ) ) == Kind::Invalid, "tree:tiger/ of 23 octets" );
	Check( Read( Urn( "ed2k", 15 ) ) == Kind::Invalid, "ed2k of 15 octets" );
	Check( Read( Urn( "btih", 19 ) ) == Kind::Invalid, "btih of 19 octets" );
	Check( Read( Urn( "md5", 15 ) ) == Kind::Invalid, "md5 of 15 octets" );
	Check( Read( { 's', 'h', 'a', '1' } ) == Kind::Invalid, "a known label with no end" );
	Check( Read( { 'e', 'x', 'a' } ) == Kind::Invalid, "another label with no end" );
	Check( Read( Urn( "", 20 ) ) == Kind::Invalid, "an empty label" );
	Check( Read( {} ) == Kind::Invalid, "no payload" );
}

int main()
{
	TestKnownLabels();
	TestUnknownLabels();
	TestUnknownBesideKnown();
	TestInvalid();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
