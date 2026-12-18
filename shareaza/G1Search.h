//
// G1Search.h
//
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

// Which TTL a search sends to one G1 ultrapeer over TCP, if it sends at all: the per-neighbour
// query throttle, the X-Ext-Probes rule and the result cap. The core reads no clock and does no
// I/O. Header-only and free of MFC, so tests/g1-search/ can build it with any compiler.
// Design: docs/g1/2026-12-06-coupling-map.md, rank 1.

#pragma once

#include <cstdint>

namespace G1Search
{

struct Ultrapeer
{
	bool		bExtProbes;			// "X-Ext-Probes" from the handshake
	uint32_t	nMaxTtl;			// CNeighbour::GetMaxTTL()
	uint32_t	tLastQuery;			// CNeighbour::m_tLastQuery, seconds
};

struct Limits
{
	uint32_t	nQueryThrottle;		// Gnutella1.QueryThrottle, seconds
	uint32_t	nMaxResults;		// Gnutella.MaxResults
};

struct Next
{
	bool		bSend;
	uint32_t	nTtl;				// set when bSend
};

// pLastTtl is null when this search has not queried the ultrapeer. An ultrapeer with
// X-Ext-Probes gets TTL 1, then one more per query up to its maximum, until the search has its
// results. One without it gets a single query at its maximum TTL. The time test wraps like the
// DWORD arithmetic it replaces.
inline Next NextQuery(const Ultrapeer& oPeer, const uint32_t* pLastTtl, uint32_t nHits,
	uint32_t tNow, const Limits& oLimits)
{
	if ( tNow < oPeer.tLastQuery + oLimits.nQueryThrottle )
		return Next{ false, 0 };
	if ( ! pLastTtl )
		return Next{ true, oPeer.bExtProbes ? 1u : oPeer.nMaxTtl };
	if ( ! oPeer.bExtProbes || *pLastTtl >= oPeer.nMaxTtl || nHits >= oLimits.nMaxResults )
		return Next{ false, 0 };
	return Next{ true, *pLastTtl + 1 };
}

}
