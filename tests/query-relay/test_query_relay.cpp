//
// test_query_relay.cpp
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

// Tests shareaza/QueryRelay.h. Expected values are the rules this change sets, stated as
// literals.

#include "QueryRelay.h"

#include <cstdio>

using namespace QueryRelay;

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

static void TestG2()
{
	// A G2 query is not offered to a G1 neighbour, whatever the neighbour is and whatever the caller asks.
	Check( ! OffersToG1( Query::G2, Role::HubAbove, true ), "a G2 query is not offered to a G1 hub above us" );
	Check( ! OffersToG1( Query::G2, Role::HubAbove, false ), "a G2 query is not offered to a G1 hub above us, hubs excluded" );
	Check( ! OffersToG1( Query::G2, Role::Peer, true ), "a G2 query is not offered to a G1 peer" );
	Check( ! OffersToG1( Query::G2, Role::Peer, false ), "a G2 query is not offered to a G1 peer, hubs excluded" );
	Check( ! OffersToG1( Query::G2, Role::LeafBelow, true ), "a G2 query is not offered to a G1 leaf below us" );
	Check( ! OffersToG1( Query::G2, Role::LeafBelow, false ), "a G2 query is not offered to a G1 leaf below us, hubs excluded" );
}

static void TestG1()
{
	Check( OffersToG1( Query::G1, Role::HubAbove, true ), "a G1 query is offered to a G1 hub above us when hubs are included" );
	Check( ! OffersToG1( Query::G1, Role::HubAbove, false ), "a G1 query is not offered to a G1 hub above us when hubs are excluded" );
	Check( OffersToG1( Query::G1, Role::Peer, true ), "a G1 query is offered to a G1 peer when hubs are included" );
	Check( ! OffersToG1( Query::G1, Role::Peer, false ), "a G1 query is not offered to a G1 peer when hubs are excluded" );
	Check( OffersToG1( Query::G1, Role::LeafBelow, true ), "a G1 query is offered to a G1 leaf below us" );
	Check( OffersToG1( Query::G1, Role::LeafBelow, false ), "a G1 query is offered to a G1 leaf below us when hubs are excluded" );
}

static void TestG2Wrapped()
{
	Check( OffersToG1( Query::G2Wrapped, Role::HubAbove, true ), "a wrapped G1 query is offered to a G1 hub above us when hubs are included" );
	Check( ! OffersToG1( Query::G2Wrapped, Role::HubAbove, false ), "a wrapped G1 query is not offered to a G1 hub above us when hubs are excluded" );
	Check( OffersToG1( Query::G2Wrapped, Role::Peer, true ), "a wrapped G1 query is offered to a G1 peer when hubs are included" );
	Check( ! OffersToG1( Query::G2Wrapped, Role::Peer, false ), "a wrapped G1 query is not offered to a G1 peer when hubs are excluded" );
	Check( OffersToG1( Query::G2Wrapped, Role::LeafBelow, true ), "a wrapped G1 query is offered to a G1 leaf below us" );
	Check( OffersToG1( Query::G2Wrapped, Role::LeafBelow, false ), "a wrapped G1 query is offered to a G1 leaf below us when hubs are excluded" );
}

int main()
{
	TestG2();
	TestG1();
	TestG2Wrapped();
	if ( g_nFailed )
	{
		std::printf( "query relay: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "query relay: all %d checks passed\n", g_nChecks );
	return 0;
}
