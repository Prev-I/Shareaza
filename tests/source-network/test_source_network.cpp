//
// test_source_network.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// Interface under test: SourceNetwork::IsAllowed and SourceNetwork::IsForGnutella. The rules, for a client
// that uses only networks that are on (Connection.RequireForTransfers):
//  1. A source that no search result and no answer ties to Gnutella or Gnutella2 needs only a connected client.
//  2. A source its answers name as Gnutella, Gnutella2 or both needs one of those networks on.
//  3. The network of the search result counts beside those of the answers: a source found on Gnutella2
//     stays usable with Gnutella2 on when its answers name Gnutella only, and the other way round.
//  4. Until an answer names a network, a source found on either network needs one of the two on: which
//     of them it speaks is not known yet.
//  5. A source is passed on to Gnutella clients when its answers name Gnutella, alone or with Gnutella2.

#include "SourceNetwork.h"

#include <cstdio>

using namespace SourceNetwork;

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

// Whether a source may be used with the client connected
static bool Allowed(int nAnswer, int nHit, bool bG1, bool bG2)
{
	return IsAllowed( nAnswer, nHit, true, bG1, bG2 );
}

int main()
{
	Case( "a plain HTTP source needs only a connected client" );
	Check( IsAllowed( 0, 0, true, false, false ), "connected, both networks off" );
	Check( ! IsAllowed( 0, 0, false, true, true ), "not connected" );

	Case( "a source known from its answers only" );
	Check( Allowed( 1, 0, true, false ), "Gnutella, with Gnutella on" );
	Check( ! Allowed( 1, 0, false, true ), "Gnutella, with Gnutella2 on" );
	Check( Allowed( 2, 0, false, true ), "Gnutella2, with Gnutella2 on" );
	Check( ! Allowed( 2, 0, true, false ), "Gnutella2, with Gnutella on" );
	Check( Allowed( 3, 0, true, false ), "both, with Gnutella on" );
	Check( Allowed( 3, 0, false, true ), "both, with Gnutella2 on" );
	Check( ! Allowed( 3, 0, false, false ), "both, with neither on" );

	Case( "a source found on Gnutella2 whose answers name Gnutella" );
	Check( Allowed( 1, 2, false, true ), "Gnutella2 on" );
	Check( Allowed( 1, 2, true, false ), "Gnutella on" );
	Check( ! Allowed( 1, 2, false, false ), "neither on" );

	Case( "a source found on Gnutella" );
	Check( Allowed( 1, 1, true, false ), "Gnutella on" );
	Check( ! Allowed( 1, 1, false, true ), "Gnutella2 on" );
	Check( Allowed( 2, 1, true, false ), "its answers name Gnutella2, Gnutella on" );

	Case( "a source found on Gnutella2 whose answers name Gnutella2 alone" );
	Check( Allowed( 2, 2, false, true ), "Gnutella2 on" );
	Check( ! Allowed( 2, 2, true, false ), "Gnutella on" );

	Case( "a source found on both networks" );
	Check( Allowed( 1, 3, false, true ), "Gnutella2 on" );
	Check( ! Allowed( 1, 3, false, false ), "neither on" );

	Case( "a source found by a search, before an answer names a network" );
	Check( Allowed( 0, 2, false, true ), "found on Gnutella2, Gnutella2 on" );
	Check( Allowed( 0, 2, true, false ), "found on Gnutella2, Gnutella on" );
	Check( Allowed( 0, 1, false, true ), "found on Gnutella, Gnutella2 on" );
	Check( ! Allowed( 0, 1, false, false ), "found on Gnutella, neither on" );
	Check( ! Allowed( 0, 2, false, false ), "found on Gnutella2, neither on" );

	Case( "sources passed on to Gnutella clients" );
	Check( IsForGnutella( 1 ), "answers name Gnutella" );
	Check( IsForGnutella( 3 ), "answers name both" );
	Check( ! IsForGnutella( 2 ), "answers name Gnutella2 alone" );
	Check( ! IsForGnutella( 0 ), "no answer named a network" );

	std::printf( "%d cases, %d checks, %d failed\n", g_nCases, g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
