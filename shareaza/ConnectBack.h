//
// ConnectBack.h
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

// Gnutella's TCP Connect Back (BEAR/7) and UDP Connect Back (GTKG/7): the message formats, the
// reading of a Messages Supported list, the pending UDP requests, the spacing of asks and the
// limits on answers. Header-only and free of MFC, so tests/connect-back/ can build it with any
// compiler. docs/design/2026-12-19-g1-connect-back-design.md gives the decisions. Whether an
// answering ping counts is Reachability::AcceptRelayedPong. Times are seconds on a clock that
// may wrap.
//
// A vendor message body is the vendor code (4 ASCII bytes), the selector and the version (each
// 16-bit little-endian), then the payload.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace ConnectBack
{

const uint16_t	kSelector		= 7;
const size_t	kGuidSize		= 16;
const uint32_t	kPendingLife	= 60;	// seconds a UDP request stays pending
const size_t	kPendingMax		= 8;	// UDP requests pending at once
const uint32_t	kAskSpacing		= 300;	// seconds between two asks of one kind on one connection
const uint32_t	kAnswerSpacing	= 240;	// seconds between two answers of one kind on one connection
const uint32_t	kUdpAnswerWindow = 30;	// seconds
const uint32_t	kUdpAnswersMax	= 16;	// UDP answers in a window

enum Kind { kNone, kTcp, kUdp };

inline uint16_t ReadLe16(const uint8_t* p)
{
	return uint16_t( p[ 0 ] | ( p[ 1 ] << 8 ) );
}

inline void AppendLe16(std::vector< uint8_t >& o, uint16_t n)
{
	o.push_back( uint8_t( n & 0xFF ) );
	o.push_back( uint8_t( n >> 8 ) );
}

// The body of a request the client sends: BEAR/7 version 1 for TCP, GTKG/7 version 1 for UDP
// with the GUID after the port.
inline std::vector< uint8_t > RequestBody(Kind nKind, uint16_t nPort, const uint8_t* pGuid)
{
	std::vector< uint8_t > oBody;
	if ( nKind == kNone )
		return oBody;
	const char* pszVendor = ( nKind == kTcp ) ? "BEAR" : "GTKG";
	oBody.insert( oBody.end(), pszVendor, pszVendor + 4 );
	AppendLe16( oBody, kSelector );
	AppendLe16( oBody, 1 );
	AppendLe16( oBody, nPort );
	if ( nKind == kUdp )
		oBody.insert( oBody.end(), pGuid, pGuid + kGuidSize );
	return oBody;
}

// The answer to a UDP request: a Gnutella ping with the GUID as message ID, TTL 1, hops 0 and no
// payload.
inline std::vector< uint8_t > AnswerPing(const uint8_t* pGuid)
{
	std::vector< uint8_t > oPing( pGuid, pGuid + kGuidSize );
	oPing.push_back( 0x00 );		// type: ping
	oPing.push_back( 1 );			// TTL
	oPing.push_back( 0 );			// hops
	oPing.insert( oPing.end(), 4, 0 );	// payload length
	return oPing;
}

// A request read from a neighbour: what to answer, on which port, and for UDP with which GUID.
struct Request
{
	Kind		nKind;
	uint16_t	nPort;
	uint8_t		pGuid[ kGuidSize ];
};

// Reads a vendor message body that came over a Gnutella connection with the given hops and
// message ID. Returns kNone unless it is a request to answer.
inline Request ReadRequest(const uint8_t* pBody, size_t nBody, uint8_t nHops, const uint8_t* pMessageId)
{
	Request oRequest = {};
	if ( nHops != 0 || nBody < 8 + 2 || ReadLe16( pBody + 4 ) != kSelector )
		return oRequest;
	const uint16_t nVersion = ReadLe16( pBody + 6 );
	const uint8_t* pPayload = pBody + 8;
	const size_t nPayload = nBody - 8;
	const uint16_t nPort = ReadLe16( pPayload );
	if ( nPort == 0 )
		return oRequest;

	if ( std::memcmp( pBody, "BEAR", 4 ) == 0 && nVersion == 1 )
	{
		oRequest.nKind = kTcp;
	}
	else if ( std::memcmp( pBody, "GTKG", 4 ) == 0 && nVersion == 1 && nPayload >= 2 + kGuidSize )
	{
		oRequest.nKind = kUdp;
		std::memcpy( oRequest.pGuid, pPayload + 2, kGuidSize );
	}
	else if ( std::memcmp( pBody, "GTKG", 4 ) == 0 && nVersion == 2 )
	{
		oRequest.nKind = kUdp;
		std::memcpy( oRequest.pGuid, pMessageId, kGuidSize );
	}
	oRequest.nPort = nPort;
	return oRequest;
}

// A neighbour's Messages Supported list: the payload after the vendor message header.
class Supported
{
public:
	// False, and an empty list, when the payload is not a whole list.
	bool Read(const uint8_t* pPayload, size_t nPayload)
	{
		m_pItems.clear();
		if ( nPayload < 2 )
			return false;
		const size_t nCount = ReadLe16( pPayload );
		if ( nCount * kItemSize > nPayload - 2 )
			return false;
		m_pItems.assign( pPayload + 2, pPayload + 2 + nCount * kItemSize );
		return true;
	}

	// The version listed for the vendor code (4 ASCII bytes) and selector; 0 when not listed.
	uint16_t Version(const char* pszVendor, uint16_t nSelector) const
	{
		for ( size_t i = 0; i + kItemSize <= m_pItems.size(); i += kItemSize )
		{
			const uint8_t* pItem = &m_pItems[ i ];
			if ( std::memcmp( pItem, pszVendor, 4 ) == 0 && ReadLe16( pItem + 4 ) == nSelector )
				return ReadLe16( pItem + 6 );
		}
		return 0;
	}

private:
	static const size_t		kItemSize = 8;	// vendor code, selector, version
	std::vector< uint8_t >	m_pItems;
};

// Whether to ask a neighbour of this address for this kind of test: only one outside, and for UDP
// only one the client sent no datagram to recently.
inline bool AskNeighbour(Kind nKind, bool bOutside, bool bContacted)
{
	return bOutside && ( nKind == kTcp || ( nKind == kUdp && ! bContacted ) );
}

// The Messages Supported list the client sends: the payload after the vendor message header, a
// 16-bit little-endian count and then the 8-byte items. The IPv4 list also holds the two connect
// back items.
inline std::vector< uint8_t > SupportedList(bool bIPv6)
{
	struct Item { const char* pszVendor; uint16_t nSelector; uint16_t nVersion; };
	static const Item pCommon[] = {
		{ "BEAR", 0x0004, 1 }, { "BEAR", 0x000B, 1 }, { "BEAR", 0x000C, 1 },
		{ "RAZA", 0x0001, 1 }, { "RAZA", 0x0002, 1 }, { "RAZA", 0x0003, 1 } };
	static const Item pConnectBack[] = {
		{ "BEAR", kSelector, 1 }, { "GTKG", kSelector, 2 } };

	std::vector< Item > oItems( pCommon, pCommon + sizeof( pCommon ) / sizeof( pCommon[ 0 ] ) );
	if ( ! bIPv6 )
		oItems.insert( oItems.end(), pConnectBack, pConnectBack + sizeof( pConnectBack ) / sizeof( pConnectBack[ 0 ] ) );

	std::vector< uint8_t > oList;
	AppendLe16( oList, uint16_t( oItems.size() ) );
	for ( size_t i = 0; i < oItems.size(); ++i )
	{
		oList.insert( oList.end(), oItems[ i ].pszVendor, oItems[ i ].pszVendor + 4 );
		AppendLe16( oList, oItems[ i ].nSelector );
		AppendLe16( oList, oItems[ i ].nVersion );
	}
	return oList;
}

// What to ask a neighbour for.
struct Ask
{
	bool	bTcp;
	bool	bUdp;
};

// Which kinds of test to look at now: each when its spacing is due, the client has a port and the
// means (listening for TCP, a valid UDP socket for UDP), and the neighbour lists the vendor
// message.
inline Ask AskKinds(bool bTcpDue, bool bUdpDue, uint16_t nPort, bool bListening, bool bUdpValid,
	uint16_t nBearVersion, uint16_t nGtkgVersion)
{
	Ask oAsk;
	oAsk.bTcp = bTcpDue && nPort != 0 && bListening && nBearVersion != 0;
	oAsk.bUdp = bUdpDue && nPort != 0 && bUdpValid && nGtkgVersion != 0;
	return oAsk;
}

// The UDP requests waiting for an answer, at most one per connection.
class Pending
{
public:
	// A request sent on a connection; it replaces that connection's earlier one.
	void Add(uint64_t nConnection, const uint8_t* pGuid, uint32_t tNow)
	{
		Remove( nConnection );
		if ( m_pItems.size() >= kPendingMax )
			m_pItems.erase( m_pItems.begin() );		// the oldest, as items are added in order
		Item oItem;
		oItem.nConnection = nConnection;
		std::memcpy( oItem.pGuid, pGuid, kGuidSize );
		oItem.tSent = tNow;
		m_pItems.push_back( oItem );
	}

	// The request of a connection was not sent after all.
	void Remove(uint64_t nConnection)
	{
		for ( size_t i = 0; i < m_pItems.size(); ++i )
		{
			if ( m_pItems[ i ].nConnection == nConnection )
			{
				m_pItems.erase( m_pItems.begin() + i );
				return;
			}
		}
	}

	// Whether a ping with this message ID answers a pending request. It stays pending.
	bool Match(const uint8_t* pGuid, uint32_t tNow) const
	{
		for ( size_t i = 0; i < m_pItems.size(); ++i )
		{
			if ( uint32_t( tNow - m_pItems[ i ].tSent ) <= kPendingLife &&
				 std::memcmp( m_pItems[ i ].pGuid, pGuid, kGuidSize ) == 0 )
				return true;
		}
		return false;
	}

	void Clear()
	{
		m_pItems.clear();
	}

private:
	struct Item
	{
		uint64_t	nConnection;
		uint8_t		pGuid[ kGuidSize ];
		uint32_t	tSent;
	};
	std::vector< Item >	m_pItems;
};

// The time between two events of one kind on one connection: asks, or answers.
class Spacing
{
public:
	explicit Spacing(uint32_t nSeconds) : m_nSeconds( nSeconds ), m_bLast( false ), m_tLast( 0 ) {}

	// Whether an event may happen now.
	bool Due(uint32_t tNow) const
	{
		return ! m_bLast || uint32_t( tNow - m_tLast ) >= m_nSeconds;
	}

	// An event happened now.
	void Mark(uint32_t tNow)
	{
		m_bLast = true;
		m_tLast = tNow;
	}

	// Due, and if so Mark: a refused event is not counted.
	bool Admit(uint32_t tNow)
	{
		if ( ! Due( tNow ) )
			return false;
		Mark( tNow );
		return true;
	}

private:
	uint32_t	m_nSeconds;
	bool		m_bLast;
	uint32_t	m_tLast;
};

// UDP answers in all: at most kUdpAnswersMax in each window of kUdpAnswerWindow seconds. A window
// starts with the first answer after the last window ended, so two windows can hold up to twice
// kUdpAnswersMax answers within kUdpAnswerWindow seconds.
class UdpAnswers
{
public:
	UdpAnswers() : m_bWindow( false ), m_tWindow( 0 ), m_nAnswers( 0 ) {}

	bool Admit(uint32_t tNow)
	{
		if ( ! m_bWindow || uint32_t( tNow - m_tWindow ) >= kUdpAnswerWindow )
		{
			m_bWindow = true;
			m_tWindow = tNow;
			m_nAnswers = 0;
		}
		if ( m_nAnswers >= kUdpAnswersMax )
			return false;
		++m_nAnswers;
		return true;
	}

private:
	bool		m_bWindow;
	uint32_t	m_tWindow;		// when the current window started
	uint32_t	m_nAnswers;		// answers in the current window
};

} // namespace ConnectBack
