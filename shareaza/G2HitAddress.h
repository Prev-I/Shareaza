//
// G2HitAddress.h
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

// The node address of a Gnutella2 query hit: the form CLocalSearch::CreatePacketG2 writes, and the
// port CQueryHit::FromG2Packet keeps. Header-only and free of MFC, so tests/g2-hit-address/ can
// build it with any compiler.

#pragma once

#include <cstddef>
#include <cstdint>

namespace G2HitAddress
{

const size_t	kIPv4		= 6;	// IPv4 address and port
const size_t	kIPv4IPv6	= 24;	// IPv4 address and port, then IPv6 address and port

// The length of the node address to write. IPv6 is part of it only when this client has an IPv6
// address and port to give.
inline size_t Length(bool bIPv6Address, uint16_t nPortIPv6)
{
	return bIPv6Address && nPortIPv6 ? kIPv4IPv6 : kIPv4;
}

// The port of a hit that gives both an IPv4 and an IPv6 address. A hit keeps one port, and its address is
// the IPv4 one whenever there is one (CQueryHit::IsIPv6Hit), so the port comes from the same part.
inline uint16_t Port(bool bIPv4Address, uint16_t nPort, uint16_t nPortIPv6)
{
	return bIPv4Address ? nPort : nPortIPv6;
}

} // namespace G2HitAddress
