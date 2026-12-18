//
// test_g1_search.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "G1Search.h"

#include <cstdio>

using namespace G1Search;

static int g_nChecks = 0;
static int g_nFailed = 0;
static int g_nCases = 0;
static const char* g_pszCase = "";

static void Case(const char* pszName)
{
	g_pszCase = pszName;
	++g_nCases;
}

static void Check(bool bCondition, const char* pszName)
{
	++g_nChecks;
	if ( ! bCondition )
	{
		++g_nFailed;
		std::printf( "FAIL: [%s] %s\n", g_pszCase, pszName );
	}
}

static const Limits kLimits = { 120, 500 };	// the defaults of Gnutella1.QueryThrottle and Gnutella.MaxResults
static const uint32_t kNow = 1800000000;

static Ultrapeer Peer(bool bExtProbes, uint32_t nMaxTtl = 3, uint32_t tLastQuery = 0)
{
	return Ultrapeer{ bExtProbes, nMaxTtl, tLastQuery };
}

static bool Sends(const Next& oNext, uint32_t nTtl)
{
	return oNext.bSend && oNext.nTtl == nTtl;
}

static void TestProbing()
{
	Case( "with X-Ext-Probes a search starts at TTL 1 and adds one per query up to the ultrapeer's maximum" );
	const Ultrapeer oPeer = Peer( true, 3 );
	Check( Sends( NextQuery( oPeer, nullptr, 0, kNow, kLimits ), 1 ), "a new ultrapeer gets TTL 1" );
	uint32_t nLast = 1;
	Check( Sends( NextQuery( oPeer, &nLast, 0, kNow, kLimits ), 2 ), "then TTL 2" );
	nLast = 2;
	Check( Sends( NextQuery( oPeer, &nLast, 0, kNow, kLimits ), 3 ), "then TTL 3" );
	nLast = 3;
	Check( ! NextQuery( oPeer, &nLast, 0, kNow, kLimits ).bSend, "nothing after the maximum" );
	nLast = 4;
	Check( ! NextQuery( oPeer, &nLast, 0, kNow, kLimits ).bSend, "nor above it" );
}

static void TestProbingResultCap()
{
	Case( "with X-Ext-Probes a search that has its results queries no ultrapeer again" );
	const Ultrapeer oPeer = Peer( true, 3 );
	uint32_t nLast = 1;
	Check( Sends( NextQuery( oPeer, &nLast, 499, kNow, kLimits ), 2 ), "one hit short of the cap it goes on" );
	Check( ! NextQuery( oPeer, &nLast, 500, kNow, kLimits ).bSend, "at the cap it stops" );
	Check( ! NextQuery( oPeer, &nLast, 501, kNow, kLimits ).bSend, "and above it" );
	Check( Sends( NextQuery( oPeer, nullptr, 500, kNow, kLimits ), 1 ), "a new ultrapeer still gets its first query" );
}

static void TestNoProbes()
{
	Case( "without X-Ext-Probes a search queries an ultrapeer once, at its maximum TTL" );
	const Ultrapeer oPeer = Peer( false, 4 );
	Check( Sends( NextQuery( oPeer, nullptr, 0, kNow, kLimits ), 4 ), "a new ultrapeer gets its maximum TTL" );
	Check( Sends( NextQuery( oPeer, nullptr, 9999, kNow, kLimits ), 4 ), "whatever the hits" );
	uint32_t nLast = 4;
	Check( ! NextQuery( oPeer, &nLast, 0, kNow, kLimits ).bSend, "a known ultrapeer gets no second query" );
	nLast = 1;
	Check( ! NextQuery( oPeer, &nLast, 0, kNow, kLimits ).bSend, "whatever TTL it got" );
}

static void TestThrottle()
{
	Case( "no ultrapeer gets a query within QueryThrottle seconds of its last one" );
	for ( int bProbes = 0; bProbes < 2; ++bProbes )
	{
		Check( ! NextQuery( Peer( bProbes != 0, 3, kNow - 119 ), nullptr, 0, kNow, kLimits ).bSend, "119 s after the last query" );
		Check( NextQuery( Peer( bProbes != 0, 3, kNow - 120 ), nullptr, 0, kNow, kLimits ).bSend, "120 s after it" );
		Check( ! NextQuery( Peer( bProbes != 0, 3, kNow + 5 ), nullptr, 0, kNow, kLimits ).bSend, "a last query in the future" );
	}
	uint32_t nLast = 1;
	Check( ! NextQuery( Peer( true, 3, kNow - 10 ), &nLast, 0, kNow, kLimits ).bSend, "the throttle comes before the TTL rule" );
	Check( NextQuery( Peer( true, 3, 0 ), nullptr, 0, 120, kLimits ).bSend, "an ultrapeer never queried is free at 120 s" );
}

static void TestMaxTtl()
{
	Case( "the maximum TTL is the ultrapeer's" );
	uint32_t nLast = 1;
	Check( ! NextQuery( Peer( true, 1 ), &nLast, 0, kNow, kLimits ).bSend, "a maximum of 1 allows no second query" );
	Check( Sends( NextQuery( Peer( true, 7 ), nullptr, 0, kNow, kLimits ), 1 ), "a probe starts at 1 whatever the maximum" );
	Check( Sends( NextQuery( Peer( false, 7 ), nullptr, 0, kNow, kLimits ), 7 ), "a single query takes the maximum" );
}

// The G1 branch of CManagedSearch::ExecuteNeighbours before the extraction, line for line, with
// the CNeighbour and CManagedSearch fields as arguments. NextQuery must decide every case alike.
static Next Before(const Ultrapeer& oPeer, const uint32_t* pLastTtl, uint32_t nHits, uint32_t tSecs, const Limits& oLimits)
{
	if ( tSecs < oPeer.tLastQuery + oLimits.nQueryThrottle )
		return Next{ false, 0 };
	uint32_t nTTL = pLastTtl ? *pLastTtl : 0;
	const bool bKnownHost = pLastTtl != nullptr;
	if ( oPeer.bExtProbes )
	{
		if ( bKnownHost )
		{
			if ( nTTL >= oPeer.nMaxTtl )
				return Next{ false, 0 };
			if ( nHits >= oLimits.nMaxResults )
				return Next{ false, 0 };
			nTTL++;
		}
		else
			nTTL = 1;
	}
	else
	{
		if ( bKnownHost )
			return Next{ false, 0 };
		else
			nTTL = oPeer.nMaxTtl;
	}
	return Next{ true, nTTL };
}

static void TestSameAsBefore()
{
	Case( "NextQuery decides every case as the code it replaces" );
	const uint32_t pTimes[] = { 0, 1, 119, 120, 121, kNow - 121, kNow - 120, kNow - 119, kNow, kNow + 1, 0xFFFFFFFFu - 60, 0xFFFFFFFFu };
	const uint32_t pTtls[] = { 0, 1, 2, 3, 4, 7, 254, 255, 0xFFFFFFFFu };
	const uint32_t pHits[] = { 0, 1, 499, 500, 501, 0xFFFFFFFFu };
	const Limits pLimits[] = { kLimits, { 0, 0 }, { 1, 1 }, { 3600, 0xFFFFFFFFu }, { 0xFFFFFFFFu, 500 } };
	long nCases = 0, nDiffer = 0;
	for ( const Limits& oLimits : pLimits )
	for ( int bProbes = 0; bProbes < 2; ++bProbes )
	for ( uint32_t nMax : pTtls )
	for ( uint32_t tLast : pTimes )
	for ( uint32_t tNow : pTimes )
	for ( uint32_t nHits : pHits )
	for ( int nKnown = -1; nKnown < int( sizeof( pTtls ) / sizeof( pTtls[ 0 ] ) ); ++nKnown )
	{
		const Ultrapeer oPeer = Peer( bProbes != 0, nMax, tLast );
		const uint32_t* pLast = nKnown < 0 ? nullptr : &pTtls[ nKnown ];
		const Next a = NextQuery( oPeer, pLast, nHits, tNow, oLimits );
		const Next b = Before( oPeer, pLast, nHits, tNow, oLimits );
		++nCases;
		if ( a.bSend != b.bSend || ( a.bSend && a.nTtl != b.nTtl ) )
			++nDiffer;
	}
	Check( nCases > 100000 && nDiffer == 0, "the same answer in every case of the grid" );
	if ( nDiffer )
		std::printf( "  %ld of %ld cases differ\n", nDiffer, nCases );
}

int main()
{
	TestProbing();
	TestProbingResultCap();
	TestNoProbes();
	TestThrottle();
	TestMaxTtl();
	TestSameAsBefore();

	if ( g_nFailed == 0 )
		std::printf( "g1 search: all %d checks in %d cases passed\n", g_nChecks, g_nCases );
	return g_nFailed ? 1 : 0;
}
