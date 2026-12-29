//
// PanelDisplay.h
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

// What two panels show. The Search panel's Results box: whether it has the line "Gnutella: N
// ultrapeers". The Home panel's Connection box: which row groups of a network are visible.
// Header-only and free of MFC, so tests/panel-display/ can build it with any compiler.

#pragma once

namespace PanelDisplay
{

// bG1 is whether G1 queries of the search may go out; bSearching is false while it waits for
// "Search More".
inline bool SearchG1Line(bool bStarted, bool bSearching, bool bG1)
{
	return bStarted && bSearching && bG1;
}

// A network's row groups in the Connection box, by their number within the network's ten.
enum Group
{
	GroupLabel,
	GroupNone,			// no connection and none being made
	GroupConnecting,
	GroupConnected,		// connected, without a count
	GroupHubs,			// the count of hubs
	GroupLeaves,		// the count of leaves
	GroupDisabled,
	GroupCount = 10		// 7 to 9 have no meaning here
};

enum Visibility { Keep, Hide, Show };

struct Rows
{
	Visibility aGroup[ GroupCount ];
};

struct Network
{
	bool bConnected;	// the client is connected
	bool bEnabled;		// the network is enabled today
	bool bDetail;		// the interface is not in basic mode
	bool bHubText;		// the skin has the text that counts the hubs
	bool bLeafText;		// the skin has the text that counts the leaves
	int nConnecting;	// neighbours in any state but connected
	int nNodes;			// connected neighbours, by type
	int nHubs;
	int nLeaves;
};

inline Rows ConnectionRows(const Network& oNetwork)
{
	Rows oRows;
	for ( int nGroup = 0 ; nGroup < GroupCount ; ++nGroup )
		oRows.aGroup[ nGroup ] = Hide;

	if ( ! oNetwork.bConnected )
		return oRows;

	oRows.aGroup[ GroupLabel ] = Show;

	if ( ! oNetwork.bEnabled )
	{
		oRows.aGroup[ GroupDisabled ] = Show;
		return oRows;
	}

	Group nShown;
	if ( oNetwork.nLeaves )
		nShown = oNetwork.bLeafText && oNetwork.bDetail ? GroupLeaves : GroupConnected;
	else if ( oNetwork.nHubs )
		nShown = oNetwork.bHubText && oNetwork.bDetail ? GroupHubs : GroupConnected;
	else if ( oNetwork.nNodes )
		nShown = GroupConnected;
	else
		nShown = oNetwork.nConnecting ? GroupConnecting : GroupNone;
	oRows.aGroup[ nShown ] = Show;

	for ( int nGroup = GroupDisabled + 1 ; nGroup < GroupCount ; ++nGroup )
		oRows.aGroup[ nGroup ] = Keep;

	return oRows;
}

} // namespace PanelDisplay
