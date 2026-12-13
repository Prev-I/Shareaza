//
// JobQueueLimits.h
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

// Admission arithmetic for the network job queue (CNetwork::m_oJobs).
// Header-only and free of MFC, so tests/job-queue/ can build it with any compiler.
// Not thread safe: the caller holds the lock that guards the queue.

#pragma once

#include <cstdint>

namespace Jobs
{

class Limits
{
public:
	// Hit jobs are charged in units of 1 KiB of estimated retained data.
	static const uint32_t kSoftCost		= 16384;	// 16 MiB: the limit for unsolicited hit jobs
	static const uint32_t kHardCost		= 32768;	// 32 MiB: the limit for solicited hit jobs
	static const uint32_t kMaxSearches	= 256;		// search jobs queued
	static_assert( kSoftCost <= kHardCost, "unsolicited hit jobs get less room than solicited ones" );

	Limits()
		: m_nSoft( kSoftCost ), m_nHard( kHardCost ), m_nMaxSearches( kMaxSearches )
		, m_nCost( 0 ), m_nSearches( 0 )
		, m_nCostPeak( 0 ), m_nSearchesPeak( 0 )
		, m_nDroppedUnsolicited( 0 ), m_nDroppedSolicited( 0 ), m_nDroppedSearches( 0 )
	{
	}

	Limits(uint32_t nSoft, uint32_t nHard, uint32_t nMaxSearches)
		: m_nSoft( nSoft ), m_nHard( nHard ), m_nMaxSearches( nMaxSearches )
		, m_nCost( 0 ), m_nSearches( 0 )
		, m_nCostPeak( 0 ), m_nSearchesPeak( 0 )
		, m_nDroppedUnsolicited( 0 ), m_nDroppedSolicited( 0 ), m_nDroppedSearches( 0 )
	{
	}

	// The cost a job is charged: a cost of 0 counts as 1.
	static uint32_t Charge(uint32_t nCost)
	{
		return nCost ? nCost : 1;
	}

	// True if the hit job is admitted and charged. False: the caller drops the job.
	// A solicited job larger than the hard limit is admitted alone: only when no hit job is held.
	bool AdmitHit(uint32_t nCost, bool bSolicited)
	{
		const uint32_t nLimit = bSolicited ? m_nHard : m_nSoft;
		const uint32_t nCharge = Charge( nCost );
		const bool bAlone = bSolicited && m_nCost == 0;

		// Compare against the room left, so that nothing near UINT32_MAX can wrap.
		if ( ! bAlone && ( m_nCost >= nLimit || nCharge > nLimit - m_nCost ) )
		{
			++( bSolicited ? m_nDroppedSolicited : m_nDroppedUnsolicited );
			return false;
		}

		m_nCost += nCharge;
		if ( m_nCost > m_nCostPeak ) m_nCostPeak = m_nCost;
		return true;
	}

	// Gives back what AdmitHit charged for the job; never goes below 0.
	void ReleaseHit(uint32_t nCost)
	{
		const uint32_t nCharge = Charge( nCost );
		m_nCost = ( nCharge < m_nCost ) ? m_nCost - nCharge : 0;
	}

	bool AdmitSearch()
	{
		if ( m_nSearches >= m_nMaxSearches )
		{
			++m_nDroppedSearches;
			return false;
		}

		++m_nSearches;
		if ( m_nSearches > m_nSearchesPeak ) m_nSearchesPeak = m_nSearches;
		return true;
	}

	void ReleaseSearch()
	{
		if ( m_nSearches ) --m_nSearches;
	}

	uint32_t GetCost() const { return m_nCost; }
	uint32_t GetSearches() const { return m_nSearches; }
	uint32_t GetCostPeak() const { return m_nCostPeak; }
	uint32_t GetSearchesPeak() const { return m_nSearchesPeak; }
	uint32_t GetDroppedUnsolicited() const { return m_nDroppedUnsolicited; }
	uint32_t GetDroppedSolicited() const { return m_nDroppedSolicited; }
	uint32_t GetDroppedSearches() const { return m_nDroppedSearches; }

private:
	uint32_t m_nSoft;
	uint32_t m_nHard;
	uint32_t m_nMaxSearches;
	uint32_t m_nCost;
	uint32_t m_nSearches;
	uint32_t m_nCostPeak;
	uint32_t m_nSearchesPeak;
	uint32_t m_nDroppedUnsolicited;
	uint32_t m_nDroppedSolicited;
	uint32_t m_nDroppedSearches;
};

}
