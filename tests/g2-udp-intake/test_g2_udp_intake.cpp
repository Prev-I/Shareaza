//
// test_g2_udp_intake.cpp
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

// Tests shareaza/G2UdpIntake.h. The expected values are literals: the 60-second window, the
// 100-hub cap, the answer limits of 4 per address and 32 in all, and the 8 hosts taken per
// broadcast are the header's documented constants, and each case below is worked out by hand
// from them.

#include "G2UdpIntake.h"

#include <cstdio>

using namespace G2UdpIntake;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( bOK )
		return;
	++g_nFailed;
	std::printf( "FAIL: %s\n", pszWhat );
}

static void TestAnswers()
{
	Check( Answers( 1000, 940, 60 ), "a request 60 s old is answered" );
	Check( ! Answers( 1000, 939, 60 ), "a request 61 s old is not" );
	Check( Answers( 1000, 1000, 60 ), "a request sent this second is answered" );
	Check( ! Answers( 1000, 0, 60 ), "no request sent: nothing is answered" );
	Check( ! Answers( 30, 0, 60 ), "no request sent: nothing is answered, early on the clock too" );
	Check( ! Answers( 1000, 1010, 60 ), "a request in the future is not answered" );
	Check( Answers( 30, 0xFFFFFFF0u, 60 ), "the window holds across the clock wrap" );
	Check( ! Answers( 50, 0xFFFFFFC0u, 60 ), "past the window across the wrap" );
}

static void TestAnswersRequest()
{
	Check( AnswersRequest( 1000, 950, 0, 60 ), "the first list for a request is taken" );
	Check( ! AnswersRequest( 1000, 950, 950, 60 ), "a second list for the same request is not" );
	Check( AnswersRequest( 1000, 950, 600, 60 ), "a list taken for an older request does not count" );
	Check( ! AnswersRequest( 1000, 939, 0, 60 ), "a request 61 s old is not answered" );
	Check( ! AnswersRequest( 1000, 0, 0, 60 ), "no request sent: nothing is answered" );
}

static void TestBroadcastAnswers()
{
	BroadcastAnswers oAnswers;
	Check( oAnswers.Take( 5000, 0xC0A80002u ), "the first host's list is taken" );
	Check( ! oAnswers.Take( 5000, 0xC0A80002u ), "a second list from it is not" );
	for ( uint32_t n = 3; n < 10; ++n )
		Check( oAnswers.Take( 5000, 0xC0A80000u + n ), "lists from eight hosts in all are taken" );
	Check( ! oAnswers.Take( 5000, 0xC0A80020u ), "the ninth host's list is not" );
	Check( oAnswers.Take( 5020, 0xC0A80002u ), "a new broadcast takes each host again" );
	Check( oAnswers.Take( 5020, 0xC0A80020u ), "and starts the count of hosts again" );
}

static void TestAcceptHubList()
{
	Check( AcceptHubList( false, false, true ), "an answer to a hub-list request is taken" );
	Check( AcceptHubList( true, false, true ), "from the local network too" );
	Check( AcceptHubList( true, true, false ), "a local answer to a broadcast is taken" );
	Check( ! AcceptHubList( false, true, false ), "a remote host cannot answer a broadcast" );
	Check( ! AcceptHubList( true, false, false ), "a local list that answers nothing is not taken" );
	Check( ! AcceptHubList( false, false, false ), "a list that answers nothing is not taken" );
}

static void TestTakeHub()
{
	Check( TakeHub( 0 ), "the first hub is read" );
	Check( TakeHub( 99 ), "the 100th hub is read" );
	Check( ! TakeHub( 100 ), "the 101st hub is not" );
	Check( ! TakeHub( 5000 ), "nor any later one" );
}

static void TestPerSource()
{
	AnswerLimit oLimit;
	const uint32_t t = 100000;
	for ( int i = 0; i < 4; ++i )
		Check( oLimit.Admit( 0xC0000201u, t + i ), "four answers to one address in a window" );
	Check( ! oLimit.Admit( 0xC0000201u, t + 10 ), "the fifth is refused" );
	Check( oLimit.Admit( 0xC0000202u, t + 10 ), "another address is still answered" );
	Check( ! oLimit.Admit( 0xC0000201u, t + 59 ), "still refused at 59 s" );
	Check( oLimit.Admit( 0xC0000201u, t + 60 ), "answered again in the next window" );
}

static void TestTotal()
{
	AnswerLimit oLimit;
	const uint32_t t = 200000;
	for ( uint32_t n = 0; n < 32; ++n )
		Check( oLimit.Admit( 0xC6336400u + n, t ), "32 answers in all in a window" );
	Check( ! oLimit.Admit( 0xC6336440u, t + 1 ), "the 33rd is refused" );
	Check( oLimit.SourceCount() == 32, "the table holds the 32 answered addresses" );
	for ( uint32_t n = 0; n < 1000; ++n )
		oLimit.Admit( 0xCB007100u + n, t + 2 );
	Check( oLimit.SourceCount() == 32, "refused requests add no address" );
	Check( oLimit.Admit( 0xC6336440u, t + 60 ), "answered in the next window" );
	Check( oLimit.SourceCount() == 1, "a new window starts an empty table" );
}

static void TestRefusedCountsNothing()
{
	AnswerLimit oLimit;
	const uint32_t t = 300000;
	for ( int i = 0; i < 4; ++i )
		oLimit.Admit( 0xC0000201u, t );
	for ( int i = 0; i < 100; ++i )
		oLimit.Admit( 0xC0000201u, t + 1 );
	for ( uint32_t n = 0; n < 28; ++n )
		Check( oLimit.Admit( 0xC6336400u + n, t + 2 ), "refusals use none of the total" );
	Check( ! oLimit.Admit( 0xC6336480u, t + 2 ), "the total is then reached" );
}

static void TestWrap()
{
	AnswerLimit oLimit;
	for ( int i = 0; i < 4; ++i )
		oLimit.Admit( 0xC0000201u, 0xFFFFFFF0u );
	Check( ! oLimit.Admit( 0xC0000201u, 0x0000000Au ), "the window holds across the clock wrap" );
	Check( oLimit.Admit( 0xC0000201u, 0x0000002Cu ), "and ends 60 s after it started" );
}

int main()
{
	TestAnswers();
	TestAnswersRequest();
	TestBroadcastAnswers();
	TestAcceptHubList();
	TestTakeHub();
	TestPerSource();
	TestTotal();
	TestRefusedCountsNothing();
	TestWrap();
	if ( g_nFailed )
	{
		std::printf( "g2 udp intake: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "g2 udp intake: all %d checks passed\n", g_nChecks );
	return 0;
}
