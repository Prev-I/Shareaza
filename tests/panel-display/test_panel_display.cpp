//
// test_panel_display.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// The rules PanelDisplay.h holds, through its public interface. Each table below is one rule:
//   1. The Results box has the G1 line while a started search sends queries and G1 may be asked.
//   2. The Connection box's row groups of a network. In a row of the table, group 0 is first:
//      + shown, - hidden, . left as it is.

#include "PanelDisplay.h"

#include <cstdio>
#include <cstring>

using namespace PanelDisplay;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void TestSearchG1Line()
{
	static const struct { bool bStarted, bSearching, bG1, bShown; const char* pszWhat; } aRows[] =
	{
		{ true,  true,  true,  true,  "a running search with G1" },
		{ true,  true,  false, false, "a running search without G1" },
		{ true,  false, true,  false, "a search that waits for Search More" },
		{ true,  false, false, false, "a waiting search without G1" },
		{ false, true,  true,  false, "a stopped search" },
		{ false, true,  false, false, "a stopped search without G1" },
		{ false, false, true,  false, "a stopped search that waited" },
		{ false, false, false, false, "a stopped search that waited, without G1" },
	};
	for ( const auto& oRow : aRows )
	{
		++g_nChecks;
		if ( SearchG1Line( oRow.bStarted, oRow.bSearching, oRow.bG1 ) == oRow.bShown )
			continue;
		++g_nFailed;
		std::printf( "FAIL: G1 line: %s: want %s\n", oRow.pszWhat, oRow.bShown ? "shown" : "hidden" );
	}
}

static void TestConnectionRows()
{
	const bool Y = true, N = false;
	static const struct { Network oNetwork; const char* pszGroups; const char* pszWhat; } aRows[] =
	{
		// connected, enabled, detail, hub text, leaf text; connecting, nodes, hubs, leaves
		{ { N, Y, Y, Y, Y, 0, 0, 0, 0 }, "----------", "client not connected" },
		{ { N, Y, Y, Y, Y, 2, 1, 1, 1 }, "----------", "client not connected, with neighbours" },
		{ { N, N, Y, Y, Y, 0, 0, 0, 0 }, "----------", "client not connected, network disabled" },
		{ { Y, N, Y, Y, Y, 0, 0, 0, 0 }, "+-----+---", "network disabled" },
		{ { Y, N, N, N, N, 0, 0, 0, 0 }, "+-----+---", "network disabled, basic mode, no texts" },
		{ { Y, N, Y, Y, Y, 1, 1, 1, 1 }, "+-----+---", "network disabled, with neighbours" },

		{ { Y, Y, Y, Y, Y, 0, 0, 0, 0 }, "++-----...", "no neighbour" },
		{ { Y, Y, Y, Y, Y, 3, 0, 0, 0 }, "+-+----...", "connecting" },
		{ { Y, Y, Y, Y, Y, 1, 0, 0, 0 }, "+-+----...", "one connecting" },
		{ { Y, Y, Y, Y, Y, 0, 1, 0, 0 }, "+--+---...", "one node" },
		{ { Y, Y, Y, Y, Y, 0, 0, 1, 0 }, "+---+--...", "one hub" },
		{ { Y, Y, Y, Y, Y, 0, 0, 0, 1 }, "+----+-...", "one leaf" },
		{ { Y, Y, Y, Y, Y, 3, 1, 0, 0 }, "+--+---...", "one node, others connecting" },
		{ { Y, Y, Y, Y, Y, 0, 0, 2, 0 }, "+---+--...", "hubs" },
		{ { Y, Y, Y, Y, Y, 3, 0, 2, 0 }, "+---+--...", "hubs, others connecting" },
		{ { Y, Y, Y, Y, Y, 0, 1, 2, 0 }, "+---+--...", "hubs before nodes" },
		{ { Y, Y, Y, Y, Y, 0, 0, 0, 5 }, "+----+-...", "leaves" },
		{ { Y, Y, Y, Y, Y, 0, 0, 2, 5 }, "+----+-...", "leaves before hubs" },
		{ { Y, Y, Y, Y, Y, 3, 1, 2, 5 }, "+----+-...", "leaves before all" },

		{ { Y, Y, N, Y, Y, 0, 0, 2, 0 }, "+--+---...", "hubs, basic mode" },
		{ { Y, Y, N, Y, Y, 0, 0, 0, 5 }, "+--+---...", "leaves, basic mode" },
		{ { Y, Y, N, Y, Y, 0, 0, 0, 0 }, "++-----...", "no neighbour, basic mode" },
		{ { Y, Y, N, Y, Y, 3, 0, 0, 0 }, "+-+----...", "connecting, basic mode" },
		{ { Y, Y, Y, N, Y, 0, 0, 2, 0 }, "+--+---...", "hubs, no hub text" },
		{ { Y, Y, Y, Y, N, 0, 0, 2, 0 }, "+---+--...", "hubs, no leaf text" },
		{ { Y, Y, Y, Y, N, 0, 0, 0, 5 }, "+--+---...", "leaves, no leaf text" },
		{ { Y, Y, Y, N, Y, 0, 0, 0, 5 }, "+----+-...", "leaves, no hub text" },
		{ { Y, Y, Y, Y, N, 0, 0, 2, 5 }, "+--+---...", "leaves before hubs, no leaf text" },
		{ { Y, Y, Y, N, N, 0, 0, 2, 5 }, "+--+---...", "hubs and leaves, no texts" },
	};
	for ( const auto& oRow : aRows )
	{
		const Rows oRows = ConnectionRows( oRow.oNetwork );
		char szGot[ GroupCount + 1 ] = {};
		for ( int nGroup = 0 ; nGroup < GroupCount ; ++nGroup )
			szGot[ nGroup ] = oRows.aGroup[ nGroup ] == Show ? '+' : oRows.aGroup[ nGroup ] == Hide ? '-' : '.';
		++g_nChecks;
		if ( std::strcmp( szGot, oRow.pszGroups ) == 0 )
			continue;
		++g_nFailed;
		std::printf( "FAIL: rows: %s: got %s, want %s\n", oRow.pszWhat, szGot, oRow.pszGroups );
	}
}

int main()
{
	TestSearchG1Line();
	TestConnectionRows();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed == 0 ? 0 : 1;
}
