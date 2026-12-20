//
// NeighbourBroadcast.h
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

// Which neighbours CNeighboursWithRouting::Broadcast sends a packet to. The connection state and
// the neighbour to skip stay at the call site. Header-only and free of MFC, so
// tests/neighbour-broadcast/ can build it with any compiler.

#pragma once

namespace NeighbourBroadcast
{

// A packet that carries GGEP is sent to nobody while Gnutella1.EnableGGEP is off.
inline bool PacketAllowed(bool bEnableGGEP, bool bPacketGGEP)
{
	return bEnableGGEP || ! bPacketGGEP;
}

// Whether one neighbour is a recipient, apart from its state and the neighbour to skip.
// The protocols are PROTOCOLID values, compared as plain integers.
inline bool Wants(bool bEnableGGEP, bool bPacketGGEP, bool bNeighbourGGEP,
	int nNeighbourProtocol, int nPacketProtocol)
{
	if ( ! PacketAllowed( bEnableGGEP, bPacketGGEP ) )
		return false;
	// With GGEP enabled, neighbours that did not announce GGEP are skipped only for a GGEP packet
	const bool bGGEPOk = ! bPacketGGEP || bNeighbourGGEP;
	return bGGEPOk && nNeighbourProtocol == nPacketProtocol;
}

}
