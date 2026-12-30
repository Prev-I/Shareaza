//
// G1UdpIntake.h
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

// Which G1 UDP datagrams the client takes in: the query hits it delivers, the queries it
// answers and the pongs whose host lists it adds to the G1 host cache. Header-only and free of MFC, so tests/g1-udp-intake/
// can build it with any compiler. The caller passes in what it knows about the datagram.

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>

namespace G1UdpIntake
{

const size_t	kHostEntry		= 6;	// an IPP or DIPP entry: IPv4 address and port
const size_t	kPongHostsMax	= 30;	// entries read from one IPP or DIPP item
const uint32_t	kCacheWindow	= 60;	// seconds after a UDP host cache was contacted

// A UDP query hit is delivered when GUESS accepted it, or when it comes from the local network
// for a search of this client.
inline bool AcceptUdpHit(bool bGuessAccepted, bool bFromLan, bool bOwnSearch)
{
	return bGuessAccepted || ( bFromLan && bOwnSearch );
}

// A UDP query is answered when it comes from the local network.
inline bool AcceptUdpQuery(bool bFromLan)
{
	return bFromLan;
}

// The hosts a UDP pong lists are taken when it comes from the local network, or when it answers
// the last ping sent to a G1 UDP host cache that the client contacted at most nWindow seconds
// before tNow. Times are seconds on a clock that may wrap.
inline bool HarvestUdpPong(bool bFromLan, bool bAnswersPing, uint32_t tNow, uint32_t tAccessed, uint32_t nWindow)
{
	return bFromLan || ( bAnswersPing && uint32_t( tNow - tAccessed ) <= nWindow );
}

// How many entries to read from an IPP or DIPP item of nItemLength bytes: none when the length
// is not a whole number of entries, and at most kPongHostsMax.
inline size_t CappedEntries(size_t nItemLength)
{
	if ( nItemLength % kHostEntry != 0 ) return 0;
	return (std::min)( nItemLength / kHostEntry, kPongHostsMax );
}

// An IPv4 address of this client with its subnet mask, both in host byte order.
struct OwnAddress
{
	uint32_t	nAddress;
	uint32_t	nMask;
};

// 10/8, 172.16/12, 192.168/16 or 169.254/16, in host byte order.
inline bool IsPrivateOrLinkLocal(uint32_t nAddress)
{
	return ( nAddress & 0xFF000000u ) == 0x0A000000u
		|| ( nAddress & 0xFFF00000u ) == 0xAC100000u
		|| ( nAddress & 0xFFFF0000u ) == 0xC0A80000u
		|| ( nAddress & 0xFFFF0000u ) == 0xA9FE0000u;
}

// A source is on the local network when it is in the subnet of one of the client's own
// addresses, and both are private or link-local. An own address without a mask matches nothing.
// Addresses in host byte order.
inline bool FromOwnSubnet(uint32_t nSource, const OwnAddress* pOwn, size_t nCount)
{
	if ( ! IsPrivateOrLinkLocal( nSource ) )
		return false;
	for ( size_t i = 0; i < nCount; ++i )
	{
		const OwnAddress& oOwn = pOwn[ i ];
		if ( oOwn.nMask && IsPrivateOrLinkLocal( oOwn.nAddress ) &&
			( oOwn.nAddress & oOwn.nMask ) == ( nSource & oOwn.nMask ) )
			return true;
	}
	return false;
}

} // namespace G1UdpIntake
