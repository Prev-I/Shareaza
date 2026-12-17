//
// test_job_queue.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "JobQueueLimits.h"

#include <cstdint>
#include <cstdio>

static int g_nFailed = 0;

static void Check( bool bCondition, const char* pszName )
{
	if ( ! bCondition )
	{
		std::printf( "FAIL: %s\n", pszName );
		++g_nFailed;
	}
}

// Small limits keep the expected values readable: soft 100, hard 200, 3 searches.
static Jobs::Limits Small()
{
	return Jobs::Limits( 100, 200, 3 );
}

int main()
{
	// Rule: the default limits are 16384, 32768 and 256.
	{
		Check( Jobs::Limits::kSoftCost == 16384, "defaults: soft" );
		Check( Jobs::Limits::kHardCost == 32768, "defaults: hard" );
		Check( Jobs::Limits::kMaxSearches == 256, "defaults: searches" );
		Jobs::Limits q;
		Check( q.AdmitHit( 16384, false ), "defaults: unsolicited fills soft" );
		Check( ! q.AdmitHit( 1, false ), "defaults: unsolicited refused above soft" );
		Check( q.AdmitHit( 16384, true ), "defaults: solicited fills hard" );
		Check( ! q.AdmitHit( 1, true ), "defaults: solicited refused above hard" );
		Check( q.GetCost() == 32768, "defaults: cost at hard" );
	}

	// Rule: below soft, both classes are admitted and the counter grows by the cost.
	{
		Jobs::Limits q = Small();
		Check( q.GetCost() == 0, "start: empty" );
		Check( q.AdmitHit( 30, false ), "below soft: unsolicited admitted" );
		Check( q.GetCost() == 30, "below soft: counter 30" );
		Check( q.AdmitHit( 20, true ), "below soft: solicited admitted" );
		Check( q.GetCost() == 50, "below soft: counter 50" );
	}

	// Rule: unsolicited is refused when it would exceed soft; solicited is still admitted.
	{
		Jobs::Limits q = Small();
		Check( q.AdmitHit( 90, false ), "soft: 90 admitted" );
		Check( ! q.AdmitHit( 11, false ), "soft: 90 + 11 refused" );
		Check( q.GetCost() == 90, "soft: refusal charges nothing" );
		Check( q.AdmitHit( 10, false ), "soft: exactly soft admitted" );
		Check( q.GetCost() == 100, "soft: counter 100" );
		Check( ! q.AdmitHit( 1, false ), "soft: full, unsolicited refused" );
		Check( q.AdmitHit( 1, true ), "soft: full, solicited admitted" );
		Check( q.GetCost() == 101, "soft: counter 101" );
	}

	// Rule: solicited is refused above hard.
	{
		Jobs::Limits q = Small();
		Check( q.AdmitHit( 150, true ), "hard: 150 admitted" );
		Check( ! q.AdmitHit( 51, true ), "hard: 150 + 51 refused" );
		Check( q.AdmitHit( 50, true ), "hard: exactly hard admitted" );
		Check( q.GetCost() == 200, "hard: counter 200" );
		Check( ! q.AdmitHit( 1, true ), "hard: full, solicited refused" );
		Check( ! q.AdmitHit( 1, false ), "hard: full, unsolicited refused" );
		Check( q.GetCost() == 200, "hard: refusals charge nothing" );
	}

	// Rule: release restores capacity and never underflows.
	{
		Jobs::Limits q = Small();
		Check( q.AdmitHit( 100, false ), "release: fill" );
		Check( ! q.AdmitHit( 1, false ), "release: full" );
		q.ReleaseHit( 40 );
		Check( q.GetCost() == 60, "release: counter 60" );
		Check( q.AdmitHit( 40, false ), "release: capacity back" );
		Check( q.GetCost() == 100, "release: counter 100 again" );
		q.ReleaseHit( 500 );
		Check( q.GetCost() == 0, "release: more than held stops at 0" );
		q.ReleaseHit( 1 );
		Check( q.GetCost() == 0, "release: on empty stays 0" );
	}

	// Rule: the search cap is independent of the hit cost, both ways.
	{
		Jobs::Limits q = Small();
		Check( q.AdmitSearch(), "search: first" );
		Check( q.AdmitSearch(), "search: second" );
		Check( q.AdmitSearch(), "search: third" );
		Check( ! q.AdmitSearch(), "search: fourth refused" );
		Check( q.GetSearches() == 3, "search: count 3" );
		Check( q.AdmitHit( 200, true ), "search full: hit still admitted" );
		q.ReleaseSearch();
		Check( q.GetSearches() == 2, "search: release gives count 2" );
		Check( q.AdmitSearch(), "search: capacity back" );
		Check( ! q.AdmitSearch(), "search: full again" );
		Check( q.GetCost() == 200, "search: hit cost untouched" );

		Jobs::Limits r = Small();
		Check( r.AdmitHit( 200, true ), "hits full: fill" );
		Check( r.AdmitSearch(), "hits full: search admitted" );
		Check( r.GetCost() == 200, "hits full: cost untouched by search" );
		r.ReleaseSearch();
		r.ReleaseSearch();
		Check( r.GetSearches() == 0, "search: release never underflows" );
	}

	// Rule: a cost of 0 is charged as 1.
	{
		Check( Jobs::Limits::Charge( 0 ) == 1, "charge: 0 is 1" );
		Check( Jobs::Limits::Charge( 7 ) == 7, "charge: 7 is 7" );
		Jobs::Limits q = Jobs::Limits( 2, 4, 3 );
		Check( q.AdmitHit( 0, false ), "zero: first" );
		Check( q.AdmitHit( 0, false ), "zero: second" );
		Check( q.GetCost() == 2, "zero: counter 2" );
		Check( ! q.AdmitHit( 0, false ), "zero: third refused at soft 2" );
		q.ReleaseHit( 0 );
		Check( q.GetCost() == 1, "zero: release of 0 gives back 1" );
	}

	// Rule: no wrap near UINT32_MAX.
	{
		Jobs::Limits q( UINT32_MAX - 1, UINT32_MAX, 3 );
		Check( q.AdmitHit( UINT32_MAX - 2, false ), "wrap: large admitted" );
		Check( ! q.AdmitHit( UINT32_MAX - 2, false ), "wrap: second large refused, no wrap" );
		Check( q.GetCost() == UINT32_MAX - 2, "wrap: counter unchanged" );
		Check( q.AdmitHit( 1, true ), "wrap: one more up to hard" );
		Check( q.AdmitHit( 1, true ), "wrap: and to the maximum" );
		Check( q.GetCost() == UINT32_MAX, "wrap: counter at maximum" );
		Check( ! q.AdmitHit( 1, true ), "wrap: at maximum refused" );
		Check( ! q.AdmitHit( UINT32_MAX, true ), "wrap: maximum cost refused" );
		Check( q.GetCost() == UINT32_MAX, "wrap: counter stays at maximum" );
	}

	// Rule: an unsolicited job larger than the soft limit is refused, even on an empty queue.
	{
		Jobs::Limits q = Small();
		Check( ! q.AdmitHit( 101, false ), "big: unsolicited over soft refused" );
		Check( q.GetCost() == 0, "big: nothing charged" );
		Check( q.AdmitHit( 200, true ), "big: solicited between soft and hard admitted" );
	}

	// Rule: a solicited job larger than the hard limit is admitted only when no hit job is held,
	// and while it is held every other hit job is refused.
	{
		Jobs::Limits q = Small();
		Check( q.AdmitHit( 500, true ), "oversized: solicited admitted on an empty queue" );
		Check( q.GetCost() == 500, "oversized: charged in full" );
		Check( q.GetCostPeak() == 500, "oversized: peak 500" );
		Check( ! q.AdmitHit( 1, true ), "oversized: held, solicited refused" );
		Check( ! q.AdmitHit( 1, false ), "oversized: held, unsolicited refused" );
		Check( ! q.AdmitHit( 500, true ), "oversized: held, second oversized refused" );
		Check( q.GetCost() == 500, "oversized: refusals charge nothing" );
		q.ReleaseHit( 500 );
		Check( q.GetCost() == 0, "oversized: released" );
		Check( q.AdmitHit( 1, false ), "oversized: after release, unsolicited admitted" );
		Check( ! q.AdmitHit( 500, true ), "oversized: one small job held, oversized refused" );
		Check( q.GetDroppedSolicited() == 3, "oversized: 3 solicited drops" );
		q.ReleaseHit( 1 );
		Check( q.AdmitHit( UINT32_MAX, true ), "oversized: maximum cost admitted on an empty queue" );
		Check( q.GetCost() == UINT32_MAX, "oversized: counter at maximum" );
		Check( ! q.AdmitHit( 1, true ), "oversized: at maximum refused" );
	}

	// Rule: drop counters and high-water marks.
	{
		Jobs::Limits q = Small();
		Check( q.GetDroppedUnsolicited() == 0 && q.GetDroppedSolicited() == 0 && q.GetDroppedSearches() == 0, "stats: start at 0" );
		Check( q.AdmitHit( 80, false ), "stats: admit 80" );
		Check( ! q.AdmitHit( 30, false ), "stats: drop unsolicited" );
		Check( ! q.AdmitHit( 30, false ), "stats: drop unsolicited again" );
		Check( q.GetDroppedUnsolicited() == 2, "stats: 2 unsolicited drops" );
		Check( q.GetDroppedSolicited() == 0, "stats: no solicited drops yet" );
		Check( q.AdmitHit( 120, true ), "stats: admit solicited to hard" );
		Check( ! q.AdmitHit( 1, true ), "stats: drop solicited" );
		Check( q.GetDroppedSolicited() == 1, "stats: 1 solicited drop" );
		Check( q.GetCostPeak() == 200, "stats: cost peak 200" );
		q.ReleaseHit( 200 );
		Check( q.GetCost() == 0, "stats: released" );
		Check( q.GetCostPeak() == 200, "stats: peak survives release" );
		Check( q.AdmitHit( 10, true ), "stats: smaller later" );
		Check( q.GetCostPeak() == 200, "stats: peak does not fall" );

		for ( int i = 0; i < 3; ++i ) q.AdmitSearch();
		Check( ! q.AdmitSearch(), "stats: search drop" );
		Check( ! q.AdmitSearch(), "stats: search drop again" );
		Check( q.GetDroppedSearches() == 2, "stats: 2 search drops" );
		Check( q.GetSearchesPeak() == 3, "stats: search peak 3" );
		q.ReleaseSearch();
		q.ReleaseSearch();
		q.ReleaseSearch();
		Check( q.GetSearchesPeak() == 3, "stats: search peak survives release" );
	}

	if ( g_nFailed )
	{
		std::printf( "%d check(s) failed\n", g_nFailed );
		return 1;
	}
	std::printf( "all job-queue checks passed\n" );
	return 0;
}
