//
// test_neighbour_broadcast.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// Expected values are the rules of CNeighboursWithRouting::Broadcast as it was written inline:
//  1. EnableGGEP off and a GGEP packet: nobody.
//  2. A packet without GGEP: every neighbour of the packet's protocol, whatever the setting
//     and whatever the neighbour announced.
//  3. A GGEP packet with EnableGGEP on: only neighbours that announced GGEP.
//  4. A neighbour of another protocol never receives the packet.

#include "NeighbourBroadcast.h"

#include <cstdio>

using namespace NeighbourBroadcast;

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

static const int PROTO_G1 = 1, PROTO_G2 = 2;

int main()
{
	Case( "GGEP packet with EnableGGEP off reaches nobody" );
	Check( ! PacketAllowed( false, true ), "packet not allowed" );
	Check( ! Wants( false, true, true, PROTO_G1, PROTO_G1 ), "GGEP neighbour excluded" );
	Check( ! Wants( false, true, false, PROTO_G1, PROTO_G1 ), "plain neighbour excluded" );

	Case( "packet without GGEP reaches every neighbour of its protocol" );
	for ( int nEnable = 0 ; nEnable < 2 ; ++nEnable )
	{
		const bool bEnable = nEnable != 0;
		Check( PacketAllowed( bEnable, false ), "packet allowed" );
		Check( Wants( bEnable, false, true, PROTO_G1, PROTO_G1 ), "GGEP neighbour included" );
		Check( Wants( bEnable, false, false, PROTO_G1, PROTO_G1 ), "plain neighbour included" );
		Check( Wants( bEnable, false, false, PROTO_G2, PROTO_G2 ), "plain G2 neighbour, G2 packet included" );
	}

	Case( "GGEP packet with EnableGGEP on reaches only GGEP neighbours" );
	Check( PacketAllowed( true, true ), "packet allowed" );
	Check( Wants( true, true, true, PROTO_G1, PROTO_G1 ), "GGEP neighbour included" );
	Check( ! Wants( true, true, false, PROTO_G1, PROTO_G1 ), "plain neighbour excluded" );

	Case( "a neighbour of another protocol never receives the packet" );
	for ( int nMask = 0 ; nMask < 8 ; ++nMask )
	{
		Check( ! Wants( ( nMask & 1 ) != 0, ( nMask & 2 ) != 0, ( nMask & 4 ) != 0, PROTO_G2, PROTO_G1 ),
			"G2 neighbour, G1 packet" );
		Check( ! Wants( ( nMask & 1 ) != 0, ( nMask & 2 ) != 0, ( nMask & 4 ) != 0, PROTO_G1, PROTO_G2 ),
			"G1 neighbour, G2 packet" );
	}

	std::printf( "%d cases, %d checks, %d failed\n", g_nCases, g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
