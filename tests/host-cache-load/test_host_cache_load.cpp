//
// test_host_cache_load.cpp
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

// Tests shareaza/HostCacheLoad.h. Protocol ids are the PROTOCOLID values of shareaza/StdAfx.h,
// and the lists are those of CHostCache, in the order CHostCache::Serialize saves them. Expected
// list indexes are literals.

#include "HostCacheLoad.h"

#include <cstdio>
#include <vector>

using namespace HostCacheLoad;

namespace
{

const int G1	= 1;
const int G2	= 2;
const int ED2K	= 3;
const int HTTP	= 4;
const int BT	= 6;
const int KAD	= 7;
const int DC	= 8;

// Gnutella1, Gnutella2, eDonkey, G1DNA, BitTorrent, Kademlia, DC
const std::vector< int > kClientLists = { G1, G2, ED2K, G1, BT, KAD, DC };

int g_nChecks = 0;
int g_nFailed = 0;

// Feeds the saved protocol ids in order to one ListRoute and compares each answer.
void CheckRoute(const std::vector< int >& nLists, const std::vector< int >& nSaved,
	const std::vector< size_t >& nExpected, const char* pszWhat)
{
	ListRoute oRoute( nLists );
	for ( size_t i = 0 ; i < nSaved.size() ; ++i )
	{
		++g_nChecks;
		const size_t nList = oRoute.Next( nSaved[ i ] );
		if ( nList == nExpected[ i ] )
			continue;
		++g_nFailed;
		std::printf( "FAIL: %s: record %zu went to list %td, expected %td\n", pszWhat, i,
			static_cast< ptrdiff_t >( nList ), static_cast< ptrdiff_t >( nExpected[ i ] ) );
	}
}

void TestOwnOrder()
{
	CheckRoute( kClientLists, { G1, G2, ED2K, G1, BT, KAD, DC }, { 0, 1, 2, 3, 4, 5, 6 },
		"a file this client saved loads each record into the list that saved it" );
}

void TestNoList()
{
	CheckRoute( kClientLists, { G1, G1, G1, G2 }, { 0, 3, kNoList, 1 },
		"a third G1 record, from a build with more G1 lists, loads into no list" );
	CheckRoute( kClientLists, { G1, HTTP, G2 }, { 0, kNoList, 1 },
		"a record of a protocol with no list loads into none, and the next record still loads" );
	CheckRoute( kClientLists, { G2, G2 }, { 1, kNoList },
		"a list loads at most one record" );
}

void TestOtherFiles()
{
	CheckRoute( kClientLists, { G1, G2, ED2K }, { 0, 1, 2 },
		"a file with fewer lists loads each record into the first list of its protocol" );
	CheckRoute( kClientLists, { DC, G1, KAD, G1 }, { 6, 0, 5, 3 },
		"records in another order still go to the n-th list of their protocol" );
	CheckRoute( { G2, G1 }, { G1, G1, G2 }, { 1, kNoList, 0 },
		"a build with one G1 list loads the first G1 record and drops the second" );
}

} // namespace

int main()
{
	TestOwnOrder();
	TestNoList();
	TestOtherFiles();
	if ( g_nFailed )
	{
		std::printf( "host cache load: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "host cache load: all %d checks passed\n", g_nChecks );
	return 0;
}
