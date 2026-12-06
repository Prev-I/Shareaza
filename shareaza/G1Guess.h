//
// G1Guess.h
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

// The GUESS 0.2 client core for a Gnutella leaf: which ultrapeers a search queries
// over UDP and when, and which UDP hits a search accepts. The core reads no clock
// and does no I/O. The caller passes the time in and sends the actions it returns.
// Header-only and free of MFC, so tests/g1-guess/ can build it with any compiler.
// Design: docs/g1/2026-12-06-guess-design.md

#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <vector>

#include "ReservedAddresses.h"

namespace G1Guess
{

typedef uint64_t TimeMs;

struct Endpoint
{
	uint32_t	ip = 0;				// IN_ADDR::s_addr
	uint16_t	port = 0;			// host order
};

inline bool operator==(const Endpoint& a, const Endpoint& b)
{
	return a.ip == b.ip && a.port == b.port;
}

inline bool operator!=(const Endpoint& a, const Endpoint& b)
{
	return ! ( a == b );
}

inline bool operator<(const Endpoint& a, const Endpoint& b)
{
	return a.ip != b.ip ? a.ip < b.ip : a.port < b.port;
}

struct Correlator					// a message GUID
{
	uint8_t		bytes[ 16 ];
};

inline bool operator==(const Correlator& a, const Correlator& b)
{
	return std::memcmp( a.bytes, b.bytes, sizeof( a.bytes ) ) == 0;
}

inline bool operator!=(const Correlator& a, const Correlator& b)
{
	return ! ( a == b );
}

inline bool operator<(const Correlator& a, const Correlator& b)
{
	return std::memcmp( a.bytes, b.bytes, sizeof( a.bytes ) ) < 0;
}

// The sender's clock may run slightly behind a time another thread recorded.
inline TimeMs Elapsed(TimeMs tNow, TimeMs tThen)
{
	return tNow > tThen ? tNow - tThen : 0;
}

// IN_ADDR::s_addr holds the address bytes in network order, whatever the host.
inline uint32_t ToHostOrder(uint32_t nIP)
{
	uint8_t b[ 4 ] = {};
	std::memcpy( b, &nIP, sizeof( b ) );
	return ( uint32_t( b[ 0 ] ) << 24 ) | ( uint32_t( b[ 1 ] ) << 16 ) | ( uint32_t( b[ 2 ] ) << 8 ) | b[ 3 ];
}

constexpr size_t	kQkMin			= 4;
constexpr size_t	kQkMax			= 16;
constexpr size_t	kIppMax			= 20;		// entries read from one IPP item
constexpr size_t	kIppEntry		= 6;		// 4 address bytes, 2 port bytes little-endian
constexpr uint16_t	kMinHintPort	= 1024;
constexpr int		kGuidDraws		= 4;
constexpr uint32_t	kBackoffShiftMax = 20;		// the back-off stops doubling here

class QueryKey;
inline bool ParseQK(const uint8_t* pData, size_t nLength, QueryKey* pOut);

// Only ParseQK creates a key with bytes, so every key in use came from a parsed pong.
class QueryKey
{
public:
	const uint8_t*	Data() const { return m_pBytes; }
	size_t			Size() const { return m_nSize; }

private:
	friend bool ParseQK(const uint8_t*, size_t, QueryKey*);

	uint8_t		m_pBytes[ kQkMax ] = {};
	uint8_t		m_nSize = 0;
};

inline bool operator==(const QueryKey& a, const QueryKey& b)
{
	return a.Size() == b.Size() && std::memcmp( a.Data(), b.Data(), a.Size() ) == 0;
}

inline bool operator!=(const QueryKey& a, const QueryKey& b)
{
	return ! ( a == b );
}

// The parsers read an item that is present. A present item may have no bytes, and then its
// pointer may be null: presence is the PongItem flag, never the pointer. A null pointer carries
// no bytes, whatever its length says.

// A `QK` item outside 4 to 16 bytes is no key.
inline bool ParseQK(const uint8_t* pData, size_t nLength, QueryKey* pOut)
{
	if ( ! pData || nLength < kQkMin || nLength > kQkMax ) return false;
	std::memcpy( pOut->m_pBytes, pData, nLength );
	pOut->m_nSize = uint8_t( nLength );
	return true;
}

// The `GUE` version byte. An empty item means 0.1 and a first byte of 0 leaves the version
// unknown. Later bytes are never read.
inline uint8_t ParseGUE(const uint8_t* pData, size_t nLength)
{
	return ( ! pData || nLength == 0 ) ? uint8_t( 0x01 ) : pData[ 0 ];
}

// The `X-Guess: <major>.<minor>` handshake value as major << 4 | minor, the byte that `GUE`
// carries. Anything but two decimal numbers below 16 around one dot gives 0.
template < typename C >
inline uint8_t ParseXGuess(const C* psz)
{
	if ( ! psz ) return 0;
	unsigned nPart[ 2 ] = {};
	for ( int i = 0; i < 2; ++i )
	{
		if ( i == 1 && *psz++ != C( '.' ) ) return 0;
		if ( *psz < C( '0' ) || *psz > C( '9' ) ) return 0;
		for ( ; *psz >= C( '0' ) && *psz <= C( '9' ); ++psz )
		{
			nPart[ i ] = nPart[ i ] * 10 + unsigned( *psz - C( '0' ) );
			if ( nPart[ i ] > 15 ) return 0;
		}
	}
	return *psz ? 0 : uint8_t( nPart[ 0 ] << 4 | nPart[ 1 ] );
}

// Reads the first nMax entries of an `IPP` item into pOut. A length that is not a whole number
// of entries gives none.
inline size_t ParseIPP(const uint8_t* pData, size_t nLength, Endpoint* pOut, size_t nMax)
{
	if ( ! pData || nLength % kIppEntry != 0 ) return 0;
	const size_t nCount = (std::min)( nLength / kIppEntry, nMax );
	for ( size_t i = 0; i < nCount; ++i )
	{
		const uint8_t* p = pData + i * kIppEntry;
		std::memcpy( &pOut[ i ].ip, p, 4 );
		pOut[ i ].port = uint16_t( p[ 4 ] | ( p[ 5 ] << 8 ) );
	}
	return nCount;
}

// The raw payload of one GGEP item of a pong.
struct PongItem
{
	bool			bPresent = false;
	const uint8_t*	pData = nullptr;
	size_t			nLength = 0;
};

struct PongItems
{
	Endpoint		oNamed;
	PongItem		oQK, oGUE, oIPP;
};

struct Pong
{
	bool		bHasKey = false;
	QueryKey	oKey;
	uint8_t		nVersion = 0;			// GUE byte; 0 when absent or 0
	Endpoint	pNamed[ 1 + kIppMax ] = {};	// oNamed, then the IPP entries
	size_t		nNamed = 0;
};

// False means the whole pong is discarded: no key, no ack and no hints.
inline bool ParsePong(const PongItems& oItems, Pong* pOut)
{
	Pong oPong;
	if ( oItems.oQK.bPresent )
	{
		if ( ! ParseQK( oItems.oQK.pData, oItems.oQK.nLength, &oPong.oKey ) ) return false;
		oPong.bHasKey = true;
	}
	if ( oItems.oGUE.bPresent )
		oPong.nVersion = ParseGUE( oItems.oGUE.pData, oItems.oGUE.nLength );
	oPong.pNamed[ 0 ] = oItems.oNamed;
	oPong.nNamed = 1;
	if ( oItems.oIPP.bPresent )
		oPong.nNamed += ParseIPP( oItems.oIPP.pData, oItems.oIPP.nLength, oPong.pNamed + 1, kIppMax );
	*pOut = oPong;
	return true;
}

struct Hooks
{
	bool	(*IsAllowed)(Endpoint oTo);			// own and denied addresses, and the network's private and link-local ones
	void	(*NewGuid)(Correlator* pOut);		// a fresh random GUID
};

struct Limits
{
	TimeMs		tPhase			= 600000;		// from the end of the start delay
	TimeMs		tRpcTimeout		= 35000;
	TimeMs		tBackoff		= 5000;			// after n consecutive timeouts an IP waits tBackoff << n
	TimeMs		tSkip			= 3600000;		// after nSkipTimeouts in a row, from the last one
	TimeMs		tKeyPingGap		= 60000;
	TimeMs		tNotGuess		= 300000;
	TimeMs		tKeyLifetime	= 86000000;
	TimeMs		tSettledKeep	= 120000;
	TimeMs		tRateWindow		= 1000;
	TimeMs		tLinger			= 300000;
	uint32_t	nAlpha			= 5;
	uint32_t	nAlphaUnproven	= 2;
	uint32_t	nSkipTimeouts	= 5;
	uint32_t	nKeyPings		= 32;			// pending, process-wide
	uint32_t	nRate			= 5;			// datagrams per tRateWindow
	uint32_t	nIPs			= 100;			// queried per phase
	uint32_t	nPerNet			= 2;			// IPs tried per /24 per phase
	uint32_t	nNoReply		= 10;
	uint32_t	nHitBudget		= 50;
};

enum class Source { Hint, Proven };
enum class PhaseState { Idle, Waiting, Running, Finished };
enum class EndReason { None, ResultCap, NoHosts, HostCap, TimeCap, NoReplies };
enum class KeyPingOutcome { Pending, Keyed, NotGuess, Expired };
enum class HitVerdict { NotGuess, Accept, Reject };
enum class Gate { Ready, Wait, Skip };

struct Action
{
	enum class Kind { None, KeyPing, Query, Finished };

	Kind		nKind = Kind::None;
	Endpoint	oTo = {};
	Correlator	oGuid = {};					// KeyPing: its fresh GUID
	QueryKey	oKey;						// Query
	EndReason	nReason = EndReason::None;	// Finished
};

struct StepInput
{
	uint32_t		nResults;				// results over all networks
	uint32_t		nResultCap;
	const uint32_t*	pSkipIPs;				// IPs of connected G1 neighbours
	size_t			nSkipIPs;
};

struct HostEntry
{
	Source		nSource = Source::Hint;
	uint8_t		nVersion = 0;
	bool		bHasKey = false;
	QueryKey	oKey;
	TimeMs		tKey = 0;
	TimeMs		tSeen = 0;
};

// One host as a phase sees it. nGate holds the table's per-IP rules; the phase adds its own.
struct Candidate
{
	Endpoint	oHost = {};
	Gate		nGate = Gate::Ready;
	bool		bKeyed = false;				// holds a key that is still usable
	bool		bProven = false;
	bool		bReplied = false;			// its IP ever sent a matched reply
	QueryKey	oKey;
	TimeMs		tSeen = 0;
};

// The GUESS hosts, their keys, per-IP state, key pings and datagram send times, for the
// whole process, and the Limits every phase reads. Every public call that carries a time first
// expires what that time has passed. Phase, a friend, alone calls the private methods that
// record RPCs and their outcomes.
class HostTable
{
public:
	HostTable(Hooks oHooks, size_t nCapacity = 1024, const Limits& oLimits = Limits())
		: m_oHooks( oHooks ), m_nCapacity( nCapacity ), m_oLimits( oLimits )
	{
	}

	// A handshake or a hops-0 TCP pong from the host itself proves it.
	void OnGuessHost(Endpoint oHost, uint8_t nVersion, TimeMs tNow)
	{
		Expire( tNow );
		if ( HostEntry* pHost = Promote( oHost, tNow ) )
			pHost->nVersion = nVersion;
	}

	// Any other TCP pong, and every address a pong names, is only a hint.
	void OnGuessHint(Endpoint oHost, TimeMs tNow)
	{
		Expire( tNow );
		AddHint( oHost, tNow );
	}

	// True when the pong answers a pending key ping, which it then settles.
	bool OnKeyPong(const Correlator& oGuid, uint32_t nFromIP, const Pong& oPong, TimeMs tNow)
	{
		Expire( tNow );
		const auto i = m_pKeyPings.find( oGuid );
		if ( i == m_pKeyPings.end() || i->second.nOutcome != KeyPingOutcome::Pending || i->second.oTo.ip != nFromIP )
			return false;

		KeyPingRecord& oPing = i->second;
		oPing.tSettled = tNow;
		if ( oPong.bHasKey )
		{
			oPing.nOutcome = KeyPingOutcome::Keyed;
			OnReply( oPing.oTo, oPong, tNow );
		}
		else
		{
			oPing.nOutcome = KeyPingOutcome::NotGuess;
			IpState& oIp = m_pIps[ nFromIP ];
			oIp.nTimeouts = 0;
			oIp.bReplied = true;
			oIp.tNotGuessUntil = tNow + m_oLimits.tNotGuess;
		}
		return true;
	}

	// A settled key ping is handed out once. Pending stays in the table.
	KeyPingOutcome TakeKeyPing(const Correlator& oGuid, TimeMs tNow)
	{
		Expire( tNow );
		const auto i = m_pKeyPings.find( oGuid );
		if ( i == m_pKeyPings.end() ) return KeyPingOutcome::Expired;
		const KeyPingOutcome nOutcome = i->second.nOutcome;
		if ( nOutcome != KeyPingOutcome::Pending ) m_pKeyPings.erase( i );
		return nOutcome;
	}

	void CancelKeyPing(const Correlator& oGuid)
	{
		m_pKeyPings.erase( oGuid );
	}

	size_t GetProvenCount() const { return m_pHosts.size() - m_nHints; }
	size_t GetHintCount() const { return m_nHints; }
	size_t GetIpCount() const { return m_pIps.size(); }

	size_t PendingKeyPings(TimeMs tNow)
	{
		Expire( tNow );
		return CountPending();
	}

	// Best first: a usable key, then proven, then hints; newest first within each.
	std::vector< Candidate > Rank(TimeMs tNow)
	{
		Expire( tNow );
		const size_t nPending = CountPending();
		std::vector< Candidate > pRanked;
		pRanked.reserve( m_pHosts.size() );
		for ( const auto& oHost : m_pHosts )
		{
			const HostEntry& oEntry = oHost.second;
			const auto pIp = m_pIps.find( oHost.first.ip );
			const IpState* pState = pIp == m_pIps.end() ? nullptr : &pIp->second;

			Candidate c;
			c.oHost = oHost.first;
			c.bKeyed = oEntry.bHasKey && Elapsed( tNow, oEntry.tKey ) < m_oLimits.tKeyLifetime;
			c.bProven = oEntry.nSource == Source::Proven;
			c.bReplied = pState && pState->bReplied;
			c.oKey = oEntry.oKey;
			c.tSeen = oEntry.tSeen;
			c.nGate = GateFor( pState, c.bKeyed, nPending, tNow );
			pRanked.push_back( c );
		}
		std::sort( pRanked.begin(), pRanked.end(), [](const Candidate& a, const Candidate& b)
		{
			const int nA = a.bKeyed ? 0 : a.bProven ? 1 : 2, nB = b.bKeyed ? 0 : b.bProven ? 1 : 2;
			if ( nA != nB ) return nA < nB;
			if ( a.tSeen != b.tSeen ) return a.tSeen > b.tSeen;
			return a.oHost < b.oHost;
		} );
		return pRanked;
	}

private:
	friend class Phase;

	const Limits& GetLimits() const { return m_oLimits; }

	// Port 0, reserved, multicast, broadcast, loopback, private and link-local addresses
	// never pass, whatever the hook says.
	bool Allows(Endpoint oTo) const
	{
		if ( oTo.port == 0 ) return false;
		const uint32_t nAddress = ToHostOrder( oTo.ip );
		if ( Reserved::IsReservedV4( nAddress ) || Reserved::IsLocalV4( nAddress ) ) return false;
		return m_oHooks.IsAllowed( oTo );
	}

	void Remove(Endpoint oHost)
	{
		const auto i = m_pHosts.find( oHost );
		if ( i != m_pHosts.end() ) Erase( i );
	}

	// False after kGuidDraws draws without a GUID that is new to the table and differs from oAvoid.
	bool DrawGuid(const Correlator& oAvoid, Correlator* pOut)
	{
		for ( int i = 0; i < kGuidDraws; ++i )
		{
			Correlator oGuid = {};
			m_oHooks.NewGuid( &oGuid );
			if ( oGuid != oAvoid && m_pKeyPings.find( oGuid ) == m_pKeyPings.end() )
			{
				*pOut = oGuid;
				return true;
			}
		}
		return false;
	}

	void OnKeyPingSent(const Correlator& oGuid, Endpoint oTo, TimeMs tNow)
	{
		Expire( tNow );
		KeyPingRecord& oPing = m_pKeyPings[ oGuid ];
		oPing = KeyPingRecord();
		oPing.oTo = oTo;
		oPing.tSent = tNow;
		m_pIps[ oTo.ip ].tKeyAllowed = tNow + m_oLimits.tKeyPingGap;
	}

	// Every datagram handed to the network counts toward the rate, refused ones included.
	void OnDatagram(TimeMs tNow)
	{
		Expire( tNow );
		m_pSends.push_back( tNow );
	}

	bool RateSpent(TimeMs tNow)
	{
		Expire( tNow );
		return m_pSends.size() >= m_oLimits.nRate;
	}

	bool HasReplied(uint32_t nIP) const
	{
		const auto i = m_pIps.find( nIP );
		return i != m_pIps.end() && i->second.bReplied;
	}

	// A matched reply proves its host and resets its IP's timeouts. A key in the pong replaces the
	// host's key, and every endpoint it names becomes a hint.
	void OnReply(Endpoint oFrom, const Pong& oPong, TimeMs tNow)
	{
		Expire( tNow );
		IpState& oIp = m_pIps[ oFrom.ip ];
		oIp.nTimeouts = 0;
		oIp.bReplied = true;

		if ( HostEntry* pHost = Promote( oFrom, tNow ) )
		{
			if ( oPong.nVersion ) pHost->nVersion = oPong.nVersion;
			if ( oPong.bHasKey )
			{
				pHost->bHasKey = true;
				pHost->oKey = oPong.oKey;
				pHost->tKey = tNow;
			}
		}
		for ( size_t i = 0; i < oPong.nNamed; ++i )
			AddHint( oPong.pNamed[ i ], tNow );
	}

	void OnTimeout(uint32_t nIP, TimeMs tAt)
	{
		IpState& oIp = m_pIps[ nIP ];
		++oIp.nTimeouts;
		oIp.tLastTimeout = tAt;
	}

	struct IpState
	{
		TimeMs		tKeyAllowed = 0;			// the next key ping is due at this time
		uint32_t	nTimeouts = 0;				// consecutive
		TimeMs		tLastTimeout = 0;
		TimeMs		tNotGuessUntil = 0;
		bool		bReplied = false;			// any matched reply, ever
	};

	struct KeyPingRecord
	{
		Endpoint			oTo = {};
		TimeMs				tSent = 0;
		KeyPingOutcome		nOutcome = KeyPingOutcome::Pending;
		TimeMs				tSettled = 0;
	};

	typedef std::map< Endpoint, HostEntry > HostMap;

	HostMap::iterator FindByIp(uint32_t nIP)
	{
		const auto i = m_pHosts.lower_bound( Endpoint{ nIP, 0 } );
		return i != m_pHosts.end() && i->first.ip == nIP ? i : m_pHosts.end();
	}

	void Erase(HostMap::iterator i)
	{
		if ( i->second.nSource == Source::Hint ) --m_nHints;
		m_pHosts.erase( i );
	}

	size_t CountPending() const
	{
		size_t n = 0;
		for ( const auto& oPing : m_pKeyPings )
			if ( oPing.second.nOutcome == KeyPingOutcome::Pending ) ++n;
		return n;
	}

	// Expires key pings on this table's own clock, so a phase that stops stepping holds no slot.
	void Expire(TimeMs tNow)
	{
		for ( auto i = m_pKeyPings.begin(); i != m_pKeyPings.end(); )
		{
			KeyPingRecord& oPing = i->second;
			if ( oPing.nOutcome == KeyPingOutcome::Pending && Elapsed( tNow, oPing.tSent ) >= m_oLimits.tRpcTimeout )
			{
				oPing.nOutcome = KeyPingOutcome::Expired;
				oPing.tSettled = oPing.tSent + m_oLimits.tRpcTimeout;
				OnTimeout( oPing.oTo.ip, oPing.tSettled );
			}
			if ( oPing.nOutcome != KeyPingOutcome::Pending && Elapsed( tNow, oPing.tSettled ) >= m_oLimits.tSettledKeep )
				i = m_pKeyPings.erase( i );
			else
				++i;
		}

		m_pSends.erase( m_pSends.begin(), std::find_if( m_pSends.begin(), m_pSends.end(),
			[&](TimeMs t) { return Elapsed( tNow, t ) < m_oLimits.tRateWindow; } ) );

		// An IP outlives its endpoints only while its key-ping gap or not-GUESS mark runs.
		for ( auto i = m_pIps.begin(); i != m_pIps.end(); )
		{
			if ( tNow >= i->second.tKeyAllowed && tNow >= i->second.tNotGuessUntil && FindByIp( i->first ) == m_pHosts.end() )
				i = m_pIps.erase( i );
			else
				++i;
		}
	}

	Gate GateFor(const IpState* pIp, bool bKeyed, size_t nPending, TimeMs tNow) const
	{
		if ( pIp )
		{
			if ( tNow < pIp->tNotGuessUntil ) return Gate::Skip;
			const TimeMs tSince = Elapsed( tNow, pIp->tLastTimeout );
			if ( pIp->nTimeouts >= m_oLimits.nSkipTimeouts )
			{
				if ( tSince < m_oLimits.tSkip ) return Gate::Skip;
			}
			else if ( pIp->nTimeouts > 0 && tSince < ( m_oLimits.tBackoff << (std::min)( pIp->nTimeouts, kBackoffShiftMax ) ) )
			{
				return Gate::Wait;
			}
			if ( ! bKeyed && tNow < pIp->tKeyAllowed ) return Gate::Wait;
		}
		if ( ! bKeyed && nPending >= m_oLimits.nKeyPings ) return Gate::Wait;
		return Gate::Ready;
	}

	// Makes room for one entry of the given source. Hints take at most half the table and
	// evict only hints; a proven host evicts the oldest hint, then the least recently seen
	// proven host.
	bool MakeRoom(Source nSource)
	{
		const bool bFull = m_pHosts.size() >= m_nCapacity;
		if ( nSource == Source::Hint ? ( m_nHints < m_nCapacity / 2 && ! bFull ) : ! bFull )
			return true;

		auto pVictim = m_pHosts.end();
		for ( auto i = m_pHosts.begin(); i != m_pHosts.end(); ++i )
		{
			if ( i->second.nSource != Source::Hint ) continue;
			if ( pVictim == m_pHosts.end() || i->second.tSeen < pVictim->second.tSeen ) pVictim = i;
		}
		if ( pVictim == m_pHosts.end() && nSource == Source::Proven )
		{
			for ( auto i = m_pHosts.begin(); i != m_pHosts.end(); ++i )
				if ( pVictim == m_pHosts.end() || i->second.tSeen < pVictim->second.tSeen ) pVictim = i;
		}
		if ( pVictim == m_pHosts.end() ) return false;
		Erase( pVictim );
		return true;
	}

	// The proven entry for oHost, kept with its key when it already is one. Another endpoint on
	// the same IP gives way, and a host that the filter refuses is not stored.
	HostEntry* Promote(Endpoint oHost, TimeMs tNow)
	{
		const auto i = FindByIp( oHost.ip );
		if ( i != m_pHosts.end() && i->first == oHost )
		{
			if ( i->second.nSource == Source::Hint ) --m_nHints;
			i->second.nSource = Source::Proven;
			i->second.tSeen = tNow;
			return &i->second;
		}
		if ( m_nCapacity == 0 || ! Allows( oHost ) ) return nullptr;
		if ( i != m_pHosts.end() ) Erase( i );
		if ( ! MakeRoom( Source::Proven ) ) return nullptr;

		HostEntry& oEntry = m_pHosts[ oHost ];
		oEntry = HostEntry();
		oEntry.nSource = Source::Proven;
		oEntry.tSeen = tNow;
		return &oEntry;
	}

	// A third party names at most one endpoint per IP, never replaces a known one and never
	// refreshes one: only proof does.
	void AddHint(Endpoint oHost, TimeMs tNow)
	{
		if ( FindByIp( oHost.ip ) != m_pHosts.end() ) return;
		if ( oHost.port < kMinHintPort || ! Allows( oHost ) || ! MakeRoom( Source::Hint ) ) return;

		HostEntry& oEntry = m_pHosts[ oHost ];
		oEntry = HostEntry();
		oEntry.tSeen = tNow;
		++m_nHints;
	}

	Hooks							m_oHooks;
	size_t							m_nCapacity;
	Limits							m_oLimits;
	HostMap							m_pHosts;
	size_t							m_nHints = 0;		// the Hint entries of m_pHosts
	std::map< uint32_t, IpState >	m_pIps;
	std::map< Correlator, KeyPingRecord >	m_pKeyPings;
	std::vector< TimeMs >			m_pSends;
};

// For each active GUESS GUID, the IPs a phase queried with the last query time and the hits
// left to spend. It outlives the phase: hits keep arriving after Finished.
class HitBinding
{
public:
	// Keeps only the linger and the hit budget, which no other class reads.
	explicit HitBinding(const Limits& oLimits = Limits())
		: m_tLinger( oLimits.tLinger ), m_nHitBudget( oLimits.nHitBudget )
	{
	}

	// A retry to the same IP refreshes its time and keeps its budget.
	void OnQuery(const Correlator& oGuessGuid, uint32_t nIP, TimeMs tNow)
	{
		IpMap& pIps = m_pGuids[ oGuessGuid ];
		Expire( pIps, tNow );
		const auto i = pIps.find( nIP );
		if ( i != pIps.end() )
			i->second.tQueried = tNow;
		else
			pIps[ nIP ] = Bound{ tNow, m_nHitBudget };
	}

	HitVerdict OnHit(const Correlator& oGuid, uint32_t nFromIP, TimeMs tNow)
	{
		const auto i = m_pGuids.find( oGuid );
		if ( i == m_pGuids.end() ) return HitVerdict::NotGuess;

		Expire( i->second, tNow );
		const auto pIp = i->second.find( nFromIP );
		if ( pIp == i->second.end() || pIp->second.nBudget == 0 ) return HitVerdict::Reject;
		--pIp->second.nBudget;
		return HitVerdict::Accept;
	}

	void Forget(const Correlator& oGuessGuid)
	{
		m_pGuids.erase( oGuessGuid );
	}

private:
	struct Bound
	{
		TimeMs		tQueried;
		uint32_t	nBudget;
	};

	typedef std::map< uint32_t, Bound > IpMap;

	void Expire(IpMap& pIps, TimeMs tNow) const
	{
		for ( auto i = pIps.begin(); i != pIps.end(); )
		{
			if ( Elapsed( tNow, i->second.tQueried ) >= m_tLinger )
				i = pIps.erase( i );
			else
				++i;
		}
	}

	TimeMs								m_tLinger;
	uint32_t							m_nHitBudget;
	std::map< Correlator, IpMap >		m_pGuids;
};

// One search's GUESS run. It picks hosts from the table, keeps its RPCs in flight, and ends
// on one of the EndReason conditions. Every limit but the start delay comes from the table.
class Phase
{
public:
	void Start(TimeMs tStartDelay, const Correlator& oGuessGuid, TimeMs tNow)
	{
		if ( m_nState != PhaseState::Idle ) return;
		m_tStartDelay = tStartDelay;
		m_oGuid = oGuessGuid;
		m_tStart = tNow;
		m_nState = PhaseState::Waiting;
	}

	// At most one action. It records no RPC: the caller sends the action and then calls
	// OnSent or OnSendFailed.
	Action Step(HostTable& oHosts, const StepInput& oIn, TimeMs tNow)
	{
		const Limits& oLimits = oHosts.GetLimits();
		Settle( oHosts, tNow );
		if ( m_nState == PhaseState::Idle || m_nState == PhaseState::Finished ) return Action();

		if ( m_nState == PhaseState::Waiting )
		{
			if ( Elapsed( tNow, m_tStart ) < m_tStartDelay ) return Action();
			m_nState = PhaseState::Running;
		}

		if ( oIn.nResults >= oIn.nResultCap ) return Finish( oHosts, EndReason::ResultCap, true );
		if ( m_nNoReply >= oLimits.nNoReply ) return Finish( oHosts, EndReason::NoReplies, true );
		if ( m_nQueried >= oLimits.nIPs ) return Finish( oHosts, EndReason::HostCap, false );
		if ( Elapsed( tNow, m_tStart + m_tStartDelay ) >= oLimits.tPhase )
			return Finish( oHosts, EndReason::TimeCap, false );

		if ( m_pPending.size() >= oLimits.nAlpha || oHosts.RateSpent( tNow ) ) return Action();
		return Pick( oHosts, oIn, tNow );
	}

	void OnSent(HostTable& oHosts, const Action& oAction, TimeMs tNow)
	{
		if ( oAction.nKind != Action::Kind::KeyPing && oAction.nKind != Action::Kind::Query ) return;
		oHosts.OnDatagram( tNow );

		const uint32_t nIP = oAction.oTo.ip;
		const bool bKeyPing = oAction.nKind == Action::Kind::KeyPing;
		if ( bKeyPing ) oHosts.OnKeyPingSent( oAction.oGuid, oAction.oTo, tNow );

		Rpc oRpc;
		oRpc.nKind = bKeyPing ? RpcKind::KeyPing : RpcKind::Query;
		oRpc.oTo = oAction.oTo;
		oRpc.oGuid = oAction.oGuid;
		oRpc.tSent = tNow;
		oRpc.bUnproven = ! oHosts.HasReplied( nIP );
		m_pPending[ nIP ] = oRpc;

		const bool bFirst = m_pTried.find( nIP ) == m_pTried.end();
		Tried& oTried = m_pTried[ nIP ];
		if ( bFirst ) ++m_pPerNet[ ToHostOrder( nIP ) >> 8 ];
		if ( ! bKeyPing && ++oTried.nQueries == 1 ) ++m_nQueried;
	}

	// The datagram counts toward the rate, nothing else, and this endpoint is not tried again.
	void OnSendFailed(HostTable& oHosts, const Action& oAction, TimeMs tNow)
	{
		if ( oAction.nKind != Action::Kind::KeyPing && oAction.nKind != Action::Kind::Query ) return;
		oHosts.OnDatagram( tNow );
		m_pTried[ oAction.oTo.ip ].bClosed = true;
	}

	// A pong that carries this search's GUESS GUID. It counts only for the pending query to its IP.
	void OnPong(HostTable& oHosts, uint32_t nFromIP, const Pong& oPong, TimeMs tNow)
	{
		const auto i = m_pPending.find( nFromIP );
		if ( i == m_pPending.end() || i->second.nKind != RpcKind::Query
			|| Elapsed( tNow, i->second.tSent ) >= oHosts.GetLimits().tRpcTimeout )
			return;

		const Endpoint oTo = i->second.oTo;
		m_pPending.erase( i );
		m_nNoReply = 0;
		oHosts.OnReply( oTo, oPong, tNow );

		// A reply with a key means the key was bad: the host gets one retry with the new key.
		Tried& oTried = m_pTried[ nFromIP ];
		if ( ! oPong.bHasKey || ++oTried.nBadKeys >= 2 ) oTried.bClosed = true;
	}

	// "Search More" and a search that leaves the list: nothing in flight is counted as a timeout.
	void End(HostTable& oHosts)
	{
		Drop( oHosts );
		m_nState = PhaseState::Finished;
	}

	PhaseState GetState() const { return m_nState; }

	// True while an RPC is in flight. A reply, or the Step that sees its timeout, ends it.
	bool HasPending() const { return ! m_pPending.empty(); }

private:
	enum class RpcKind { KeyPing, Query };

	struct Rpc
	{
		RpcKind		nKind = RpcKind::Query;
		Endpoint	oTo = {};
		Correlator	oGuid = {};					// the key ping's
		TimeMs		tSent = 0;
		bool		bUnproven = false;			// its IP had never replied when it was sent
	};

	struct Tried
	{
		uint32_t	nQueries = 0;
		uint32_t	nBadKeys = 0;
		bool		bClosed = false;			// nothing more goes to this IP in this phase
	};

	// Settles the RPCs in flight: replies free their slot, a timeout counts once.
	void Settle(HostTable& oHosts, TimeMs tNow)
	{
		const TimeMs tRpcTimeout = oHosts.GetLimits().tRpcTimeout;
		for ( auto i = m_pPending.begin(); i != m_pPending.end(); )
		{
			const Rpc& oRpc = i->second;
			const uint32_t nIP = i->first;
			if ( oRpc.nKind == RpcKind::KeyPing )
			{
				const KeyPingOutcome nOutcome = oHosts.TakeKeyPing( oRpc.oGuid, tNow );
				if ( nOutcome == KeyPingOutcome::Pending ) { ++i; continue; }
				if ( nOutcome == KeyPingOutcome::Expired ) ++m_nNoReply; else m_nNoReply = 0;
				if ( nOutcome != KeyPingOutcome::Keyed ) m_pTried[ nIP ].bClosed = true;
			}
			else if ( Elapsed( tNow, oRpc.tSent ) >= tRpcTimeout )
			{
				oHosts.OnTimeout( nIP, oRpc.tSent + tRpcTimeout );
				++m_nNoReply;
				m_pTried[ nIP ].bClosed = true;
			}
			else
			{
				++i;
				continue;
			}
			i = m_pPending.erase( i );
		}
	}

	void Drop(HostTable& oHosts)
	{
		for ( const auto& oPending : m_pPending )
			if ( oPending.second.nKind == RpcKind::KeyPing ) oHosts.CancelKeyPing( oPending.second.oGuid );
		m_pPending.clear();
	}

	// bDrop: ResultCap and NoReplies drop what is in flight. HostCap and TimeCap let it drain.
	Action Finish(HostTable& oHosts, EndReason nReason, bool bDrop)
	{
		m_nState = PhaseState::Finished;
		if ( bDrop ) Drop( oHosts );
		Action oAction;
		oAction.nKind = Action::Kind::Finished;
		oAction.nReason = nReason;
		return oAction;
	}

	static bool IsListed(const StepInput& oIn, uint32_t nIP)
	{
		for ( size_t i = 0; i < oIn.nSkipIPs; ++i )
			if ( oIn.pSkipIPs[ i ] == nIP ) return true;
		return false;
	}

	Action Pick(HostTable& oHosts, const StepInput& oIn, TimeMs tNow)
	{
		const Limits& oLimits = oHosts.GetLimits();
		const std::vector< Candidate > pRanked = oHosts.Rank( tNow );
		const size_t nUnproven = static_cast< size_t >( std::count_if( m_pPending.begin(), m_pPending.end(),
			[](const std::pair< const uint32_t, Rpc >& p) { return p.second.bUnproven; } ) );

		bool bWaiting = false;
		for ( const Candidate& c : pRanked )
		{
			const uint32_t nIP = c.oHost.ip;
			if ( c.nGate == Gate::Skip || IsListed( oIn, nIP ) || m_pPending.count( nIP ) ) continue;

			const auto pTried = m_pTried.find( nIP );
			if ( pTried != m_pTried.end() && pTried->second.bClosed ) continue;
			if ( pTried == m_pTried.end() )
			{
				const auto pNet = m_pPerNet.find( ToHostOrder( nIP ) >> 8 );
				if ( pNet != m_pPerNet.end() && pNet->second >= oLimits.nPerNet ) continue;
			}
			if ( c.nGate == Gate::Wait || ( ! c.bReplied && nUnproven >= oLimits.nAlphaUnproven ) )
			{
				bWaiting = true;
				continue;
			}

			Action oAction;
			oAction.oTo = c.oHost;
			if ( c.bKeyed )
			{
				oAction.nKind = Action::Kind::Query;
				oAction.oKey = c.oKey;
			}
			else
			{
				// The GUID comes before the destination hook: a failed draw costs no hook call.
				if ( ! oHosts.DrawGuid( m_oGuid, &oAction.oGuid ) ) return Action();
				oAction.nKind = Action::Kind::KeyPing;
			}

			if ( ! oHosts.Allows( c.oHost ) )
			{
				oHosts.Remove( c.oHost );
				continue;
			}
			return oAction;
		}

		if ( bWaiting || ! m_pPending.empty() ) return Action();
		return Finish( oHosts, EndReason::NoHosts, true );
	}

	PhaseState						m_nState = PhaseState::Idle;
	Correlator						m_oGuid = {};
	TimeMs							m_tStart = 0;
	TimeMs							m_tStartDelay = 0;
	std::map< uint32_t, Tried >		m_pTried;			// IP to what this phase did with it
	std::map< uint32_t, Rpc >		m_pPending;			// IP to its one RPC in flight
	std::map< uint32_t, uint32_t >	m_pPerNet;			// /24 to IPs tried
	uint32_t						m_nQueried = 0;
	uint32_t						m_nNoReply = 0;			// consecutive timeouts
};

}	// namespace G1Guess
