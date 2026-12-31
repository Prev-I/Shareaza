//
// G2UdpIntake.h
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

// Which G2 hub lists, query hits and query acknowledgements the client takes in by datagram, how
// often it answers hub-list and discovery requests, and which cached hubs a hub list it sends
// names. Header-only and free of MFC, so tests/g2-udp-intake/ can build it with any compiler. The
// caller passes in what it knows about the datagram or the hub.

#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <set>

namespace G2UdpIntake
{

const uint32_t	kAnswerWindow		= 60;	// seconds a request of this client waits for its answer
const size_t	kHubsMax			= 100;	// hubs read from one hub list that came by datagram
const uint32_t	kLimitWindow		= 60;	// seconds over which answers to requests are counted
const unsigned	kAnswersPerSource	= 4;	// answers to one address in a window
const unsigned	kAnswersTotal		= 32;	// answers to all addresses in a window
const size_t	kBroadcastSources	= 8;	// hosts whose answer to one broadcast is taken

// Whether a request this client sent at tRequest (0: never) was at most nWindow seconds before
// tNow. Times are seconds on a clock that may wrap.
inline bool Answers(uint32_t tNow, uint32_t tRequest, uint32_t nWindow)
{
	return tRequest != 0 && uint32_t( tNow - tRequest ) <= nWindow;
}

// Whether a hub-list request sent at tRequest is answered by a list that comes at tNow: within
// nWindow seconds, and the first list for that request. tAnswered is the tRequest of the last
// request a list was taken for, 0 if none.
inline bool AnswersRequest(uint32_t tNow, uint32_t tRequest, uint32_t tAnswered, uint32_t nWindow)
{
	return tAnswered != tRequest && Answers( tNow, tRequest, nWindow );
}

// How a hub list that came by datagram is handled: taken as the answer to a hub-list request this
// client sent to that address and port (Request), taken as an answer to this client's broadcast
// discovery (Broadcast), or dropped unread (Reject).
enum class HubListVerdict { Reject, Request, Broadcast };

// Which of the two a hub list is. A request comes first: a list that answers one is taken as that,
// whether or not a broadcast is also waiting. A list answers the broadcast only when it comes from
// the local network (bFromLan) and a broadcast is waiting (bAnswersBroadcast).
inline HubListVerdict ClassifyHubList(bool bAnswersRequest, bool bAnswersBroadcast, bool bFromLan)
{
	if ( bAnswersRequest )
		return HubListVerdict::Request;
	return bFromLan && bAnswersBroadcast ? HubListVerdict::Broadcast : HubListVerdict::Reject;
}

// Whether the hub that follows nRead others in a hub list that came by datagram is read.
// CSearchManager::OnQueryAck takes as many hosts from one query acknowledgement.
inline bool TakeHub(size_t nRead)
{
	return nRead < kHubsMax;
}

// Whether a hub list this client sends names a hub of its host cache: only one of the receiver's
// address family (bSameFamily), that the client may tell others about (bQuotable,
// CHostCacheHost::CanQuote) and whose address suits the receiver (bSuitsReceiver).
inline bool NameCachedHub(bool bSameFamily, bool bQuotable, bool bSuitsReceiver)
{
	return bSameFamily && bQuotable && bSuitsReceiver;
}

// Which query hits that came by datagram the client reads.

const size_t	kGuidSize			= 16;	// bytes of a search GUID

// The search GUID a /QH2 payload of nLength bytes ends with, after its hop count: a pointer to
// its first byte, or 0 when the payload cannot hold both.
inline const uint8_t* HitTrailer(const uint8_t* pPayload, size_t nLength)
{
	return nLength > kGuidSize ? pPayload + nLength - kGuidSize : nullptr;
}

enum class HitVerdict { Own, Forwarded, Busy, Drop };

// How a query hit that came by datagram is handled: read for a search of this client, read and
// passed on for a query this client forwarded for one of its leaves, or dropped unread. When it
// is for neither but the client's search list could not be read in time (bSearchesBusy), it may
// be for a search of this client: it is dropped unread too, as Busy, and counted apart.
inline HitVerdict ClassifyUdpHit(bool bOwnSearch, bool bSearchesBusy, bool bForwardedForLeaf)
{
	if ( bOwnSearch )
		return HitVerdict::Own;
	if ( bForwardedForLeaf )
		return HitVerdict::Forwarded;
	return bSearchesBusy ? HitVerdict::Busy : HitVerdict::Drop;
}

// Whether the search GUID read from a /QH2 payload's children is the one it ends with. Both
// point to kGuidSize bytes.
inline bool SameSearch(const uint8_t* pTrailer, const uint8_t* pParsed)
{
	return std::memcmp( pTrailer, pParsed, kGuidSize ) == 0;
}

// Which query acknowledgements that came by datagram the client reads.

enum class AckVerdict { Own, Relay, Drop };

// How a query acknowledgement that came by datagram is handled: read when it answers a search of
// this client (bOwnSearch) and its sender has a query or a query key request of this client
// waiting for an answer, passed on unread to the leaf whose query it answers, or dropped.
inline AckVerdict AcceptQueryAck(bool bAckPending, bool bOwnSearch, bool bForwardedForLeaf)
{
	if ( bAckPending && bOwnSearch )
		return AckVerdict::Own;
	return bForwardedForLeaf ? AckVerdict::Relay : AckVerdict::Drop;
}

// The hosts whose answer to one broadcast discovery was taken: one list from each, from at most
// kBroadcastSources hosts.
class BroadcastAnswers
{
public:
	BroadcastAnswers() : m_tBroadcast( 0 ) {}

	// Whether to take the list nAddress sent in answer to the broadcast sent at tBroadcast.
	bool Take(uint32_t tBroadcast, uint32_t nAddress)
	{
		if ( tBroadcast != m_tBroadcast )
		{
			m_pSources.clear();
			m_tBroadcast = tBroadcast;
		}
		if ( m_pSources.size() >= kBroadcastSources )
			return false;
		return m_pSources.insert( nAddress ).second;
	}

private:
	uint32_t				m_tBroadcast;
	std::set< uint32_t >	m_pSources;
};

// Counts the answers this client sends to hub-list and discovery requests. A refused request
// counts nothing, so the table holds at most kAnswersTotal addresses.
class AnswerLimit
{
public:
	AnswerLimit() : m_tWindow( 0 ), m_nTotal( 0 ) {}

	// Whether to answer a request from nAddress at tNow, in seconds on a clock that may wrap.
	bool Admit(uint32_t nAddress, uint32_t tNow)
	{
		if ( m_pSources.empty() || uint32_t( tNow - m_tWindow ) >= kLimitWindow )
		{
			m_pSources.clear();
			m_nTotal = 0;
			m_tWindow = tNow;
		}
		if ( m_nTotal >= kAnswersTotal )
			return false;
		unsigned& nCount = m_pSources[ nAddress ];
		if ( nCount >= kAnswersPerSource )
			return false;
		++nCount;
		++m_nTotal;
		return true;
	}

	size_t SourceCount() const { return m_pSources.size(); }

private:
	uint32_t						m_tWindow;
	unsigned						m_nTotal;
	std::map< uint32_t, unsigned >	m_pSources;
};

} // namespace G2UdpIntake
