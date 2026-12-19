//
// G2QueryAck.h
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

// How long a G2 query acknowledgement makes the client wait before it queries a host again, and
// which host that wait applies to. Header-only and free of MFC, so tests/g2-query-ack/ can build
// it with any compiler. Times are seconds since 1970 in 32 bits, as the client keeps them.

#pragma once

#include <cstdint>

namespace G2QueryAck
{

const uint32_t	kRetryCap	= 3600;	// most seconds one acknowledgement makes the client wait

// The time until which a host is not queried, after an acknowledgement taken at tNow asks for
// nRetryAfter seconds, where tCurrent (0: none) is the time already set. The result is at most
// nCap seconds after tNow, and stops at the end of the 32-bit clock. nRetryAfter 0 keeps tCurrent.
inline uint32_t RetryUntil(uint32_t tNow, uint32_t tCurrent, uint32_t nRetryAfter, uint32_t nCap)
{
	if ( nRetryAfter == 0 )
		return tCurrent;

	uint64_t tUntil = uint64_t( tNow ) + nRetryAfter;
	if ( tCurrent > tUntil )
		tUntil = tCurrent;
	const uint64_t tLast = uint64_t( tNow ) + nCap;
	if ( tUntil > tLast )
		tUntil = tLast;
	return tUntil > UINT32_MAX ? UINT32_MAX : uint32_t( tUntil );
}

// Whether the retry time of an acknowledgement goes to the cached host at nFromIPv4 (0: none).
// When a G2 neighbour delivered it, it names that host only when bAnswerAwaited, an answer from
// that host to this client is awaited; with no delivering neighbour, it names only its sender, at
// nSenderIPv4 (0: no IPv4 address).
inline bool RetryNamesHost(bool bFromNeighbour, bool bAnswerAwaited, uint32_t nFromIPv4,
	uint32_t nSenderIPv4)
{
	if ( nFromIPv4 == 0 )
		return false;
	return bFromNeighbour ? bAnswerAwaited : nFromIPv4 == nSenderIPv4;
}

// Whether a stored retry time tRetryAfter (0: none) still keeps a host from being queried at tNow:
// it is ahead of tNow by at most nCap seconds.
inline bool RetryHolds(uint32_t tRetryAfter, uint32_t tNow, uint32_t nCap)
{
	return tRetryAfter != 0 && tNow < tRetryAfter && uint64_t( tRetryAfter ) <= uint64_t( tNow ) + nCap;
}

} // namespace G2QueryAck
