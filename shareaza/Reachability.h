//
// Reachability.h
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

// Whether the client's ports can be reached from outside: which hosts are outside, the table of
// hosts the client sent datagrams to, the proof of reachability and its expiry, the rounds of
// relayed pings that renew it, and what CNetwork::IsFirewalled reports on Auto. Header-only and
// free of MFC, so tests/reachability/ can build it with any compiler.
// docs/design/2026-12-19-reachability-proof-design.md gives the decisions.
// Times are seconds on a clock that may wrap; each state keeps a flag for "never".

#pragma once

#include "G1UdpIntake.h"

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

enum // What CNetwork::IsFirewalled is asked about
{
	CHECK_BOTH, CHECK_TCP, CHECK_UDP, CHECK_IP, CHECK_TCP6, CHECK_UDP6, CHECK_IP6
};

namespace Reachability
{

const uint32_t	kPingWindow		= 60;		// seconds a relayed ping waits for its pongs
const uint32_t	kProofValid		= 30 * 60;	// seconds a proof lasts
const uint32_t	kRenewAge		= 20 * 60;	// proof age from which it is renewed
const uint32_t	kRoundPeriod	= 30 * 60;	// seconds between rounds of relayed pings without proof
const unsigned	kRoundPings		= 3;		// relayed pings per hub connection in a round without proof
const unsigned	kRenewPings		= 1;		// relayed pings per hub connection to renew a proof
const uint32_t	kGeneration		= 10 * 60;	// seconds a generation of the contacted table lasts
const size_t	kTableBits		= size_t( 1 ) << 20;	// bits in a generation
const unsigned	kTableHashes	= 4;		// bits set for each address

// An IPv4 address, in host byte order, is outside when it is globally routable unicast (the IANA
// IPv4 Special-Purpose Address Registry), is not one of the client's own addresses and is not in
// the subnet of any of them.
inline bool IsOutsideV4(uint32_t nAddress, const G1UdpIntake::OwnAddress* pOwn, size_t nOwn)
{
	static const struct { uint32_t nNet, nMask; } pNotGlobal[] = {
		{ 0x00000000u, 0xFF000000u },	// 0.0.0.0/8, this network
		{ 0x0A000000u, 0xFF000000u },	// 10.0.0.0/8, private
		{ 0x64400000u, 0xFFC00000u },	// 100.64.0.0/10, shared address space
		{ 0x7F000000u, 0xFF000000u },	// 127.0.0.0/8, loopback
		{ 0xA9FE0000u, 0xFFFF0000u },	// 169.254.0.0/16, link-local
		{ 0xAC100000u, 0xFFF00000u },	// 172.16.0.0/12, private
		{ 0xC0000000u, 0xFFFFFF00u },	// 192.0.0.0/24, IETF protocol assignments
		{ 0xC0000200u, 0xFFFFFF00u },	// 192.0.2.0/24, documentation
		{ 0xC0586300u, 0xFFFFFF00u },	// 192.88.99.0/24, 6to4 relay anycast
		{ 0xC0A80000u, 0xFFFF0000u },	// 192.168.0.0/16, private
		{ 0xC6120000u, 0xFFFE0000u },	// 198.18.0.0/15, benchmarking
		{ 0xC6336400u, 0xFFFFFF00u },	// 198.51.100.0/24, documentation
		{ 0xCB007100u, 0xFFFFFF00u },	// 203.0.113.0/24, documentation
		{ 0xE0000000u, 0xE0000000u },	// 224.0.0.0/3: multicast, reserved, limited broadcast
	};
	for ( size_t i = 0; i < sizeof( pNotGlobal ) / sizeof( pNotGlobal[ 0 ] ); ++i )
	{
		if ( ( nAddress & pNotGlobal[ i ].nMask ) == pNotGlobal[ i ].nNet )
			return false;
	}
	for ( size_t i = 0; i < nOwn; ++i )
	{
		if ( nAddress == pOwn[ i ].nAddress ||
			( pOwn[ i ].nMask && ( nAddress & pOwn[ i ].nMask ) == ( pOwn[ i ].nAddress & pOwn[ i ].nMask ) ) )
			return false;
	}
	return true;
}

// An IPv6 address is outside when it is in 2000::/3 and globally reachable (the IANA IPv6
// Special-Purpose Address Registry), and is not in the /64 of any of the client's own addresses.
inline bool IsOutsideV6(const uint8_t* pAddress, const uint8_t (*pOwn)[ 16 ], size_t nOwn)
{
	const uint8_t* a = pAddress;
	if ( ( a[ 0 ] & 0xE0 ) != 0x20 )
		return false;	// outside 2000::/3, global unicast
	if ( a[ 0 ] == 0x20 && a[ 1 ] == 0x01 && ( a[ 2 ] & 0xFE ) == 0x00 )
		return false;	// 2001::/23, IETF protocol assignments
	if ( a[ 0 ] == 0x20 && a[ 1 ] == 0x01 && a[ 2 ] == 0x0D && a[ 3 ] == 0xB8 )
		return false;	// 2001:db8::/32, documentation
	if ( a[ 0 ] == 0x20 && a[ 1 ] == 0x02 )
		return false;	// 2002::/16, 6to4
	if ( a[ 0 ] == 0x3F && a[ 1 ] == 0xFF && ( a[ 2 ] & 0xF0 ) == 0x00 )
		return false;	// 3fff::/20, documentation
	for ( size_t i = 0; i < nOwn; ++i )
	{
		if ( std::memcmp( a, pOwn[ i ], 8 ) == 0 )
			return false;	// in the /64 of an own address
	}
	return true;
}

// The hosts the client sent datagrams to: two generations of kTableBits bits. An address added
// stays for one to two generations. A hash collision can only make an address look contacted.
class ContactedTable
{
public:
	ContactedTable()
		: m_pCurrent( kTableBits / 64 )
		, m_pPrevious( kTableBits / 64 )
		, m_bStarted( false )
		, m_tGeneration( 0 )
	{
	}

	// pAddress holds 4 bytes for IPv4 and 16 for IPv6, in network byte order.
	void Add(bool bIPv6, const uint8_t* pAddress, uint32_t tNow)
	{
		Roll( tNow );
		Set( m_pCurrent, bIPv6, pAddress );
	}

	// Adds the address again when it is in the table, so that it stays while it sends.
	void Refresh(bool bIPv6, const uint8_t* pAddress, uint32_t tNow)
	{
		if ( Contains( bIPv6, pAddress, tNow ) )
			Set( m_pCurrent, bIPv6, pAddress );
	}

	bool Contains(bool bIPv6, const uint8_t* pAddress, uint32_t tNow)
	{
		Roll( tNow );
		return Test( m_pCurrent, bIPv6, pAddress ) || Test( m_pPrevious, bIPv6, pAddress );
	}

	void Clear()
	{
		Zero( m_pCurrent );
		Zero( m_pPrevious );
		m_bStarted = false;
	}

private:
	typedef std::vector< uint64_t > Bits;

	Bits		m_pCurrent;
	Bits		m_pPrevious;
	bool		m_bStarted;
	uint32_t	m_tGeneration;	// start of the current generation

	static void Zero(Bits& pBits)
	{
		std::memset( &pBits[ 0 ], 0, pBits.size() * sizeof( uint64_t ) );
	}

	// A new generation every kGeneration seconds; after a longer pause, an empty table.
	void Roll(uint32_t tNow)
	{
		if ( ! m_bStarted )
		{
			m_bStarted = true;
			m_tGeneration = tNow;
			return;
		}
		const uint32_t nAge = tNow - m_tGeneration;
		if ( nAge < kGeneration || int32_t( nAge ) < 0 )		// a clock read late changes nothing
			return;
		if ( nAge < 2 * kGeneration )
		{
			m_pPrevious.swap( m_pCurrent );
			Zero( m_pCurrent );
			m_tGeneration += kGeneration;
		}
		else
		{
			Zero( m_pCurrent );
			Zero( m_pPrevious );
			m_tGeneration = tNow;
		}
	}

	// Two 64-bit hashes of the family and the address: FNV-1a, then two SplitMix64 finalisers.
	static void Hash(bool bIPv6, const uint8_t* pAddress, uint64_t& nHash1, uint64_t& nHash2)
	{
		uint64_t h = 0xCBF29CE484222325ull;
		h = ( h ^ ( bIPv6 ? 6u : 4u ) ) * 0x100000001B3ull;
		for ( size_t i = 0; i < ( bIPv6 ? 16u : 4u ); ++i )
			h = ( h ^ pAddress[ i ] ) * 0x100000001B3ull;
		nHash1 = Mix( h + 0x9E3779B97F4A7C15ull );
		nHash2 = Mix( h + 2 * 0x9E3779B97F4A7C15ull ) | 1;
	}

	static uint64_t Mix(uint64_t z)
	{
		z = ( z ^ ( z >> 30 ) ) * 0xBF58476D1CE4E5B9ull;
		z = ( z ^ ( z >> 27 ) ) * 0x94D049BB133111EBull;
		return z ^ ( z >> 31 );
	}

	static void Set(Bits& pBits, bool bIPv6, const uint8_t* pAddress)
	{
		uint64_t nHash1, nHash2;
		Hash( bIPv6, pAddress, nHash1, nHash2 );
		for ( unsigned i = 0; i < kTableHashes; ++i )
		{
			const size_t nBit = size_t( ( nHash1 + i * nHash2 ) % kTableBits );
			pBits[ nBit / 64 ] |= uint64_t( 1 ) << ( nBit % 64 );
		}
	}

	static bool Test(const Bits& pBits, bool bIPv6, const uint8_t* pAddress)
	{
		uint64_t nHash1, nHash2;
		Hash( bIPv6, pAddress, nHash1, nHash2 );
		for ( unsigned i = 0; i < kTableHashes; ++i )
		{
			const size_t nBit = size_t( ( nHash1 + i * nHash2 ) % kTableBits );
			if ( ! ( pBits[ nBit / 64 ] & ( uint64_t( 1 ) << ( nBit % 64 ) ) ) )
				return false;
		}
		return true;
	}
};

// The proof that a transport can be reached from outside, for one address family.
class Proof
{
public:
	Proof() : m_bProof( false ), m_tProof( 0 ) {}

	void Record(uint32_t tNow) { m_bProof = true; m_tProof = tNow; }
	bool Valid(uint32_t tNow) const { return m_bProof && uint32_t( tNow - m_tProof ) < kProofValid; }
	// Seconds since the last proof; meaningful only while Valid().
	uint32_t Age(uint32_t tNow) const { return tNow - m_tProof; }
	void Clear() { m_bProof = false; }

private:
	bool		m_bProof;
	uint32_t	m_tProof;
};

// The last relayed ping the client sent, for one address family.
class PingSent
{
public:
	PingSent() : m_bSent( false ), m_tSent( 0 ) {}

	void Record(uint32_t tNow) { m_bSent = true; m_tSent = tNow; }
	// Whether pongs to it are still expected at tNow.
	bool Pending(uint32_t tNow) const { return m_bSent && uint32_t( tNow - m_tSent ) <= kPingWindow; }
	void Clear() { m_bSent = false; }

private:
	bool		m_bSent;
	uint32_t	m_tSent;
};

// A relayed pong proves UDP when it answers a pending relayed ping and comes from an outside host
// the client has not sent datagrams to.
inline bool AcceptRelayedPong(bool bPending, bool bOutside, bool bContacted)
{
	return bPending && bOutside && ! bContacted;
}

// The relayed pings sent on one hub connection: kRoundPings in a round without proof, one round
// every kRoundPeriod; kRenewPings once the proof is kRenewAge old.
class RelayRound
{
public:
	RelayRound() : m_bRound( false ), m_bRenewal( false ), m_tRound( 0 ), m_nSent( 0 ) {}

	// Whether to send a relayed ping now; counts it when so. The caller keeps the spacing between
	// pings.
	bool Take(uint32_t tNow, const Proof& oProof)
	{
		const bool bProof = oProof.Valid( tNow );
		if ( bProof && oProof.Age( tNow ) < kRenewAge )
			return false;	// a young proof needs no ping

		// A new round when there was none, when the last is kRoundPeriod old, to renew a proof
		// when the last started no later than that proof, and, without proof, when the last
		// round was a renewal round.
		if ( ! m_bRound || uint32_t( tNow - m_tRound ) >= kRoundPeriod ||
			( bProof && uint32_t( tNow - m_tRound ) >= oProof.Age( tNow ) ) ||
			( ! bProof && m_bRenewal ) )
		{
			m_bRound = true;
			m_bRenewal = bProof;
			m_tRound = tNow;
			m_nSent = 0;
		}

		if ( m_nSent >= ( bProof ? kRenewPings : kRoundPings ) )
			return false;
		++m_nSent;
		return true;
	}

private:
	bool		m_bRound;
	bool		m_bRenewal;	// the round started with a valid proof
	uint32_t	m_tRound;
	unsigned	m_nSent;
};

// The ping the client sends when a connection to a Gnutella2 neighbour starts carries the /UDP
// child, the client's address in the neighbour's family, while the client listens in that family
// (bIPv6: the neighbour is an IPv6 host). It is then a relayed ping, unless the neighbour is a leaf.
// It is sent on every connection, whatever the round, so it adds no ping and RelayRound does not
// count it.
struct StartupPing
{
	bool bAddress;	// carries the /UDP child
	bool bRelayed;	// is a relayed ping
};

inline StartupPing PlanStartupPing(bool bIPv6, bool bListening, bool bListeningIPv6, bool bLeaf)
{
	StartupPing oPing;
	oPing.bAddress = bIPv6 ? bListeningIPv6 : bListening;
	oPing.bRelayed = oPing.bAddress && ! bLeaf;
	return oPing;
}

// On Auto, whether CNetwork::IsFirewalled reports nCheck as firewalled. Each flag says that a
// transport is open: its proof is valid and its socket is up.
inline bool FirewalledOnAuto(int nCheck, bool bTCP, bool bUDP, bool bTCP6, bool bUDP6)
{
	switch ( nCheck )
	{
	case CHECK_BOTH:
		return ! ( bTCP && bUDP );	// IPv4 TCP and UDP
	case CHECK_TCP:
		return ! bTCP;
	case CHECK_UDP:
		return ! bUDP;
	case CHECK_TCP6:
		return ! bTCP6;
	case CHECK_UDP6:
		return ! bUDP6;
	default:
		return true;
	}
}

} // namespace Reachability
