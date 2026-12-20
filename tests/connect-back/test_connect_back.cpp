//
// test_connect_back.cpp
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

// Tests shareaza/ConnectBack.h. Expected values: the ping header from the Gnutella 0.6 protocol
// document; the message layouts from gtk-gnutella's
// src/core/vmsg.c (vmsg_send_tcp_connect_back, vmsg_send_udp_connect_back,
// handle_tcp_connect_back, handle_udp_connect_back, the Messages Supported reader with its
// 8-byte items) and src/core/gnutella.h (vendor code as 4 bytes in order, selector and version
// 16-bit little-endian); the times and limits from
// docs/design/2026-12-19-g1-connect-back-design.md (60-second pending requests, at most 8,
// 5 minutes between asks, 4 minutes between answers, 16 UDP answers in 30 seconds).

#include "ConnectBack.h"

#include <cstdio>
#include <cstring>

using namespace ConnectBack;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( ! bOK )
	{
		++g_nFailed;
		std::printf( "FAIL: %s\n", pszWhat );
	}
}

static const uint8_t kGuidA[ 16 ] = { 0x10, 0x11, 0x12, 0x13, 0x14, 0x15, 0x16, 0x17, 0x18, 0x19, 0x1A, 0x1B, 0x1C, 0x1D, 0x1E, 0x1F };
static const uint8_t kGuidB[ 16 ] = { 0x20, 0x21, 0x22, 0x23, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F };

static bool Same(const std::vector< uint8_t >& o, const uint8_t* p, size_t n)
{
	return o.size() == n && std::memcmp( o.data(), p, n ) == 0;
}

static void TestRequestBody()
{
	// BEAR/7 v1, port 6346 = 0x18CA little-endian
	const uint8_t pTcp[] = { 'B', 'E', 'A', 'R', 0x07, 0x00, 0x01, 0x00, 0xCA, 0x18 };
	Check( Same( RequestBody( kTcp, 6346, NULL ), pTcp, sizeof( pTcp ) ), "TCP request: BEAR/7 v1 and the port" );

	// GTKG/7 v1, port 0x1234, then the GUID
	uint8_t pUdp[ 8 + 2 + 16 ] = { 'G', 'T', 'K', 'G', 0x07, 0x00, 0x01, 0x00, 0x34, 0x12 };
	std::memcpy( pUdp + 10, kGuidA, 16 );
	Check( Same( RequestBody( kUdp, 0x1234, kGuidA ), pUdp, sizeof( pUdp ) ), "UDP request: GTKG/7 v1, the port and the GUID" );

	Check( RequestBody( kNone, 6346, kGuidA ).empty(), "no request of no kind" );
}

static void TestAnswerPing()
{
	// Gnutella 0.6 message header: message ID, type 0x00 (ping), TTL, hops, payload length LE32
	uint8_t pPing[ 23 ] = {};
	std::memcpy( pPing, kGuidA, 16 );
	pPing[ 16 ] = 0x00;
	pPing[ 17 ] = 0x01;
	Check( Same( AnswerPing( kGuidA ), pPing, sizeof( pPing ) ), "UDP answer: a 23-byte ping, TTL 1, hops 0, no payload" );
}

static void TestReadRequest()
{
	const uint8_t pTcp[] = { 'B', 'E', 'A', 'R', 0x07, 0x00, 0x01, 0x00, 0xCA, 0x18 };
	Request o = ReadRequest( pTcp, sizeof( pTcp ), 0, kGuidB );
	Check( o.nKind == kTcp && o.nPort == 6346, "BEAR/7 v1 is a TCP request for its port" );

	const uint8_t pTcp2[] = { 'B', 'E', 'A', 'R', 0x07, 0x00, 0x02, 0x00, 0xCA, 0x18 };
	Check( ReadRequest( pTcp2, sizeof( pTcp2 ), 0, kGuidB ).nKind == kNone, "BEAR/7 other than v1 is not answered" );

	const uint8_t pTcpShort[] = { 'B', 'E', 'A', 'R', 0x07, 0x00, 0x01, 0x00, 0xCA };
	Check( ReadRequest( pTcpShort, sizeof( pTcpShort ), 0, kGuidB ).nKind == kNone, "BEAR/7 without a whole port is not answered" );

	const uint8_t pTcpZero[] = { 'B', 'E', 'A', 'R', 0x07, 0x00, 0x01, 0x00, 0x00, 0x00 };
	Check( ReadRequest( pTcpZero, sizeof( pTcpZero ), 0, kGuidB ).nKind == kNone, "port 0 is not answered" );

	Check( ReadRequest( pTcp, sizeof( pTcp ), 1, kGuidB ).nKind == kNone, "a request that took a hop is not answered" );

	uint8_t pUdp1[ 26 ] = { 'G', 'T', 'K', 'G', 0x07, 0x00, 0x01, 0x00, 0x34, 0x12 };
	std::memcpy( pUdp1 + 10, kGuidA, 16 );
	o = ReadRequest( pUdp1, sizeof( pUdp1 ), 0, kGuidB );
	Check( o.nKind == kUdp && o.nPort == 0x1234 && std::memcmp( o.pGuid, kGuidA, 16 ) == 0, "GTKG/7 v1: the GUID comes from the payload" );
	Check( ReadRequest( pUdp1, 25, 0, kGuidB ).nKind == kNone, "GTKG/7 v1 shorter than 18 payload bytes is not answered" );
	Check( ReadRequest( pUdp1, sizeof( pUdp1 ), 1, kGuidB ).nKind == kNone, "GTKG/7 v1 that took a hop is not answered" );

	const uint8_t pUdp2[] = { 'G', 'T', 'K', 'G', 0x07, 0x00, 0x02, 0x00, 0x34, 0x12 };
	o = ReadRequest( pUdp2, sizeof( pUdp2 ), 0, kGuidB );
	Check( o.nKind == kUdp && o.nPort == 0x1234 && std::memcmp( o.pGuid, kGuidB, 16 ) == 0, "GTKG/7 v2: the GUID is the message ID" );
	Check( ReadRequest( pUdp2, 9, 0, kGuidB ).nKind == kNone, "GTKG/7 v2 without a whole port is not answered" );
	Check( ReadRequest( pUdp2, sizeof( pUdp2 ), 1, kGuidB ).nKind == kNone, "GTKG/7 v2 that took a hop is not answered" );

	const uint8_t pUdp0[] = { 'G', 'T', 'K', 'G', 0x07, 0x00, 0x00, 0x00, 0x34, 0x12 };
	const uint8_t pUdp3[] = { 'G', 'T', 'K', 'G', 0x07, 0x00, 0x03, 0x00, 0x34, 0x12 };
	Check( ReadRequest( pUdp0, sizeof( pUdp0 ), 0, kGuidB ).nKind == kNone, "GTKG/7 version 0 is not answered" );
	Check( ReadRequest( pUdp3, sizeof( pUdp3 ), 0, kGuidB ).nKind == kNone, "GTKG/7 above version 2 is not answered" );

	const uint8_t pOther[] = { 'B', 'E', 'A', 'R', 0x04, 0x00, 0x01, 0x00, 0xCA, 0x18 };
	const uint8_t pLime[] = { 'L', 'I', 'M', 'E', 0x07, 0x00, 0x01, 0x00, 0xCA, 0x18 };
	Check( ReadRequest( pOther, sizeof( pOther ), 0, kGuidB ).nKind == kNone, "another BEAR selector is not a request" );
	Check( ReadRequest( pLime, sizeof( pLime ), 0, kGuidB ).nKind == kNone, "another vendor's selector 7 is not a request" );
	Check( ReadRequest( pTcp, 7, 0, kGuidB ).nKind == kNone, "a body shorter than its header is not a request" );
}

static void TestSupported()
{
	// Count 3, then BEAR/7 v1, GTKG/7 v2, RAZA/1 v1
	const uint8_t pList[] = { 0x03, 0x00,
		'B', 'E', 'A', 'R', 0x07, 0x00, 0x01, 0x00,
		'G', 'T', 'K', 'G', 0x07, 0x00, 0x02, 0x00,
		'R', 'A', 'Z', 'A', 0x01, 0x00, 0x01, 0x00 };
	Supported o;
	Check( o.Read( pList, sizeof( pList ) ), "a whole list is read" );
	Check( o.Version( "BEAR", 7 ) == 1, "BEAR/7 is listed at version 1" );
	Check( o.Version( "GTKG", 7 ) == 2, "GTKG/7 is listed at version 2" );
	Check( o.Version( "RAZA", 1 ) == 1, "RAZA/1 is listed" );
	Check( o.Version( "BEAR", 4 ) == 0, "BEAR/4 is not listed" );
	Check( o.Version( "LIME", 7 ) == 0, "LIME/7 is not listed" );

	// Count 1, BEAR/7 v1, then 3 bytes past the list
	const uint8_t pTrailing[] = { 0x01, 0x00, 'B', 'E', 'A', 'R', 0x07, 0x00, 0x01, 0x00, 0xAA, 0xBB, 0xCC };
	Supported oTrailing;
	Check( oTrailing.Read( pTrailing, sizeof( pTrailing ) ), "bytes after the counted items leave the list whole" );
	Check( oTrailing.Version( "BEAR", 7 ) == 1, "and its items are read" );

	Supported oShort;
	oShort.Read( pList, sizeof( pList ) );
	Check( ! oShort.Read( pList, sizeof( pList ) - 1 ), "a count beyond the payload rejects the list" );
	Check( oShort.Version( "BEAR", 7 ) == 0, "and leaves nothing listed of the earlier list" );
	oShort.Read( pList, sizeof( pList ) );
	Check( ! oShort.Read( pList, 1 ) && oShort.Version( "GTKG", 7 ) == 0,
		"a payload without a count leaves nothing listed of the earlier list" );

	Supported oAgain;
	oAgain.Read( pList, sizeof( pList ) );
	const uint8_t pEmpty[] = { 0x00, 0x00 };
	Check( oAgain.Read( pEmpty, sizeof( pEmpty ) ), "an empty list is read" );
	Check( oAgain.Version( "BEAR", 7 ) == 0, "and replaces the earlier one" );
	Check( ! oAgain.Read( pEmpty, 1 ), "a payload without a count is not a list" );
}

static void TestAskNeighbour()
{
	Check( AskNeighbour( kTcp, true, false ), "TCP: ask an outside neighbour" );
	Check( AskNeighbour( kTcp, true, true ), "TCP: whether the client sent it datagrams does not matter" );
	Check( ! AskNeighbour( kTcp, false, false ), "TCP: not a neighbour that is not outside" );
	Check( AskNeighbour( kUdp, true, false ), "UDP: ask an outside neighbour" );
	Check( ! AskNeighbour( kUdp, true, true ), "UDP: not a neighbour the client sent a datagram to recently" );
	Check( ! AskNeighbour( kUdp, false, false ), "UDP: not a neighbour that is not outside" );
	Check( ! AskNeighbour( kNone, true, false ), "no ask of no kind" );
}

static void TestPending()
{
	Pending o;
	Check( ! o.Match( kGuidA, 1000 ), "nothing pending matches nothing" );
	o.Add( 1, kGuidA, 1000 );
	Check( o.Match( kGuidA, 1000 ), "a request matches at once" );
	Check( o.Match( kGuidA, 1060 ), "and for 60 seconds" );
	Check( o.Match( kGuidA, 1060 ), "a match does not end it" );
	Check( ! o.Match( kGuidA, 1061 ), "but not after 60 seconds" );
	Check( ! o.Match( kGuidB, 1010 ), "an unknown message ID never matches" );

	Pending oReplace;
	oReplace.Add( 1, kGuidA, 1000 );
	oReplace.Add( 1, kGuidB, 1010 );
	Check( ! oReplace.Match( kGuidA, 1011 ), "a new request on a connection replaces its earlier one" );
	Check( oReplace.Match( kGuidB, 1011 ), "which then matches" );
	oReplace.Add( 2, kGuidA, 1020 );
	Check( oReplace.Match( kGuidA, 1021 ) && oReplace.Match( kGuidB, 1021 ), "two connections keep one each" );
	oReplace.Remove( 2 );
	Check( ! oReplace.Match( kGuidA, 1022 ), "a removed request no longer matches" );
	Check( oReplace.Match( kGuidB, 1022 ), "and the other stays" );

	Pending oFull;
	uint8_t pGuid[ 16 ];
	for ( uint64_t i = 0; i < 9; ++i )
	{
		std::memcpy( pGuid, kGuidA, 16 );
		pGuid[ 0 ] = uint8_t( i );
		oFull.Add( 100 + i, pGuid, uint32_t( 2000 + i ) );
	}
	pGuid[ 0 ] = 0;
	Check( ! oFull.Match( pGuid, 2010 ), "the 9th request drops the oldest" );
	pGuid[ 0 ] = 1;
	Check( oFull.Match( pGuid, 2010 ), "and keeps the next" );
	pGuid[ 0 ] = 8;
	Check( oFull.Match( pGuid, 2010 ), "and the newest" );

	Pending oWrap;
	oWrap.Add( 1, kGuidA, 0xFFFFFFF0u );
	Check( oWrap.Match( kGuidA, 0x00000010u ), "a request holds across the clock wrap" );
	Check( ! oWrap.Match( kGuidA, 0x00000030u ), "and ends across it" );

	oWrap.Clear();
	Check( ! oWrap.Match( kGuidA, 0xFFFFFFF1u ), "Clear ends every request" );
}

static void TestSpacing()
{
	Spacing oAsk( kAskSpacing );
	Check( oAsk.Due( 1000 ), "the first ask is due" );
	oAsk.Mark( 1000 );
	Check( ! oAsk.Due( 1299 ), "the next is not due within 5 minutes" );
	Check( oAsk.Due( 1300 ), "and is due after 5 minutes" );
	Check( oAsk.Due( 1300 ), "Due counts nothing" );

	Spacing oAnswer( kAnswerSpacing );
	Check( oAnswer.Admit( 5000 ), "the first answer is admitted" );
	Check( ! oAnswer.Admit( 5100 ), "a second within 4 minutes is refused" );
	Check( ! oAnswer.Admit( 5239 ), "even just before" );
	Check( oAnswer.Admit( 5240 ), "a refused request does not restart the wait" );
	Check( ! oAnswer.Admit( 5241 ), "an admitted one does" );

	Spacing oWrap( kAnswerSpacing );
	oWrap.Admit( 0xFFFFFF80u );
	Check( ! oWrap.Admit( 0x00000010u ), "the wait holds across the clock wrap" );
	Check( oWrap.Admit( 0x00000070u ), "and ends across it" );
}

static void TestUdpAnswers()
{
	UdpAnswers o;
	bool bAll = true;
	for ( int i = 0; i < 16; ++i )
		bAll = o.Admit( 3000 ) && bAll;
	Check( bAll, "16 UDP answers in a window are admitted" );
	Check( ! o.Admit( 3010 ), "the 17th is refused" );
	Check( ! o.Admit( 3029 ), "until the window ends" );
	Check( o.Admit( 3030 ), "a new window admits again" );

	UdpAnswers oWrap;
	for ( int i = 0; i < 16; ++i )
		oWrap.Admit( 0xFFFFFFF0u );
	Check( ! oWrap.Admit( 0x00000005u ), "the window holds across the clock wrap" );
	Check( oWrap.Admit( 0x0000000Eu ), "and ends across it" );
}

static void TestSupportedList()
{
	// Items as the client has always sent them: vendor code in order, selector and version LE16.
	// Expected bytes written out by hand from that layout.
	const uint8_t pCommon[] = {
		'B', 'E', 'A', 'R', 0x04, 0x00, 0x01, 0x00,
		'B', 'E', 'A', 'R', 0x0B, 0x00, 0x01, 0x00,
		'B', 'E', 'A', 'R', 0x0C, 0x00, 0x01, 0x00,
		'R', 'A', 'Z', 'A', 0x01, 0x00, 0x01, 0x00,
		'R', 'A', 'Z', 'A', 0x02, 0x00, 0x01, 0x00,
		'R', 'A', 'Z', 'A', 0x03, 0x00, 0x01, 0x00 };
	const uint8_t pConnectBack[] = {
		'B', 'E', 'A', 'R', 0x07, 0x00, 0x01, 0x00,
		'G', 'T', 'K', 'G', 0x07, 0x00, 0x02, 0x00 };

	std::vector< uint8_t > o6( 1, 0x06 );
	o6.push_back( 0x00 );
	o6.insert( o6.end(), pCommon, pCommon + sizeof( pCommon ) );
	Check( Same( SupportedList( true ), o6.data(), o6.size() ), "IPv6 list: count 6 and the six common items" );

	std::vector< uint8_t > o4( 1, 0x08 );
	o4.push_back( 0x00 );
	o4.insert( o4.end(), pCommon, pCommon + sizeof( pCommon ) );
	o4.insert( o4.end(), pConnectBack, pConnectBack + sizeof( pConnectBack ) );
	Check( Same( SupportedList( false ), o4.data(), o4.size() ), "IPv4 list: count 8, the common items, BEAR/7 v1 and GTKG/7 v2" );

	// The client reads its own list back
	Supported oRead;
	const std::vector< uint8_t > oList4( SupportedList( false ) );
	Check( oRead.Read( oList4.data(), oList4.size() ), "the IPv4 list is a whole list" );
	Check( oRead.Version( "BEAR", kSelector ) == 1 && oRead.Version( "GTKG", kSelector ) == 2, "the IPv4 list offers both connect backs" );
	const std::vector< uint8_t > oList6( SupportedList( true ) );
	Check( oRead.Read( oList6.data(), oList6.size() ), "the IPv6 list is a whole list" );
	Check( oRead.Version( "BEAR", kSelector ) == 0 && oRead.Version( "GTKG", kSelector ) == 0, "the IPv6 list offers neither" );
}

static void TestAskKinds()
{
	// due TCP, due UDP, port, listening, UDP valid, BEAR/7 version, GTKG/7 version
	Ask a = AskKinds( true, true, 6346, true, true, 1, 2 );
	Check( a.bTcp && a.bUdp, "everything in place: both kinds" );

	a = AskKinds( false, true, 6346, true, true, 1, 2 );
	Check( ! a.bTcp && a.bUdp, "TCP not due: only UDP" );
	a = AskKinds( true, false, 6346, true, true, 1, 2 );
	Check( a.bTcp && ! a.bUdp, "UDP not due: only TCP" );

	a = AskKinds( true, true, 0, true, true, 1, 2 );
	Check( ! a.bTcp && ! a.bUdp, "no port: nothing" );

	a = AskKinds( true, true, 6346, false, true, 1, 2 );
	Check( ! a.bTcp && a.bUdp, "not listening: no TCP ask, UDP unaffected" );
	a = AskKinds( true, true, 6346, true, false, 1, 2 );
	Check( a.bTcp && ! a.bUdp, "no valid UDP socket: no UDP ask, TCP unaffected" );

	a = AskKinds( true, true, 6346, true, true, 0, 2 );
	Check( ! a.bTcp && a.bUdp, "neighbour does not list BEAR/7: no TCP ask" );
	a = AskKinds( true, true, 6346, true, true, 1, 0 );
	Check( a.bTcp && ! a.bUdp, "neighbour does not list GTKG/7: no UDP ask" );
	a = AskKinds( true, true, 6346, true, true, 3, 1 );
	Check( a.bTcp && a.bUdp, "any listed version counts" );
}

int main()
{
	TestRequestBody();
	TestAnswerPing();
	TestReadRequest();
	TestSupported();
	TestAskNeighbour();
	TestSupportedList();
	TestAskKinds();
	TestPending();
	TestSpacing();
	TestUdpAnswers();
	if ( g_nFailed )
	{
		std::printf( "connect back: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "connect back: all %d checks passed\n", g_nChecks );
	return 0;
}
