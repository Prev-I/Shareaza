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

// Which G2 hub lists the client takes in by datagram, and how often it answers hub-list and
// discovery requests. Header-only and free of MFC, so tests/g2-udp-intake/ can build it with any
// compiler. The caller passes in what it knows about the datagram.

#pragma once

#include <cstddef>
#include <cstdint>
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

// A hub list that came by datagram is taken when it answers a hub-list request this client sent
// to that address and port, or when it comes from the local network and answers this client's
// broadcast discovery.
inline bool AcceptHubList(bool bFromLan, bool bAnswersBroadcast, bool bAnswersRequest)
{
	return bAnswersRequest || ( bFromLan && bAnswersBroadcast );
}

// Whether the hub that follows nRead others in a hub list that came by datagram is read.
inline bool TakeHub(size_t nRead)
{
	return nRead < kHubsMax;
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
