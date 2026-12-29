//
// PushLimit.h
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

// When the client opens a connection that a push request asks for. Header-only and free of MFC,
// so tests/push-limit/ can build it with any compiler.
//
// Limiter counts the connections it admits in a fixed window of kWindow seconds: at most
// kPerTarget to one address, at most kTotal in all, and of those at most kDatagram for requests
// delivered by datagram. A target whose connection failed is refused for kFailedBan seconds; at
// most kFailedMax failed targets are remembered. A refused request counts nothing and adds no
// failed target. Times are
// seconds on a clock that may wrap; a clock that goes back starts a new window and ends bans.
//
// The predicates say whether a request's target is acceptable at all.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>

#include "ReservedAddresses.h"

namespace PushLimit
{

const uint32_t	kWindow		= 30;	// seconds
const uint32_t	kPerTarget	= 4;	// admitted to one address in a window, all ports together
const uint32_t	kTotal		= 32;	// admitted in a window
const uint32_t	kDatagram	= 16;	// admitted in a window for requests delivered by datagram
const uint32_t	kFailedBan	= 500;	// seconds a failed target is refused
const size_t	kFailedMax	= 1024;	// failed targets remembered

// An IPv4 or IPv6 address, as the bytes in network order.
struct Address
{
	uint8_t nFamily;		// 4 or 6
	uint8_t pBytes[16];		// IPv4 uses the first 4

	bool operator<(const Address& o) const
	{
		if ( nFamily != o.nFamily ) return nFamily < o.nFamily;
		return std::memcmp( pBytes, o.pBytes, sizeof( pBytes ) ) < 0;
	}
	bool operator==(const Address& o) const
	{
		return nFamily == o.nFamily && std::memcmp( pBytes, o.pBytes, sizeof( pBytes ) ) == 0;
	}
};

// pAddress points to 4 bytes in network order.
inline Address AddressV4(const void* pAddress)
{
	Address oAddress = {};
	oAddress.nFamily = 4;
	std::memcpy( oAddress.pBytes, pAddress, 4 );
	return oAddress;
}

// pAddress points to 16 bytes in network order.
inline Address AddressV6(const void* pAddress)
{
	Address oAddress = {};
	oAddress.nFamily = 6;
	std::memcpy( oAddress.pBytes, pAddress, 16 );
	return oAddress;
}

class Limiter
{
public:
	// Whether to open a connection to the target now. An admitted request is counted.
	bool Admit(const Address& oAddress, uint16_t nPort, uint32_t tNow, bool bDatagram)
	{
		if ( ! m_bWindow || uint32_t( tNow - m_tWindow ) >= kWindow )
		{
			m_bWindow = true;
			m_tWindow = tNow;
			m_nTotal = 0;
			m_nDatagram = 0;
			m_pTargets.clear();
		}

		if ( m_nTotal >= kTotal || ( bDatagram && m_nDatagram >= kDatagram ) )
			return false;

		const auto iFailed = m_pFailed.find( Target( oAddress, nPort ) );
		if ( iFailed != m_pFailed.end() && uint32_t( tNow - iFailed->second ) < kFailedBan )
			return false;

		const auto iTarget = m_pTargets.find( oAddress );
		if ( iTarget != m_pTargets.end() && iTarget->second >= kPerTarget )
			return false;

		++m_nTotal;
		if ( bDatagram )
			++m_nDatagram;
		++m_pTargets[ oAddress ];
		return true;
	}

	// The connection to the target failed at tNow.
	void Failed(const Address& oAddress, uint16_t nPort, uint32_t tNow)
	{
		const Target oTarget( oAddress, nPort );
		if ( m_pFailed.find( oTarget ) == m_pFailed.end() && m_pFailed.size() >= kFailedMax )
		{
			auto iOldest = m_pFailed.end();
			for ( auto i = m_pFailed.begin() ; i != m_pFailed.end() ; )
			{
				if ( uint32_t( tNow - i->second ) >= kFailedBan )
				{
					i = m_pFailed.erase( i );
					continue;
				}
				if ( iOldest == m_pFailed.end() || uint32_t( tNow - i->second ) > uint32_t( tNow - iOldest->second ) )
					iOldest = i;
				++i;
			}
			if ( m_pFailed.size() >= kFailedMax )
				m_pFailed.erase( iOldest );
		}
		m_pFailed[ oTarget ] = tNow;
	}

	void Clear()
	{
		m_bWindow = false;
		m_pTargets.clear();
		m_pFailed.clear();
	}

	size_t TargetCount() const { return m_pTargets.size(); }	// addresses counted in the current window
	size_t FailedCount() const { return m_pFailed.size(); }		// failed targets remembered

private:
	struct Target
	{
		Address		oAddress;
		uint16_t	nPort;

		Target(const Address& a, uint16_t n) : oAddress( a ), nPort( n ) {}

		bool operator<(const Target& o) const
		{
			if ( oAddress == o.oAddress ) return nPort < o.nPort;
			return oAddress < o.oAddress;
		}
	};

	bool							m_bWindow = false;
	uint32_t						m_tWindow = 0;		// when the current window started
	uint32_t						m_nTotal = 0;		// admitted in the current window
	uint32_t						m_nDatagram = 0;	// of those, delivered by datagram
	std::map< Address, uint32_t >	m_pTargets;			// admitted per address in the current window
	std::map< Target, uint32_t >	m_pFailed;			// when each failed target failed
};

// A target named by a request delivered by datagram: it has a port, it is the datagram's
// sender, and it is neither reserved nor firewalled.
inline bool AcceptDatagramTarget(bool bPort, bool bReserved, bool bFirewalled, bool bTargetIsSource)
{
	return bPort && bTargetIsSource && ! bReserved && ! bFirewalled;
}

// AcceptDatagramTarget for a Gnutella2 request.
inline bool AcceptG2DatagramTarget(bool bPort, bool bReserved, bool bFirewalled, bool bTargetIsSource, bool bAddressed)
{
	return bPort && ( bTargetIsSource || bAddressed ) && ! bReserved && ! bFirewalled;
}

// A target named by a request delivered by a neighbour: it has a port, and it is neither
// reserved nor firewalled unless the neighbour sent the request itself and names its own address.
inline bool AcceptNeighbourTarget(bool bPort, bool bReserved, bool bFirewalled, bool bDirect, bool bTargetIsNeighbour)
{
	return bPort && ( ! ( bReserved || bFirewalled ) || ( bDirect && bTargetIsNeighbour ) );
}

// A target named by a Gnutella2 request delivered by a neighbour.
inline bool AcceptG2NeighbourTarget(bool bPort, bool bReserved, bool bFirewalled, bool bAddressed)
{
	return bPort && bAddressed && ! bReserved && ! bFirewalled;
}

// An IPv6 target, as 16 bytes in network order.
inline bool AcceptTargetV6(const uint8_t (&a)[16], bool bIgnoreLocal)
{
	return ! ( bIgnoreLocal && Reserved::IsLocalV6( a ) );
}

} // namespace PushLimit
