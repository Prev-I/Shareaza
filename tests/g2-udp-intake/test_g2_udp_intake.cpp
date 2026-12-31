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
// from them. The query hit payloads follow the /QH2 layout: child packets, the end-of-children
// byte, one hop-count byte, then the 16-byte search GUID; the GUIDs are made-up byte patterns.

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

static void TestNameCachedHub()
{
	Check( NameCachedHub( true, true, true ), "a quotable hub of the receiver's family that suits it is named" );
	Check( ! NameCachedHub( false, true, true ), "a hub of the other address family is not" );
	Check( ! NameCachedHub( true, false, true ), "a hub the client may not quote is not" );
	Check( ! NameCachedHub( true, true, false ), "a hub whose address does not suit the receiver is not" );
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

static void TestClassifyHubList()
{
	Check( ClassifyHubList( true, false, false ) == HubListVerdict::Request, "an answer to a hub-list request is taken" );
	Check( ClassifyHubList( true, false, true ) == HubListVerdict::Request, "from the local network too" );
	Check( ClassifyHubList( true, true, false ) == HubListVerdict::Request, "a request comes first, from a remote host" );
	Check( ClassifyHubList( true, true, true ) == HubListVerdict::Request, "and from the local network" );
	Check( ClassifyHubList( false, true, true ) == HubListVerdict::Broadcast, "a local answer to a broadcast is taken" );
	Check( ClassifyHubList( false, true, false ) == HubListVerdict::Reject, "a remote host cannot answer a broadcast" );
	Check( ClassifyHubList( false, false, true ) == HubListVerdict::Reject, "a local list that answers nothing is not taken" );
	Check( ClassifyHubList( false, false, false ) == HubListVerdict::Reject, "a list that answers nothing is not taken" );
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

static const uint8_t g_oGuidA[ 16 ] =
	{ 0xA0, 0xA1, 0xA2, 0xA3, 0xA4, 0xA5, 0xA6, 0xA7, 0xA8, 0xA9, 0xAA, 0xAB, 0xAC, 0xAD, 0xAE, 0xAF };

static bool BytesAre(const uint8_t* p, const uint8_t (&oExpected)[ 16 ])
{
	for ( size_t i = 0; i < 16; ++i )
		if ( p[ i ] != oExpected[ i ] )
			return false;
	return true;
}

static void TestHitTrailer()
{
	// Two bytes of child packets, the end-of-children byte, the hop count 0x02, then the GUID:
	// 20 bytes in all.
	uint8_t oHit[ 20 ] = { 0x11, 0x22, 0x00, 0x02 };
	for ( size_t i = 0; i < 16; ++i )
		oHit[ 4 + i ] = g_oGuidA[ i ];
	const uint8_t* pGuid = HitTrailer( oHit, sizeof( oHit ) );
	Check( pGuid == oHit + 4, "the GUID starts 16 bytes before the end" );
	Check( pGuid != nullptr && BytesAre( pGuid, g_oGuidA ), "the GUID is the last 16 bytes" );

	// The shortest payload that holds both: the hop count and the GUID.
	uint8_t oShort[ 17 ] = { 0x01 };
	for ( size_t i = 0; i < 16; ++i )
		oShort[ 1 + i ] = g_oGuidA[ i ];
	Check( HitTrailer( oShort, 17 ) == oShort + 1, "17 bytes hold a hop count and a GUID" );
	Check( HitTrailer( oShort + 1, 16 ) == nullptr, "16 bytes hold no hop count: no GUID" );
	Check( HitTrailer( oShort, 1 ) == nullptr, "one byte holds no GUID" );
	Check( HitTrailer( oShort, 0 ) == nullptr, "an empty payload holds no GUID" );
}

static void TestClassifyUdpHit()
{
	Check( ClassifyUdpHit( true, false, false ) == HitVerdict::Own, "a hit for a search of this client is its own" );
	Check( ClassifyUdpHit( false, false, true ) == HitVerdict::Forwarded, "a hit for a leaf's query is passed on" );
	Check( ClassifyUdpHit( true, false, true ) == HitVerdict::Own, "a search of this client comes first" );
	Check( ClassifyUdpHit( false, false, false ) == HitVerdict::Drop, "any other hit is dropped" );
	Check( ClassifyUdpHit( false, true, false ) == HitVerdict::Busy, "a hit read while the search list is busy is set apart" );
	Check( ClassifyUdpHit( false, true, true ) == HitVerdict::Forwarded, "a leaf's query is passed on while the list is busy" );
}

static void TestSameSearch()
{
	uint8_t oGuidB[ 16 ];
	for ( size_t i = 0; i < 16; ++i )
		oGuidB[ i ] = g_oGuidA[ i ];
	Check( SameSearch( g_oGuidA, oGuidB ), "the same GUID names the same search" );
	oGuidB[ 0 ] ^= 0x01;
	Check( ! SameSearch( g_oGuidA, oGuidB ), "a GUID that differs in its first byte does not" );
	oGuidB[ 0 ] ^= 0x01;
	oGuidB[ 15 ] ^= 0x80;
	Check( ! SameSearch( g_oGuidA, oGuidB ), "nor one that differs in its last byte" );
}

static void TestAcceptQueryAck()
{
	Check( AcceptQueryAck( true, true, false ) == AckVerdict::Own,
		"an answer to a search of this client from a host it waits for is read" );
	Check( AcceptQueryAck( true, true, true ) == AckVerdict::Own, "a search of this client comes first" );
	Check( AcceptQueryAck( false, false, true ) == AckVerdict::Relay, "one for a leaf's query is passed on unread" );
	Check( AcceptQueryAck( true, false, true ) == AckVerdict::Relay,
		"even from a host the client waits for" );
	Check( AcceptQueryAck( false, true, true ) == AckVerdict::Relay,
		"and when the host is not waited for, though the search is of this client" );
	Check( AcceptQueryAck( true, false, false ) == AckVerdict::Drop,
		"an answer to no search of this client is dropped, even from a host it waits for" );
	Check( AcceptQueryAck( false, true, false ) == AckVerdict::Drop,
		"an answer to a search of this client from a host it does not wait for is dropped" );
	Check( AcceptQueryAck( false, false, false ) == AckVerdict::Drop, "any other acknowledgement is dropped" );
}

int main()
{
	TestAnswers();
	TestAnswersRequest();
	TestNameCachedHub();
	TestBroadcastAnswers();
	TestClassifyHubList();
	TestTakeHub();
	TestPerSource();
	TestTotal();
	TestRefusedCountsNothing();
	TestWrap();
	TestHitTrailer();
	TestClassifyUdpHit();
	TestSameSearch();
	TestAcceptQueryAck();
	if ( g_nFailed )
	{
		std::printf( "g2 udp intake: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "g2 udp intake: all %d checks passed\n", g_nChecks );
	return 0;
}
