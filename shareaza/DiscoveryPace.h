//
// DiscoveryPace.h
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

// How often a leaf that keeps a hub asks the web caches for hosts of its network.
// Header-only and free of MFC, so tests/discovery-pace/ can build it with any compiler.

#pragma once

#include <cstdint>

namespace DiscoveryPace
{

const uint32_t kSettled = 5 * 60;			// A leaf with a hub for this long is settled
const uint32_t kInterval = 3 * 60 * 60;		// Between the queries of a settled leaf, all caches together
const uint32_t kFailureWait = 60;			// After a failed query with a hub; doubles at each failure in a row
const uint32_t kPeriodMax = 30 * 24 * 60 * 60;	// Seconds

// The period of a service in seconds, from nAsked and our own nOwn.
inline uint32_t Period(uint32_t nAsked, uint32_t nOwn)
{
	return nAsked < nOwn ? nOwn : nAsked < kPeriodMax ? nAsked : kPeriodMax;
}

// The web cache queries for hosts of one network. A client without a hub, or one that is a hub itself,
// never waits here. Times are seconds on a clock that may wrap.
class Pace
{
public:
	Pace() : m_bHub( false ), m_bAsked( false ), m_tHub( 0 ), m_tAsked( 0 ), m_nFailures( 0 ) {}

	// Whether the client is a leaf with at least one hub at tNow. Call it before MayAsk().
	void SetLeaf(bool bLeafWithHub, uint32_t tNow)
	{
		if ( ! bLeafWithHub )
			m_nFailures = 0;
		else if ( ! m_bHub )
			m_tHub = tNow;
		m_bHub = bLeafWithHub;
	}

	bool MayAsk(uint32_t tNow) const
	{
		if ( ! m_bHub || ! m_bAsked )
			return true;
		if ( m_nFailures > 0 )
			return tNow - m_tAsked >= FailureWait();
		return tNow - m_tHub < kSettled || tNow - m_tAsked >= kInterval;
	}

	// A query starts. It counts as failed until OnSuccess().
	void OnQuery(uint32_t tNow)
	{
		m_bAsked = true;
		m_tAsked = tNow;
		if ( m_bHub )
			++m_nFailures;
	}

	void OnSuccess()
	{
		m_nFailures = 0;
	}

private:
	uint32_t FailureWait() const
	{
		uint32_t nWait = kFailureWait;
		for ( uint32_t i = 1 ; i < m_nFailures && nWait < kInterval ; ++i )
			nWait *= 2;
		return nWait < kInterval ? nWait : kInterval;
	}

	bool m_bHub;			// The client is a leaf with a hub
	bool m_bAsked;
	uint32_t m_tHub;		// When m_bHub became true
	uint32_t m_tAsked;		// When the last query started
	uint32_t m_nFailures;	// Failed queries in a row, with a hub
};

} // namespace DiscoveryPace
