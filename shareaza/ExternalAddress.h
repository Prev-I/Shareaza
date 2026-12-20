//
// ExternalAddress.h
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

// The external address the client has learnt, and the list of its own addresses. Header-only and
// free of MFC, so tests/external-address/ can build it with any compiler. An IPv4 address is in
// host byte order; an IPv6 address is its 16 bytes in network byte order. Times are seconds on a
// clock that may wrap.
//
// Rules, for public addresses only (neither reserved nor local, ReservedAddresses.h):
// - From a local source, an address is adopted at once and confirmed, and the reports of the
//   address it replaces are dropped.
// - A connection report counts for its address once per /16 network of the reporter; a newer
//   report from the same /16 replaces the older one, whatever address it names. An address
//   reported from kSources networks within kWindow is confirmed.
// - A reported address is adopted when it is confirmed, or when the current address is not.
// - A public current address counts as replaced when another address is adopted and confirmed, at
//   once or later.
// - Reports from other sources are not counted. An IPv6 address is taken from local sources only.
// - An IPv6 address from a local source that is not public is an own address and is never adopted;
//   an own IPv6 address of the internet level that is not public is never given out (Giveable).
// - The own addresses are those seen from local sources, at most kLocal, and those that were the
//   current address, at most kHeld, for each family; the address seen least recently leaves first.

#pragma once

#include "ReservedAddresses.h"

#include <cstddef>
#include <cstdint>
#include <cstring>

// Where a report of the client's external address comes from.
enum class AddressSource
{
	Local,		// the client's own interfaces, sockets and router
	Connection,	// a host on a connection with the client
	Other,		// any other report
};

namespace ExternalAddress
{

const unsigned	kSources	= 2;		// /16 networks that confirm an address
const uint32_t	kWindow		= 30 * 60;	// seconds a report counts
const size_t	kSlots		= 4;		// addresses with reports at once
const size_t	kReporters	= 4;		// /16 networks kept for each address
const size_t	kLocal		= 16;		// own addresses from local sources, per family
const size_t	kHeld		= 8;		// own addresses that were current, per family

enum class Verdict
{
	Ignore,		// nothing changes
	Pending,	// counted; the current address stays
	Adopt,		// the address becomes the current address
};

struct Result
{
	Verdict	nVerdict;
	bool	bReplaced;	// a public current address was replaced by another address, once that address is confirmed
};

struct AddressV6
{
	uint8_t	b[ 16 ];
};

inline bool operator==(const AddressV6& a, const AddressV6& b)
{
	return std::memcmp( a.b, b.b, sizeof( a.b ) ) == 0;
}

inline bool IsPublic(uint32_t nAddress)
{
	return ! Reserved::IsReservedV4( nAddress ) && ! Reserved::IsLocalV4( nAddress );
}

inline bool IsPublic(const AddressV6& oAddress)
{
	return ! Reserved::IsReservedV6( oAddress.b ) && ! Reserved::IsLocalV6( oAddress.b );
}

// Whether an own address may be given out: an address of the internet level only when it is public.
// bInternet is false for an address of a local network.
template< typename T >
inline bool Giveable(const T& oAddress, bool bInternet)
{
	return ! bInternet || IsPublic( oAddress );
}

inline bool IsNone(uint32_t nAddress)
{
	return nAddress == 0;
}

inline bool IsNone(const AddressV6& oAddress)
{
	return oAddress == AddressV6();
}

// The N distinct addresses added most recently, the least recent first.
template< typename T, size_t N >
class Recent
{
public:
	Recent() : m_nCount( 0 ) {}

	// Adds the address as the most recent; once full, the least recent leaves.
	void Add(const T& oAddress)
	{
		size_t nFrom = Find( oAddress );
		if ( nFrom == m_nCount )
		{
			if ( m_nCount < N )
			{
				m_pAddress[ m_nCount++ ] = oAddress;
				return;
			}
			nFrom = 0;
		}
		for ( size_t i = nFrom; i + 1 < m_nCount; ++i )
			m_pAddress[ i ] = m_pAddress[ i + 1 ];
		m_pAddress[ m_nCount - 1 ] = oAddress;
	}

	bool Contains(const T& oAddress) const { return Find( oAddress ) < m_nCount; }
	size_t Count() const { return m_nCount; }
	const T& operator[](size_t i) const { return m_pAddress[ i ]; }
	void Clear() { m_nCount = 0; }

private:
	T		m_pAddress[ N ];
	size_t	m_nCount;

	// The index of the address, or m_nCount.
	size_t Find(const T& oAddress) const
	{
		size_t i = 0;
		while ( i < m_nCount && ! ( m_pAddress[ i ] == oAddress ) )
			++i;
		return i;
	}
};

// The own addresses of one family. An address may be in both lists.
template< typename T >
class Own
{
public:
	void AddLocal(const T& oAddress) { m_oLocal.Add( oAddress ); }
	void AddHeld(const T& oAddress) { m_oHeld.Add( oAddress ); }
	bool Contains(const T& oAddress) const { return m_oLocal.Contains( oAddress ) || m_oHeld.Contains( oAddress ); }
	size_t Count() const { return m_oLocal.Count() + m_oHeld.Count(); }
	const T& operator[](size_t i) const { return i < m_oLocal.Count() ? m_oLocal[ i ] : m_oHeld[ i - m_oLocal.Count() ]; }
	void Clear() { m_oLocal.Clear(); m_oHeld.Clear(); }

private:
	Recent< T, kLocal >	m_oLocal;
	Recent< T, kHeld >	m_oHeld;
};

class Tracker
{
public:
	Tracker() { Reset(); }

	// A report that nAddress is the client's IPv4 address, from nReporter (0 for a local source),
	// while nCurrent is the current address (0 when none).
	Result Report(AddressSource nSource, uint32_t nAddress, uint32_t nReporter, uint32_t nCurrent, uint32_t tNow)
	{
		if ( ! IsPublic( nAddress ) )
			return Result{ Verdict::Ignore, false };

		if ( nSource == AddressSource::Local )
		{
			m_oOwn4.AddLocal( nAddress );
			Confirm( nAddress );
			if ( nAddress != nCurrent )
				Drop( nCurrent );
		}
		else
		{
			if ( nSource != AddressSource::Connection || nReporter == 0 )
				return Result{ Verdict::Ignore, false };

			if ( Count( nAddress, uint16_t( nReporter >> 16 ), tNow ) >= kSources )
				Confirm( nAddress );

			if ( nAddress != nCurrent && ! Confirmed( nAddress ) && Confirmed( nCurrent ) )
				return Result{ Verdict::Pending, false };
		}

		Result oResult = Change( m_oOwn4, nAddress, nCurrent );
		if ( oResult.bReplaced && ! Confirmed( nAddress ) )
		{
			m_bReplacing = true;
			oResult.bReplaced = false;
		}
		else if ( m_bReplacing && Confirmed( nAddress ) )
		{
			m_bReplacing = false;
			oResult.bReplaced = true;
		}
		return oResult;
	}

	// A report that oAddress is the client's IPv6 address, while oCurrent is the current address.
	Result Report(AddressSource nSource, const AddressV6& oAddress, const AddressV6& oCurrent)
	{
		if ( nSource != AddressSource::Local )
			return Result{ Verdict::Ignore, false };

		m_oOwn6.AddLocal( oAddress );
		if ( ! IsPublic( oAddress ) )
			return Result{ Verdict::Ignore, false };

		return Change( m_oOwn6, oAddress, oCurrent );
	}

	bool Confirmed(uint32_t nAddress) const
	{
		return m_bConfirmed && m_nConfirmed == nAddress;
	}

	bool Contains(uint32_t nAddress) const { return m_oOwn4.Contains( nAddress ); }
	bool Contains(const AddressV6& oAddress) const { return m_oOwn6.Contains( oAddress ); }

	Own< uint32_t >& OwnV4() { return m_oOwn4; }
	const Own< uint32_t >& OwnV4() const { return m_oOwn4; }
	Own< AddressV6 >& OwnV6() { return m_oOwn6; }
	const Own< AddressV6 >& OwnV6() const { return m_oOwn6; }

	void Reset()
	{
		m_bConfirmed = false;
		m_nConfirmed = 0;
		m_bReplacing = false;
		for ( size_t i = 0; i < kSlots; ++i )
			m_pSlot[ i ].nReporters = 0;
		m_oOwn4.Clear();
		m_oOwn6.Clear();
	}

private:
	// The reports that count for one address: their /16 networks and times.
	struct Slot
	{
		uint32_t	nAddress;
		uint16_t	pNetwork[ kReporters ];
		uint32_t	pTime[ kReporters ];
		size_t		nReporters;	// 0: the slot is free
	};

	Slot				m_pSlot[ kSlots ];
	bool				m_bConfirmed;
	uint32_t			m_nConfirmed;
	bool				m_bReplacing;	// a public IPv4 current address was replaced by one not yet confirmed
	Own< uint32_t >		m_oOwn4;
	Own< AddressV6 >	m_oOwn6;

	void Confirm(uint32_t nAddress)
	{
		m_bConfirmed = true;
		m_nConfirmed = nAddress;
	}

	template< typename T >
	static Result Change(Own< T >& oOwn, const T& oAddress, const T& oCurrent)
	{
		if ( oAddress == oCurrent )
			return Result{ Verdict::Ignore, false };
		if ( ! IsNone( oCurrent ) )
			oOwn.AddHeld( oCurrent );
		oOwn.AddHeld( oAddress );
		return Result{ Verdict::Adopt, IsPublic( oCurrent ) };
	}

	// Drops the reports of an address.
	void Drop(uint32_t nAddress)
	{
		for ( size_t s = 0; s < kSlots; ++s )
		{
			if ( m_pSlot[ s ].nReporters && m_pSlot[ s ].nAddress == nAddress )
				m_pSlot[ s ].nReporters = 0;
		}
	}

	static void Remove(Slot& oSlot, size_t i)
	{
		--oSlot.nReporters;
		oSlot.pNetwork[ i ] = oSlot.pNetwork[ oSlot.nReporters ];
		oSlot.pTime[ i ] = oSlot.pTime[ oSlot.nReporters ];
	}

	// Seconds since the newest report in a slot.
	static uint32_t Age(const Slot& oSlot, uint32_t tNow)
	{
		uint32_t nAge = UINT32_MAX;
		for ( size_t i = 0; i < oSlot.nReporters; ++i )
		{
			if ( uint32_t( tNow - oSlot.pTime[ i ] ) < nAge )
				nAge = tNow - oSlot.pTime[ i ];
		}
		return nAge;
	}

	// Counts the report and returns the /16 networks that count for nAddress.
	size_t Count(uint32_t nAddress, uint16_t nNetwork, uint32_t tNow)
	{
		// Drop the reports that expired and any report of this network.
		for ( size_t s = 0; s < kSlots; ++s )
		{
			Slot& oSlot = m_pSlot[ s ];
			for ( size_t i = oSlot.nReporters; i-- > 0; )
			{
				if ( oSlot.pNetwork[ i ] == nNetwork || uint32_t( tNow - oSlot.pTime[ i ] ) >= kWindow )
					Remove( oSlot, i );
			}
		}

		// The slot of the address; else a free one; else the one with the oldest newest report.
		Slot* pSlot = NULL;
		for ( size_t s = 0; s < kSlots && ! pSlot; ++s )
		{
			if ( m_pSlot[ s ].nReporters && m_pSlot[ s ].nAddress == nAddress )
				pSlot = &m_pSlot[ s ];
		}
		for ( size_t s = 0; s < kSlots && ! pSlot; ++s )
		{
			if ( ! m_pSlot[ s ].nReporters )
				pSlot = &m_pSlot[ s ];
		}
		if ( ! pSlot )
		{
			pSlot = &m_pSlot[ 0 ];
			for ( size_t s = 1; s < kSlots; ++s )
			{
				if ( Age( m_pSlot[ s ], tNow ) > Age( *pSlot, tNow ) )
					pSlot = &m_pSlot[ s ];
			}
			pSlot->nReporters = 0;
		}
		if ( ! pSlot->nReporters )
			pSlot->nAddress = nAddress;

		// A full slot drops its oldest report.
		if ( pSlot->nReporters == kReporters )
		{
			size_t nOldest = 0;
			for ( size_t i = 1; i < kReporters; ++i )
			{
				if ( uint32_t( tNow - pSlot->pTime[ i ] ) > uint32_t( tNow - pSlot->pTime[ nOldest ] ) )
					nOldest = i;
			}
			Remove( *pSlot, nOldest );
		}

		pSlot->pNetwork[ pSlot->nReporters ] = nNetwork;
		pSlot->pTime[ pSlot->nReporters ] = tNow;
		++pSlot->nReporters;
		return pSlot->nReporters;
	}
};

} // namespace ExternalAddress
