//
// QueryRelay.h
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

// Which queries CNeighboursWithRouting::RouteQuery offers to a G1 neighbour. Header-only and free
// of MFC, so tests/query-relay/ can build it with any compiler.

#pragma once

namespace QueryRelay
{

// The query RouteQuery was given: a G1 query, a G1 query wrapped in a G2 packet, or a G2 query.
enum class Query { G1, G2Wrapped, G2 };

// What the G1 neighbour is to this client: a hub above it, a peer at its own level, or a leaf
// below it.
enum class Role { HubAbove, Peer, LeafBelow };

// A G2 query is never offered to a G1 neighbour. A G1 query, wrapped or not, is offered to a leaf
// below this client, and to every G1 neighbour when the caller includes hubs.
inline bool OffersToG1(Query nQuery, Role nRole, bool bToHubs)
{
	return nQuery != Query::G2 && ( bToHubs || nRole == Role::LeafBelow );
}

} // namespace QueryRelay
