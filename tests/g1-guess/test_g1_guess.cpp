//
// test_g1_guess.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "G1Guess.h"

#include <cstdio>
#include <cstring>
#include <vector>

using namespace G1Guess;

static int g_nChecks = 0;
static int g_nFailed = 0;
static int g_nCases = 0;
static const char* g_pszCase = "";

static const TimeMs kSec = 1000;

// Stub hooks: a deny list, and a GUID source that can be told to repeat.
static std::vector< uint32_t > g_pDenied;
static int g_nAllowedCalls = 0;
static uint32_t g_nGuidCounter = 0;
static bool g_bRepeatGuid = false;
static int g_nGuidDraws = 0;
static Correlator g_oLastGuid = {};

static bool Allowed( Endpoint oTo )
{
	++g_nAllowedCalls;
	return std::find( g_pDenied.begin(), g_pDenied.end(), oTo.ip ) == g_pDenied.end();
}

static bool AllowAll( Endpoint )
{
	return true;
}

static void NewGuid( Correlator* pOut )
{
	++g_nGuidDraws;
	if ( ! g_bRepeatGuid )
	{
		++g_nGuidCounter;
		std::memset( g_oLastGuid.bytes, 0, sizeof( g_oLastGuid.bytes ) );
		std::memcpy( g_oLastGuid.bytes, &g_nGuidCounter, sizeof( g_nGuidCounter ) );
		g_oLastGuid.bytes[ 15 ] = 0xEE;
	}
	*pOut = g_oLastGuid;
}

static void Case( const char* pszName )
{
	g_pszCase = pszName;
	++g_nCases;
	g_pDenied.clear();
	g_nAllowedCalls = 0;
	g_nGuidCounter = 0;
	g_bRepeatGuid = false;
	g_nGuidDraws = 0;
	std::memset( g_oLastGuid.bytes, 0, sizeof( g_oLastGuid.bytes ) );
}

static void Check( bool bCondition, const char* pszName )
{
	++g_nChecks;
	if ( ! bCondition )
	{
		std::printf( "FAIL: [%s] %s\n", g_pszCase, pszName );
		++g_nFailed;
	}
}

static uint32_t Ip( uint8_t a, uint8_t b, uint8_t c, uint8_t d )
{
	const uint8_t p[ 4 ] = { a, b, c, d };
	uint32_t nIP = 0;
	std::memcpy( &nIP, p, sizeof( nIP ) );
	return nIP;
}

static Endpoint Ep( uint8_t a, uint8_t b, uint8_t c, uint8_t d, uint16_t nPort = 6346 )
{
	Endpoint oHost;
	oHost.ip = Ip( a, b, c, d );
	oHost.port = nPort;
	return oHost;
}

// The n-th test host. Every n gives another /24.
static Endpoint Host( unsigned n, uint16_t nPort = 6346 )
{
	return Ep( 11, uint8_t( ( n >> 8 ) & 0xFF ), uint8_t( n & 0xFF ), 1, nPort );
}

static Correlator Guid( uint32_t n )
{
	Correlator oGuid = {};
	std::memcpy( oGuid.bytes, &n, sizeof( n ) );
	oGuid.bytes[ 15 ] = 0xAA;
	return oGuid;
}

static void AppendIpp( std::vector< uint8_t >* pBytes, Endpoint oHost )
{
	uint8_t p[ 4 ] = {};
	std::memcpy( p, &oHost.ip, sizeof( p ) );
	pBytes->insert( pBytes->end(), p, p + 4 );
	pBytes->push_back( uint8_t( oHost.port & 0xFF ) );
	pBytes->push_back( uint8_t( oHost.port >> 8 ) );
}

// The raw GGEP items of one pong, as the packet code would hand them over.
struct ItemSet
{
	Endpoint				oNamed = Ep( 20, 0, 0, 1 );
	bool					bQK = false, bGUE = false, bIPP = false;
	std::vector< uint8_t >	pQK, pGUE, pIPP;

	void SetQK( size_t nLength, uint8_t nFill = 0x5A )
	{
		bQK = true;
		pQK.assign( nLength, nFill );
	}

	void SetIPP( size_t nEntries )
	{
		bIPP = true;
		pIPP.clear();
		for ( size_t i = 0; i < nEntries; ++i )
			AppendIpp( &pIPP, Ep( 30, 0, uint8_t( i >> 8 ), uint8_t( i + 1 ), uint16_t( 2000 + i ) ) );
	}

	// An empty item is present with no bytes; the test passes it with a null pointer.
	static PongItem Raw( bool bPresent, const std::vector< uint8_t >& pBytes )
	{
		PongItem oItem;
		oItem.bPresent = bPresent;
		oItem.pData = pBytes.empty() ? nullptr : pBytes.data();
		oItem.nLength = pBytes.size();
		return oItem;
	}

	bool Parse( Pong* pOut ) const
	{
		PongItems oItems;
		oItems.oNamed = oNamed;
		oItems.oQK = Raw( bQK, pQK );
		oItems.oGUE = Raw( bGUE, pGUE );
		oItems.oIPP = Raw( bIPP, pIPP );
		return ParsePong( oItems, pOut );
	}
};

// A pong from oSelf. nKeyFill below 0 gives a pong without a key.
static Pong MakePong( Endpoint oSelf, int nKeyFill, const std::vector< Endpoint >& pNamed = std::vector< Endpoint >() )
{
	ItemSet oSet;
	oSet.oNamed = oSelf;
	if ( nKeyFill >= 0 ) oSet.SetQK( 8, uint8_t( nKeyFill ) );
	if ( ! pNamed.empty() )
	{
		oSet.bIPP = true;
		for ( const Endpoint& oHost : pNamed ) AppendIpp( &oSet.pIPP, oHost );
	}
	Pong oPong;
	Check( oSet.Parse( &oPong ), "the test pong parses" );
	return oPong;
}

static QueryKey KeyOf( uint8_t nFill )
{
	return MakePong( Host( 1 ), nFill ).oKey;
}

// The start delay is the caller's setting, passed to Phase::Start; the tests carry it here.
struct TestLimits : Limits
{
	TimeMs		tStartDelay		= 30000;
};

struct World
{
	TestLimits	oLimits;
	HostTable	oHosts;
	HitBinding	oHits;
	TimeMs		tNow = 1000000;

	explicit World( const TestLimits& oLimit = TestLimits(), size_t nCapacity = 1024, bool bAllowAll = false )
		: oLimits( oLimit )
		, oHosts( Hooks{ bAllowAll ? &AllowAll : &Allowed, &NewGuid }, nCapacity, oLimit )
		, oHits( oLimit )
	{
	}

	void AddProven( Endpoint oHost )
	{
		oHosts.OnGuessHost( oHost, 2, tNow );
	}

	// A proven host that holds a key and has replied before, made the way the network makes
	// one: a key ping to that host alone and its key pong. The rate window is clear afterwards.
	void AddKeyed( Endpoint oHost, uint8_t nFill )
	{
		oHosts.OnGuessHost( oHost, 2, tNow );
		std::vector< uint32_t > pOthers;
		for ( const Candidate& c : oHosts.Rank( tNow ) )
			if ( c.oHost.ip != oHost.ip ) pOthers.push_back( c.oHost.ip );

		Phase oPhase;
		oPhase.Start( 0, Guid( 0 ), tNow );
		const StepInput oIn = { 0, 150, pOthers.empty() ? nullptr : pOthers.data(), pOthers.size() };
		const Action oPing = oPhase.Step( oHosts, oIn, tNow );
		Check( oPing.nKind == Action::Kind::KeyPing && oPing.oTo == oHost, "the host to key is key-pinged" );
		oPhase.OnSent( oHosts, oPing, tNow );
		Check( oHosts.OnKeyPong( oPing.oGuid, oHost.ip, MakePong( oHost, nFill ), tNow ), "its key pong matches" );
		oHosts.TakeKeyPing( oPing.oGuid, tNow );
		tNow += oLimits.tRateWindow;
	}
};

// One search's phase on a world. Step sends what the phase returns, as the caller does.
struct Run
{
	World&					w;
	Phase					oPhase;
	Correlator				oGuid;
	uint32_t				nResults = 0;
	uint32_t				nCap = 150;
	std::vector< uint32_t >	pSkip;
	std::vector< Action >	pSent;
	int						nKeyPings = 0;
	int						nQueries = 0;
	int						nFinished = 0;
	EndReason				nReason = EndReason::None;

	Run( World& world, uint32_t nId )
		: w( world ), oGuid( Guid( nId ) )
	{
		oPhase.Start( w.oLimits.tStartDelay, oGuid, w.tNow );
	}

	void Begin()
	{
		w.tNow += w.oLimits.tStartDelay;
	}

	Action Step( bool bSendOk = true )
	{
		const StepInput oIn = { nResults, nCap, pSkip.empty() ? nullptr : pSkip.data(), pSkip.size() };
		const Action oAction = oPhase.Step( w.oHosts, oIn, w.tNow );
		if ( oAction.nKind == Action::Kind::KeyPing || oAction.nKind == Action::Kind::Query )
		{
			if ( ! bSendOk )
			{
				oPhase.OnSendFailed( w.oHosts, oAction, w.tNow );
				return oAction;
			}
			oPhase.OnSent( w.oHosts, oAction, w.tNow );
			pSent.push_back( oAction );
			if ( oAction.nKind == Action::Kind::KeyPing )
			{
				++nKeyPings;
			}
			else
			{
				++nQueries;
				w.oHits.OnQuery( oGuid, oAction.oTo.ip, w.tNow );
			}
		}
		else if ( oAction.nKind == Action::Kind::Finished )
		{
			++nFinished;
			nReason = oAction.nReason;
		}
		return oAction;
	}

	bool KeyPong( const Action& oPing, const Pong& oPong )
	{
		return w.oHosts.OnKeyPong( oPing.oGuid, oPing.oTo.ip, oPong, w.tNow );
	}

	void Ack( const Action& oQuery, const Pong& oPong )
	{
		oPhase.OnPong( w.oHosts, oQuery.oTo.ip, oPong, w.tNow );
	}

	// Calls Step until it returns no action, and gives the actions it sent.
	std::vector< Action > Drain()
	{
		std::vector< Action > pActions;
		for ( int i = 0; i < 64; ++i )
		{
			const Action oAction = Step();
			if ( oAction.nKind != Action::Kind::KeyPing && oAction.nKind != Action::Kind::Query ) break;
			pActions.push_back( oAction );
		}
		return pActions;
	}
};

// Answers every key ping with a key and every query with an ack, and lets time pass when the
// phase has nothing to send, until it finishes.
static void RunAuto( Run* pRun, int nMaxSteps )
{
	for ( int i = 0; i < nMaxSteps; ++i )
	{
		const Action oAction = pRun->Step();
		if ( oAction.nKind == Action::Kind::KeyPing )
			pRun->KeyPong( oAction, MakePong( oAction.oTo, 0x11 ) );
		else if ( oAction.nKind == Action::Kind::Query )
			pRun->Ack( oAction, MakePong( oAction.oTo, -1 ) );
		else if ( oAction.nKind == Action::Kind::Finished )
			return;
		else
			pRun->w.tNow += 250;
	}
}

static const Candidate* Find( const std::vector< Candidate >& pRanked, Endpoint oHost )
{
	for ( const Candidate& c : pRanked )
		if ( c.oHost == oHost ) return &c;
	return nullptr;
}

const Candidate* Find( std::vector< Candidate >&&, Endpoint ) = delete;

// The table's view of one host at time t, copied out; false when the table holds no such host.
static bool Peek( World& w, Endpoint oHost, TimeMs t, Candidate* pOut )
{
	const std::vector< Candidate > pRanked = w.oHosts.Rank( t );
	const Candidate* pFound = Find( pRanked, oHost );
	if ( pFound ) *pOut = *pFound;
	return pFound != nullptr;
}

static bool Same( const std::vector< Action >& pActions, size_t i, Action::Kind nKind, Endpoint oHost )
{
	return i < pActions.size() && pActions[ i ].nKind == nKind && pActions[ i ].oTo == oHost;
}

static bool AllGuidsDiffer( const std::vector< Action >& pActions )
{
	for ( size_t i = 0; i < pActions.size(); ++i )
		for ( size_t j = i + 1; j < pActions.size(); ++j )
			if ( pActions[ i ].nKind == Action::Kind::KeyPing && pActions[ j ].nKind == Action::Kind::KeyPing
				&& pActions[ i ].oGuid == pActions[ j ].oGuid )
				return false;
	return true;
}

// Parsers

static void TestQkLength()
{
	Case( "a QK item of 4 to 16 bytes is a key, and any other length discards the whole pong" );
	for ( size_t nLength = 0; nLength <= 20; ++nLength )
	{
		ItemSet oSet;
		oSet.SetQK( nLength );
		oSet.SetIPP( 2 );
		Pong oPong;
		const bool bParsed = oSet.Parse( &oPong );
		const bool bValid = nLength >= 4 && nLength <= 16;
		Check( bParsed == bValid, "QK length accepted exactly from 4 to 16" );
		if ( bParsed )
		{
			Check( oPong.bHasKey && oPong.oKey.Size() == nLength, "an accepted key keeps its length" );
			Check( oPong.nNamed == 3, "an accepted pong keeps its named endpoints" );
		}
	}

	ItemSet oKeyless;
	Pong oPong;
	Check( oKeyless.Parse( &oPong ) && ! oPong.bHasKey, "a pong without QK is parsed and holds no key" );

	ItemSet oSet;
	oSet.SetQK( 16, 0x77 );
	Check( oSet.Parse( &oPong ) && oPong.oKey.Size() == 16 && oPong.oKey.Data()[ 15 ] == 0x77, "a 16-byte key is kept whole" );
}

static void TestKeyCompare()
{
	Case( "two query keys are equal only when their length and all their bytes are" );
	ItemSet oSet;
	Pong oShort, oLong;
	oSet.SetQK( 4, 0x10 );
	Check( oSet.Parse( &oShort ), "a pong with a 4-byte key parses" );
	oSet.SetQK( 8, 0x10 );
	Check( oSet.Parse( &oLong ), "a pong with an 8-byte key parses" );
	Check( oLong.oKey == KeyOf( 0x10 ) && ! ( oLong.oKey != KeyOf( 0x10 ) ), "the same 8 bytes are the same key" );
	Check( KeyOf( 0x10 ) != KeyOf( 0x20 ) && ! ( KeyOf( 0x10 ) == KeyOf( 0x20 ) ), "other bytes of the same length are another key" );
	Check( oShort.oKey != oLong.oKey, "a key and its first half are two keys" );
}

static void TestGue()
{
	Case( "GUE gives its first byte, an empty item means 0.1 and a first byte of 0 keeps the rest of the pong" );
	Pong oPong;
	ItemSet oAbsent;
	Check( oAbsent.Parse( &oPong ) && oPong.nVersion == 0, "an absent GUE leaves the version unknown" );

	ItemSet oEmpty;
	oEmpty.bGUE = true;
	Check( oEmpty.Parse( &oPong ) && oPong.nVersion == 0x01, "an empty GUE, with no pointer and no bytes, reads 0x01" );

	ItemSet oTwo;
	oTwo.bGUE = true;
	oTwo.pGUE = { 0x02, 0x1F, 0x90 };
	Check( oTwo.Parse( &oPong ) && oPong.nVersion == 0x02, "GUE reads the first byte" );
	Check( oPong.nNamed == 1 && oPong.pNamed[ 0 ] == oTwo.oNamed, "later GUE bytes are never used as a port" );

	ItemSet oZero;
	oZero.bGUE = true;
	oZero.pGUE = { 0x00 };
	oZero.SetQK( 8 );
	oZero.SetIPP( 3 );
	Check( oZero.Parse( &oPong ), "a GUE of 0 does not discard the pong" );
	Check( oPong.nVersion == 0 && oPong.bHasKey && oPong.nNamed == 4, "a GUE of 0 keeps the key and the hints" );
}

static void TestXGuess()
{
	Case( "X-Guess reads <major>.<minor> as major << 4 | minor, and anything else as 0" );
	// GUESS 0.1 and 0.2 are the published versions; GUE carries them as 0x01 and 0x02.
	Check( ParseXGuess( "0.1" ) == 0x01, "X-Guess 0.1 reads 0x01" );
	Check( ParseXGuess( "0.2" ) == 0x02, "X-Guess 0.2 reads 0x02" );
	Check( ParseXGuess( L"0.2" ) == 0x02, "a wide X-Guess 0.2 reads 0x02" );
	Check( ParseXGuess( "0.9" ) == 0x09 && ParseXGuess( "9.1" ) == 0x91, "9 is a digit in either place" );
	Check( ParseXGuess( "1.0" ) == 0x10, "the major version goes in the high nibble" );
	Check( ParseXGuess( "15.15" ) == 0xFF, "15.15 is the largest version a byte holds" );
	Check( ParseXGuess( "00.02" ) == 0x02, "leading zeros are digits like any other" );
	const char* pBad[] = { "", "0", "2", "0.", ".2", "16.0", "16.1", "0.16", "100.1", "0.2.1", "0.2 ", " 0.2",
		"0,2", "a.b", "-1.2", "+0.2", "0x1.2", "4294967312.2" };
	for ( const char* psz : pBad )
		Check( ParseXGuess( psz ) == 0, psz );
	Check( ParseXGuess( L"16.2" ) == 0, "a wide 16.2 reads 0" );
	Check( ParseXGuess( static_cast< const char* >( nullptr ) ) == 0, "a null pointer reads 0" );
}

static void TestIpp()
{
	Case( "IPP reads at most 20 whole 6-byte entries, port little-endian" );
	Pong oPong;
	ItemSet oMany;
	oMany.SetIPP( 25 );
	Check( oMany.Parse( &oPong ), "25 entries parse" );
	Check( oPong.nNamed == 21, "25 IPP entries give 20 plus the named endpoint" );
	Check( oPong.pNamed[ 0 ] == oMany.oNamed, "the named endpoint comes first" );
	Check( oPong.pNamed[ 1 ] == Ep( 30, 0, 0, 1, 2000 ) && oPong.pNamed[ 20 ] == Ep( 30, 0, 0, 20, 2019 ), "the first 20 entries are the ones read" );

	ItemSet oPort;
	oPort.bIPP = true;
	AppendIpp( &oPort.pIPP, Ep( 40, 1, 2, 3, 0x1F90 ) );
	Check( oPort.Parse( &oPong ) && oPong.nNamed == 2 && oPong.pNamed[ 1 ].port == 8080, "IPP port bytes are little-endian" );
	Check( oPong.pNamed[ 1 ].ip == Ip( 40, 1, 2, 3 ), "IPP address bytes are in network order" );

	ItemSet oRagged;
	oRagged.SetIPP( 3 );
	oRagged.SetQK( 8 );
	oRagged.pIPP.push_back( 0 );
	Check( oRagged.Parse( &oPong ), "a ragged IPP does not discard the pong" );
	Check( oPong.nNamed == 1 && oPong.bHasKey, "an IPP length that is not a multiple of 6 gives no entries" );

	ItemSet oShort;
	oShort.bIPP = true;
	oShort.pIPP.assign( 5, 1 );
	Check( oShort.Parse( &oPong ) && oPong.nNamed == 1, "an IPP of 5 bytes gives no entries" );

	ItemSet oEmpty;
	oEmpty.bIPP = true;
	Check( oEmpty.Parse( &oPong ) && oPong.nNamed == 1, "an empty IPP gives no entries" );
}

static void TestNullPayload()
{
	Case( "a null pointer carries no bytes, whatever its length says" );
	QueryKey oKey;
	Check( ! ParseQK( nullptr, 8, &oKey ), "a null pointer is no key" );
	Check( ParseGUE( nullptr, 3 ) == 0x01, "GUE reads a null pointer as an empty item" );
	Endpoint pOut[ 2 ];
	Check( ParseIPP( nullptr, 12, pOut, 2 ) == 0, "a null pointer gives no IPP entries" );
}

static void TestAbsentItems()
{
	Case( "presence is the flag, never the pointer: an absent item is ignored whatever its pointer holds" );
	const std::vector< uint8_t > pBytes( 12, 0x5A );
	PongItem oStale;
	oStale.pData = pBytes.data();
	oStale.nLength = pBytes.size();
	PongItems oItems;
	oItems.oNamed = Ep( 20, 0, 0, 1 );
	oItems.oQK = oItems.oGUE = oItems.oIPP = oStale;
	Pong oPong;
	Check( ParsePong( oItems, &oPong ), "a pong with no present item parses" );
	Check( ! oPong.bHasKey && oPong.nVersion == 0 && oPong.nNamed == 1, "no key, no version and no endpoint come of absent items" );
}

// Start and key-ping outcomes

static void TestStartDelay()
{
	Case( "a phase sends nothing before its start delay ends" );
	World w;
	w.AddProven( Host( 1 ) );
	Run r( w, 1 );
	const TimeMs t0 = w.tNow;
	Check( r.oPhase.GetState() == PhaseState::Waiting, "Start begins the wait" );
	Check( r.Step().nKind == Action::Kind::None, "nothing at the start" );
	w.tNow = t0 + w.oLimits.tStartDelay - 1;
	Check( r.Step().nKind == Action::Kind::None, "nothing 1 ms before the delay ends" );
	Check( r.oPhase.GetState() == PhaseState::Waiting, "still waiting" );
	w.tNow = t0 + w.oLimits.tStartDelay;
	Check( r.Step().nKind == Action::Kind::KeyPing, "the first action comes when the delay ends" );
	Check( r.oPhase.GetState() == PhaseState::Running, "the phase runs" );
}

static void TestResultCapAtStart()
{
	Case( "a search at the result cap when the delay ends finishes with ResultCap and sends nothing" );
	World w;
	w.AddProven( Host( 1 ) );
	Run r( w, 1 );
	r.nResults = r.nCap;
	Check( r.Step().nKind == Action::Kind::None, "the cap does not end the phase during the delay" );
	Check( r.oPhase.GetState() == PhaseState::Waiting, "still waiting at the cap" );
	r.Begin();
	const Action oAction = r.Step();
	Check( oAction.nKind == Action::Kind::Finished && oAction.nReason == EndReason::ResultCap, "Finished(ResultCap) when the delay ends" );
	Check( r.pSent.empty(), "no send" );
	for ( int i = 0; i < 3; ++i ) r.Step();
	Check( r.nFinished == 1, "Finished is returned once" );
	Check( r.oPhase.GetState() == PhaseState::Finished, "the phase is finished" );
}

static void TestSecondStart()
{
	Case( "a second Start begins no phase" );
	World w;
	w.AddProven( Host( 1 ) );
	Run r( w, 1 );
	const TimeMs t0 = w.tNow;
	w.tNow = t0 + 10 * kSec;
	r.oPhase.Start( w.oLimits.tStartDelay, Guid( 2 ), w.tNow );
	w.tNow = t0 + w.oLimits.tStartDelay;
	Check( r.Step().nKind == Action::Kind::KeyPing, "a Start while waiting does not move the delay" );
	r.oPhase.Start( w.oLimits.tStartDelay, Guid( 3 ), w.tNow );
	Check( r.oPhase.GetState() == PhaseState::Running, "a Start while running changes nothing" );
	r.oPhase.End( w.oHosts );
	Check( r.oPhase.GetState() == PhaseState::Finished, "End finishes the phase" );
	r.oPhase.Start( w.oLimits.tStartDelay, Guid( 4 ), w.tNow );
	Check( r.oPhase.GetState() == PhaseState::Finished, "a Start after the end begins no phase" );
	Check( r.Step().nKind == Action::Kind::None, "a finished phase sends nothing" );
}

static void TestKeyed()
{
	Case( "a key pong frees the key-ping slot at once and the phase then queries with the key" );
	World w;
	const Endpoint A = Host( 1 );
	w.AddProven( A );
	Run r( w, 1 );
	r.Begin();
	const Action oPing = r.Step();
	Check( oPing.nKind == Action::Kind::KeyPing && oPing.oTo == A, "an unkeyed proven host gets a key ping" );
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 1, "the key ping is pending" );
	Check( r.KeyPong( oPing, MakePong( A, 0x11 ) ), "the key pong matches the key ping" );
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 0, "the slot is free before the phase steps again" );
	const Action oQuery = r.Step();
	Check( oQuery.nKind == Action::Kind::Query && oQuery.oTo == A, "the keyed host gets a query" );
	Check( oQuery.oKey == KeyOf( 0x11 ), "the query carries the key from the pong" );
}

static void TestNoReplyCount()
{
	Case( "each expired key ping adds one to the no-reply count and any reply resets it" );
	TestLimits l;
	l.nAlpha = 1;
	l.nNoReply = 3;
	World w( l );
	for ( unsigned i = 1; i <= 6; ++i )
	{
		w.AddProven( Host( i ) );
		w.tNow += 1;
	}
	Run r( w, 1 );
	r.Begin();
	Check( r.Step().nKind == Action::Kind::KeyPing, "first key ping" );
	w.tNow += 35 * kSec;
	Check( r.Step().nKind == Action::Kind::KeyPing, "one expired key ping does not stop the phase" );
	w.tNow += 35 * kSec;
	const Action oThird = r.Step();
	Check( oThird.nKind == Action::Kind::KeyPing, "two expired key pings do not stop the phase" );
	Check( r.KeyPong( oThird, MakePong( oThird.oTo, 0x11 ) ), "the third key ping is answered" );
	const Action oQuery = r.Step();
	Check( oQuery.nKind == Action::Kind::Query && oQuery.oTo == oThird.oTo, "the answered host is queried" );

	w.tNow += 35 * kSec;
	Check( r.Step().nKind == Action::Kind::KeyPing, "the timed-out query is the first of a new count" );
	w.tNow += 35 * kSec;
	Check( r.Step().nKind == Action::Kind::KeyPing, "the second timeout after the reply does not stop the phase" );
	w.tNow += 35 * kSec;
	const Action oEnd = r.Step();
	Check( oEnd.nKind == Action::Kind::Finished && oEnd.nReason == EndReason::NoReplies, "the third timeout in a row ends the phase" );
	Check( r.nFinished == 1, "NoReplies once" );
}

static void TestAckResetsNoReplyCount()
{
	Case( "a query reply resets the no-reply count" );
	TestLimits l;
	l.tStartDelay = 0;
	l.nAlpha = 1;
	l.nNoReply = 3;
	World w( l );
	for ( unsigned i = 1; i <= 4; ++i )
	{
		w.AddProven( Host( 10 + i ) );
		w.tNow += 1;
	}
	for ( unsigned i = 1; i <= 3; ++i )
	{
		w.AddKeyed( Host( i ), 0x10 );
		w.tNow += 1;
	}
	Run r( w, 1 );
	Check( r.Step().nKind == Action::Kind::Query, "first query" );
	w.tNow += 35 * kSec;
	Check( r.Step().nKind == Action::Kind::Query, "second query after one timeout" );
	w.tNow += 35 * kSec;
	const Action oThird = r.Step();
	Check( oThird.nKind == Action::Kind::Query, "third query after two timeouts" );
	r.Ack( oThird, MakePong( oThird.oTo, -1 ) );
	Check( r.Step().nKind == Action::Kind::KeyPing, "a key ping after the ack" );
	w.tNow += 35 * kSec;
	Check( r.Step().nKind == Action::Kind::KeyPing, "one timeout after the ack does not stop the phase" );
	w.tNow += 35 * kSec;
	Check( r.Step().nKind == Action::Kind::KeyPing, "two timeouts after the ack do not stop it" );
	w.tNow += 35 * kSec;
	const Action oEnd = r.Step();
	Check( oEnd.nKind == Action::Kind::Finished && oEnd.nReason == EndReason::NoReplies, "the third timeout after the ack ends it" );
}

static void TestNotGuess()
{
	Case( "a key-ping reply without QK frees the slot, counts no timeout and marks the IP not GUESS for 300 s" );
	TestLimits l;
	l.tStartDelay = 0;
	l.nNoReply = 1;
	World w( l );
	const Endpoint A = Host( 1 );
	w.AddProven( A );
	Run r( w, 1 );
	const TimeMs t0 = w.tNow;
	const Action oPing = r.Step();
	Check( oPing.nKind == Action::Kind::KeyPing, "key ping to the host" );
	Check( r.KeyPong( oPing, MakePong( A, -1, { Host( 90 ) } ) ), "the keyless pong matches" );
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 0, "the slot is free" );
	Check( w.oHosts.GetHintCount() == 0, "a not-GUESS reply adds no hints" );
	const Action oNext = r.Step();
	Check( oNext.nKind == Action::Kind::Finished && oNext.nReason == EndReason::NoHosts, "the reply is no timeout and the host is done for the phase" );

	w.tNow = t0 + 300 * kSec - 1;
	Run r2( w, 2 );
	Check( r2.Step().nKind == Action::Kind::Finished && r2.nReason == EndReason::NoHosts, "no key ping to the IP during the 300 s" );
	w.tNow = t0 + 300 * kSec;
	Run r3( w, 3 );
	Check( r3.Step().nKind == Action::Kind::KeyPing, "a key ping goes out again after 300 s" );
}

static void TestEmptyQkDiscardsPong()
{
	Case( "an empty QK, present with no bytes, discards the whole pong: no not-GUESS mark, no ack, no hints" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	const Endpoint A = Host( 1 );
	w.AddProven( A );
	Run r( w, 1 );
	const TimeMs t0 = w.tNow;
	const Action oPing = r.Step();
	Check( oPing.nKind == Action::Kind::KeyPing && oPing.oTo == A, "key ping to the host" );
	ItemSet oKeyPong;
	oKeyPong.oNamed = A;
	oKeyPong.bQK = true;
	oKeyPong.SetIPP( 2 );
	Pong oPong;
	Check( ! oKeyPong.Parse( &oPong ), "the pong is discarded" );
	if ( oKeyPong.Parse( &oPong ) ) r.KeyPong( oPing, oPong );
	Check( w.oHosts.GetHintCount() == 0, "none of its endpoints became a hint" );
	w.tNow = t0 + 60 * kSec;
	Run r2( w, 2 );
	Check( r2.Step().nKind == Action::Kind::KeyPing, "a key ping goes out when the 60 s interval ends, not after 300 s" );

	World w2( l );
	const Endpoint Q = Host( 2 );
	w2.AddKeyed( Q, 0x22 );
	Run q( w2, 3 );
	const Action oQuery = q.Step();
	Check( oQuery.nKind == Action::Kind::Query && oQuery.oTo == Q, "a query to the keyed host" );
	ItemSet oReply;
	oReply.oNamed = Q;
	oReply.bQK = true;
	oReply.SetIPP( 3 );
	Check( ! oReply.Parse( &oPong ), "an empty QK discards a query reply" );
	if ( oReply.Parse( &oPong ) ) q.Ack( oQuery, oPong );
	Check( w2.oHosts.GetHintCount() == 0, "no ack: none of its endpoints became a hint" );
	Check( q.oPhase.HasPending(), "the query is still in flight" );
	w2.tNow += 10 * kSec;
	q.Ack( oQuery, MakePong( Q, -1, { Host( 60 ), Host( 61 ) } ) );
	Check( w2.oHosts.GetHintCount() == 2 && ! q.oPhase.HasPending(), "the IP stays open: its real reply is matched" );
}

static void TestPendingKeyPing()
{
	Case( "a pending key ping stays until it settles, expires once, and a gone GUID counts no timeout" );
	TestLimits l;
	l.tStartDelay = 0;
	l.tKeyPingGap = 0;
	World w( l );
	const Endpoint H = Host( 1 );
	w.AddProven( H );
	const TimeMs t = w.tNow;
	Run r( w, 1 );
	const Action oSent = r.Step();
	Check( oSent.nKind == Action::Kind::KeyPing && oSent.oTo == H, "a key ping to the host" );
	const Correlator g = oSent.oGuid;
	Check( w.oHosts.TakeKeyPing( g, t + 10 * kSec ) == KeyPingOutcome::Pending, "Pending at 10 s" );
	Check( w.oHosts.TakeKeyPing( g, t + 20 * kSec ) == KeyPingOutcome::Pending, "Pending keeps the key ping" );
	Check( w.oHosts.PendingKeyPings( t + 20 * kSec ) == 1, "it still holds its slot" );
	Check( w.oHosts.TakeKeyPing( g, t + 35 * kSec ) == KeyPingOutcome::Expired, "Expired at 35 s" );
	Check( w.oHosts.PendingKeyPings( t + 35 * kSec ) == 0, "an expired key ping holds no slot" );
	Check( w.oHosts.TakeKeyPing( g, t + 35 * kSec ) == KeyPingOutcome::Expired, "a GUID that is gone reads as Expired" );
	Check( w.oHosts.TakeKeyPing( g, t + 36 * kSec ) == KeyPingOutcome::Expired, "and keeps reading so" );

	const Candidate* pBefore = nullptr;
	std::vector< Candidate > pRanked = w.oHosts.Rank( t + 35 * kSec + 9999 );
	pBefore = Find( pRanked, H );
	Check( pBefore && pBefore->nGate == Gate::Wait, "one timeout makes the IP wait 10 s from the expiry" );
	pRanked = w.oHosts.Rank( t + 35 * kSec + 10000 );
	pBefore = Find( pRanked, H );
	Check( pBefore && pBefore->nGate == Gate::Ready, "exactly one timeout was counted" );

	const TimeMs t2 = t + 100 * kSec;
	w.tNow = t2;
	Run r2( w, 2 );
	const Action oSecond = r2.Step();
	Check( oSecond.nKind == Action::Kind::KeyPing && oSecond.oTo == H, "the next key ping goes out once the back-off has passed" );
	const Correlator g2 = oSecond.oGuid;
	Check( w.oHosts.OnKeyPong( g2, H.ip, MakePong( H, 0x44 ), t2 + kSec ), "the key pong settles it" );
	Check( w.oHosts.TakeKeyPing( g2, t2 + 2 * kSec ) == KeyPingOutcome::Keyed, "Keyed is handed out" );
	Check( w.oHosts.TakeKeyPing( g2, t2 + 2 * kSec ) == KeyPingOutcome::Expired, "once" );
}

static void TestSettledKeep()
{
	Case( "a settled key ping is kept for 120 s" );
	TestLimits l;
	l.tStartDelay = 0;
	for ( int i = 0; i < 2; ++i )
	{
		World w( l );
		w.AddProven( Host( 1 ) );
		Run r( w, 1 );
		const Action oPing = r.Step();
		Check( r.KeyPong( oPing, MakePong( oPing.oTo, 0x11 ) ), "the key ping is answered" );
		const KeyPingOutcome nOutcome = w.oHosts.TakeKeyPing( oPing.oGuid, w.tNow + 120 * kSec - 1 + i );
		Check( nOutcome == ( i == 0 ? KeyPingOutcome::Keyed : KeyPingOutcome::Expired ),
			i == 0 ? "Keyed just before 120 s" : "gone, which reads as Expired, at 120 s" );
	}
}

static void TestUnansweredIsClosed()
{
	Case( "an IP whose key ping got no answer is not tried again in the phase" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	w.AddProven( Host( 1 ) );
	Run r( w, 1 );
	Check( r.Step().nKind == Action::Kind::KeyPing, "the only host is key-pinged" );
	w.tNow += 35 * kSec;
	Check( r.Step().nKind == Action::Kind::Finished && r.nReason == EndReason::NoHosts, "after the timeout no host is left to wait for" );
}

static void TestStrayReplies()
{
	Case( "a pong changes GUESS state only when its GUID and IP match a pending RPC under 35 s old" );
	World w;
	const Endpoint H = Host( 1 ), O = Host( 2 ), L = Host( 3 );
	w.AddProven( H );
	w.AddProven( L );
	const Pong oKeyPong = MakePong( H, 0x11, { Host( 50 ) } );
	Run r( w, 1 );
	r.Begin();
	const TimeMs t = w.tNow;
	const Action oFirst = r.Step(), oOther = r.Step();
	Check( oFirst.nKind == Action::Kind::KeyPing && oOther.nKind == Action::Kind::KeyPing, "a key ping to each proven host" );
	const Action oPingH = oFirst.oTo == H ? oFirst : oOther;
	const Action oPingL = oFirst.oTo == H ? oOther : oFirst;
	Check( oPingH.oTo == H && oPingL.oTo == L, "one went to each" );

	Check( ! w.oHosts.OnKeyPong( Guid( 902 ), H.ip, oKeyPong, t + kSec ), "a pong with another GUID changes nothing" );
	Check( ! w.oHosts.OnKeyPong( oPingH.oGuid, O.ip, oKeyPong, t + kSec ), "the right GUID from another IP changes nothing" );
	std::vector< Candidate > pRanked = w.oHosts.Rank( t + kSec );
	Check( Find( pRanked, H ) && ! Find( pRanked, H )->bKeyed && w.oHosts.GetHintCount() == 0, "no key and no hint came of them" );
	Check( w.oHosts.OnKeyPong( oPingH.oGuid, H.ip, oKeyPong, t + 35 * kSec - 1 ), "the right GUID and IP under 35 s old match" );
	Check( w.oHosts.GetHintCount() == 1, "its named endpoint became a hint" );

	const Pong oLatePong = MakePong( L, 0x12, { Host( 51 ) } );
	Check( ! w.oHosts.OnKeyPong( oPingL.oGuid, L.ip, oLatePong, t + 35 * kSec ), "a key pong 35 s after its send changes nothing" );
	pRanked = w.oHosts.Rank( t + 35 * kSec );
	Check( Find( pRanked, L ) && ! Find( pRanked, L )->bKeyed && w.oHosts.GetHintCount() == 1, "a late key pong stores no key and no hint" );
}

static void TestStrayQueryReplies()
{
	Case( "a query reply counts only for the pending query to its IP, under 35 s old" );
	World w;
	const Endpoint Q = Host( 1 ), P = Host( 2 ), O = Host( 3 );
	w.AddKeyed( Q, 0x22 );
	w.AddProven( P );
	Run r( w, 1 );
	r.Begin();
	const Action oQuery = r.Step();
	Check( oQuery.nKind == Action::Kind::Query && oQuery.oTo == Q, "a query to the keyed host" );
	const TimeMs tSent = w.tNow;
	const Pong oAck = MakePong( Q, -1, { Host( 60 ), Host( 61 ) } );

	r.oPhase.OnPong( w.oHosts, O.ip, oAck, w.tNow );
	Check( w.oHosts.GetHintCount() == 0, "a reply from an IP with no query changes nothing" );
	w.tNow = tSent + 35 * kSec;
	r.oPhase.OnPong( w.oHosts, Q.ip, oAck, w.tNow );
	Check( w.oHosts.GetHintCount() == 0, "a reply 35 s after the query changes nothing" );
	r.Step();
	Candidate oQ;
	Check( Peek( w, Q, w.tNow, &oQ ) && oQ.nGate == Gate::Wait, "the late reply did not answer it: the query timed out" );

	World w2;
	w2.AddProven( P );
	Run r2( w2, 2 );
	r2.Begin();
	const Action oPing = r2.Step();
	Check( oPing.nKind == Action::Kind::KeyPing, "a key ping to the proven host" );
	r2.oPhase.OnPong( w2.oHosts, P.ip, MakePong( P, 0x23, { Host( 62 ) } ), w2.tNow );
	Check( w2.oHosts.GetHintCount() == 0, "a reply with the search GUID does not answer a key ping" );
	Check( w2.oHosts.PendingKeyPings( w2.tNow ) == 1, "the key ping is still pending" );
}

static void TestKeyUnderDestination()
{
	Case( "a key pong stores the key under the endpoint the key ping went to" );
	World w;
	const Endpoint H = Host( 1, 6346 );
	w.AddProven( H );
	Run r( w, 1 );
	r.Begin();
	const Action oPing = r.Step();
	Check( r.KeyPong( oPing, MakePong( Host( 1, 7000 ), 0x21 ) ), "a pong that names another port of the IP matches" );
	std::vector< Candidate > pRanked = w.oHosts.Rank( w.tNow );
	Check( pRanked.size() == 1 && pRanked[ 0 ].oHost == H, "the table holds one endpoint for the IP, the one pinged" );
	Check( pRanked[ 0 ].bKeyed && pRanked[ 0 ].oKey == KeyOf( 0x21 ), "it holds the key" );
	const Action oQuery = r.Step();
	Check( oQuery.nKind == Action::Kind::Query && oQuery.oTo == H, "the query goes to the endpoint pinged" );
}

static void TestBadKey()
{
	Case( "a bad key gets one retry with the new key and adds its IPP as hints, a second drops the IP" );
	World w;
	const Endpoint H = Host( 1 );
	w.AddKeyed( H, 0x10 );
	Run r( w, 1 );
	r.Begin();
	const Action oFirst = r.Step();
	Check( oFirst.nKind == Action::Kind::Query && oFirst.oKey == KeyOf( 0x10 ), "the first query uses the stored key" );
	r.Ack( oFirst, MakePong( H, 0x20, { Host( 70 ), Host( 71 ) } ) );
	Check( w.oHosts.GetHintCount() == 2, "the bad-key reply adds its IPP as hints" );
	const Action oRetry = r.Step();
	Check( oRetry.nKind == Action::Kind::Query && oRetry.oTo == H && oRetry.oKey == KeyOf( 0x20 ), "one retry with the new key" );
	r.Ack( oRetry, MakePong( H, 0x30, { Host( 72 ) } ) );
	Check( w.oHosts.GetHintCount() == 3, "the second bad key adds its hints too" );

	std::vector< Action > pLater = r.Drain();
	bool bToHost = false;
	for ( const Action& oAction : pLater ) bToHost = bToHost || oAction.oTo.ip == H.ip;
	Check( ! pLater.empty() && ! bToHost, "nothing more goes to the IP in the phase" );
	Check( r.nQueries == 2, "the host got exactly two queries" );
	Candidate oHost;
	Check( Peek( w, H, w.tNow, &oHost ) && oHost.bKeyed && oHost.oKey == KeyOf( 0x30 ), "the second key is stored for later phases" );
}

static void TestSelfNamedHint()
{
	Case( "the address in a reply's own header becomes a hint like those of its IPP" );
	World w;
	const Endpoint H = Host( 1 ), N = Host( 90 );
	w.AddKeyed( H, 0x10 );
	Run r( w, 1 );
	r.Begin();
	r.Ack( r.Step(), MakePong( N, -1 ) );
	Candidate oHint;
	Check( w.oHosts.GetHintCount() == 1 && Peek( w, N, w.tNow, &oHint ) && ! oHint.bProven, "the named address is a hint" );
}

static void TestAckNoRetry()
{
	Case( "a query reply without a key is an ack: the host is not queried again and its named hosts become hints" );
	World w;
	const Endpoint H = Host( 1 );
	w.AddKeyed( H, 0x10 );
	Run r( w, 1 );
	r.Begin();
	const Action oQuery = r.Step();
	r.Ack( oQuery, MakePong( H, -1, { Host( 80 ) } ) );
	Check( w.oHosts.GetHintCount() == 1, "the named host is a hint" );
	for ( const Action& oAction : r.Drain() )
		Check( oAction.oTo.ip != H.ip, "no second query to an acked host" );
	Check( r.nQueries == 1, "one query" );
}

// Key pings: GUIDs, slots, intervals

static void TestAlpha()
{
	Case( "a phase has at most 5 RPCs in flight, whatever the send rate" );
	World w;
	for ( unsigned i = 1; i <= 8; ++i )
		w.AddKeyed( Host( i ), 0x10 );
	Run r( w, 1 );
	r.Begin();
	std::vector< Action > pQueries;
	for ( int i = 0; i < 5; ++i )
	{
		const Action oAction = r.Step();
		Check( oAction.nKind == Action::Kind::Query, "a query while slots are free" );
		pQueries.push_back( oAction );
		w.tNow += 300;
	}
	Check( r.Step().nKind == Action::Kind::None, "no sixth RPC in flight" );
	w.tNow += 20 * kSec;
	Check( r.Step().nKind == Action::Kind::None, "the slots stay taken until a reply or a timeout" );
	r.Ack( pQueries[ 0 ], MakePong( pQueries[ 0 ].oTo, -1 ) );
	Check( r.Step().nKind == Action::Kind::Query, "a reply frees a slot" );
}

static void TestKeyPingSlots()
{
	Case( "at most 32 key pings are pending process-wide, each with a GUID no other key ping has" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	for ( unsigned i = 1; i <= 60; ++i )
		w.AddProven( Host( i ) );
	std::vector< Action > pAll;
	for ( uint32_t i = 0; i < 16; ++i )
	{
		Run oSearch( w, 100 + i );
		for ( const Action& oAction : oSearch.Drain() ) pAll.push_back( oAction );
		w.tNow += kSec;
	}
	Check( pAll.size() == 32, "16 phases send 2 key pings each to unproven hosts" );
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 32, "32 key pings are pending" );
	Check( AllGuidsDiffer( pAll ), "every key ping has its own GUID" );

	Run r( w, 200 );
	Check( r.Step().nKind == Action::Kind::None, "the 33rd key ping waits" );
	Check( r.oPhase.GetState() == PhaseState::Running, "and the phase waits rather than ends" );
}

static void TestSlotsFreedWithoutSteps()
{
	Case( "a phase that stops stepping holds no key-ping slot 35 s after its last key ping" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	for ( unsigned i = 1; i <= 60; ++i )
		w.AddProven( Host( i ) );
	for ( uint32_t i = 0; i < 16; ++i )
	{
		Run oSearch( w, 100 + i );
		oSearch.Drain();
		w.tNow += kSec;
	}
	const TimeMs tLast = w.tNow - kSec;
	Check( w.oHosts.PendingKeyPings( tLast ) == 32, "the slots are full" );
	w.tNow = tLast + 35 * kSec;
	Run r( w, 200 );
	Check( r.Step().nKind == Action::Kind::KeyPing, "another search sends a key ping at once" );
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 1, "the silent phases' key pings expired on the table's clock" );
}

static void TestRepeatedGuid()
{
	Case( "a key ping GUID is drawn at most 4 times and never equals a pending one or the search GUID" );
	World w;
	for ( unsigned i = 1; i <= 4; ++i )
		w.AddProven( Host( i ) );
	Run r( w, 1 );
	r.Begin();
	const Action oFirst = r.Step();
	Check( oFirst.nKind == Action::Kind::KeyPing, "the first key ping goes out" );

	g_bRepeatGuid = true;
	g_nGuidDraws = 0;
	g_nAllowedCalls = 0;
	Check( r.Step().nKind == Action::Kind::None, "a GUID that repeats a pending key ping's makes the key ping wait" );
	Check( g_nGuidDraws == 4, "after exactly 4 draws" );
	Check( g_nAllowedCalls == 0, "a failed draw costs no destination hook call" );
	Check( r.pSent.size() == 1, "nothing was sent" );

	g_oLastGuid = r.oGuid;
	g_nGuidDraws = 0;
	Check( r.Step().nKind == Action::Kind::None && g_nGuidDraws == 4, "the search's own GUESS GUID is refused too" );

	g_bRepeatGuid = false;
	const Action oSecond = r.Step();
	Check( oSecond.nKind == Action::Kind::KeyPing && oSecond.oGuid != oFirst.oGuid, "the next step draws a fresh GUID" );
}

static void TestKeyPingGap()
{
	Case( "one key ping goes to an IP per 60 s, process-wide, even when its phase ended" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	w.AddProven( Host( 1 ) );
	Run a( w, 1 );
	const TimeMs t = w.tNow;
	Check( a.Step().nKind == Action::Kind::KeyPing, "phase A pings the host" );
	a.oPhase.End( w.oHosts );
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 0, "ending the phase frees the slot" );

	w.tNow = t + 30 * kSec;
	Run b( w, 2 );
	Check( b.Step().nKind == Action::Kind::None && b.oPhase.GetState() == PhaseState::Running, "phase B waits for the interval" );
	w.tNow = t + 60 * kSec - 1;
	Check( b.Step().nKind == Action::Kind::None, "still waiting 1 ms before it passes" );
	w.tNow = t + 60 * kSec;
	Check( b.Step().nKind == Action::Kind::KeyPing, "a key ping goes out when 60 s have passed" );
}

// The earliest time the next key ping may go to an IP whose key ping sent at tSent has timed
// out as the nTimeouts-th in a row. The back-off stops doubling after 20 timeouts.
static TimeMs NextKeyPingAt( TimeMs tSent, unsigned nTimeouts )
{
	const TimeMs tBackoff = tSent + 35 * kSec + ( ( 5 * kSec ) << (std::min)( nTimeouts, 20u ) );
	return (std::max)( tBackoff, tSent + 60 * kSec );
}

static void TestIpTimeoutsAndSkip()
{
	Case( "an IP backs off 5 x 2^n s after n consecutive timeouts and is skipped for 1 h after the 5th" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	w.AddProven( Host( 1 ) );

	TimeMs tReady = w.tNow;
	TimeMs tSent = 0;
	for ( unsigned n = 1; n <= 5; ++n )
	{
		if ( n > 1 ) w.tNow = tReady - 1;
		Run r( w, 10 + n );
		if ( n > 1 )
		{
			Check( r.Step().nKind == Action::Kind::None && r.oPhase.GetState() == PhaseState::Running, "the IP waits until its time" );
			w.tNow = tReady;
		}
		Check( r.Step().nKind == Action::Kind::KeyPing, "the key ping goes out at the earliest allowed time" );
		tSent = w.tNow;
		tReady = NextKeyPingAt( tSent, n );
	}

	const TimeMs tLast = tSent + 35 * kSec;
	w.tNow = tLast + 3600 * kSec - 1;
	Run skipped( w, 30 );
	const Action oSkipped = skipped.Step();
	Check( oSkipped.nKind == Action::Kind::Finished && oSkipped.nReason == EndReason::NoHosts, "after 5 timeouts the IP is skipped for 1 h" );
	w.tNow = tLast + 3600 * kSec;
	Run again( w, 31 );
	Check( again.Step().nKind == Action::Kind::KeyPing, "and tried again 1 h after the last timeout" );
}

static void TestReplyResetsTimeouts()
{
	Case( "a reply resets an IP's consecutive timeouts" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	const Endpoint H = Host( 1 );
	w.AddProven( H );

	TimeMs tReady = w.tNow;
	for ( unsigned n = 1; n <= 4; ++n )
	{
		w.tNow = tReady;
		Run r( w, 10 + n );
		Check( r.Step().nKind == Action::Kind::KeyPing, "a key ping that goes unanswered" );
		tReady = NextKeyPingAt( w.tNow, n );
	}
	w.tNow = tReady;
	Run answered( w, 20 );
	const Action oPing = answered.Step();
	Check( oPing.nKind == Action::Kind::KeyPing, "the fifth key ping goes out" );
	Check( answered.KeyPong( oPing, MakePong( H, 0x11 ) ), "and is answered" );

	// The key is unusable once it is older than its lifetime, so the host is key-pinged again.
	w.tNow += w.oLimits.tKeyLifetime;
	Run again( w, 21 );
	Check( again.Step().nKind == Action::Kind::KeyPing, "a key ping goes out after the key lapses" );
	w.tNow += 60 * kSec;
	Run last( w, 22 );
	Check( last.Step().nKind == Action::Kind::KeyPing, "one timeout after the reply waits only the 60 s interval" );
}

static void TestReplyAfterTimeout()
{
	Case( "a reply releases its IP at once, also right after a timeout of another phase" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	const Endpoint H = Host( 1 );
	w.AddKeyed( H, 0x10 );
	Run a( w, 1 ), b( w, 2 );
	Check( a.Step().nKind == Action::Kind::Query, "one phase queries the host" );
	w.tNow += 2 * kSec;
	const Action oSecond = b.Step();
	Check( oSecond.nKind == Action::Kind::Query, "another does 2 s later" );
	w.tNow += 33 * kSec;
	a.Step();
	Candidate oHost;
	Check( Peek( w, H, w.tNow, &oHost ) && oHost.nGate == Gate::Wait, "the first query timed out" );
	w.tNow += kSec;
	b.Ack( oSecond, MakePong( H, -1 ) );
	Check( Peek( w, H, w.tNow, &oHost ) && oHost.nGate == Gate::Ready, "the answer to the second ends the wait" );
}

static void TestNotGuessResetsTimeouts()
{
	Case( "a not-GUESS reply is no timeout: it resets an IP's consecutive timeouts, which then count from 0" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	const Endpoint H = Host( 1 );
	w.AddProven( H );

	TimeMs tReady = w.tNow;
	for ( unsigned n = 1; n <= 4; ++n )
	{
		w.tNow = tReady;
		Run r( w, 10 + n );
		Check( r.Step().nKind == Action::Kind::KeyPing, "a key ping that goes unanswered" );
		tReady = NextKeyPingAt( w.tNow, n );
	}
	w.tNow = tReady;
	Run oReplied( w, 20 );
	const Action oPing = oReplied.Step();
	Check( oPing.nKind == Action::Kind::KeyPing, "the fifth key ping goes out" );
	Check( oReplied.KeyPong( oPing, MakePong( H, -1 ) ), "and its reply has no QK" );
	const TimeMs tMark = w.tNow;

	w.tNow = tMark + 300 * kSec - 1;
	Run oEarly( w, 21 );
	const Action oNone = oEarly.Step();
	Check( oNone.nKind == Action::Kind::Finished && oNone.nReason == EndReason::NoHosts, "no key ping during the 300 s" );
	w.tNow = tMark + 300 * kSec;
	tReady = w.tNow;
	for ( unsigned n = 1; n <= 4; ++n )
	{
		if ( n > 1 )
		{
			w.tNow = tReady - 1;
			Run oWaiting( w, 30 + n );
			Check( oWaiting.Step().nKind == Action::Kind::None && oWaiting.oPhase.GetState() == PhaseState::Running, "the IP waits until its time" );
			w.tNow = tReady;
		}
		Run r( w, 40 + n );
		Check( r.Step().nKind == Action::Kind::KeyPing, "a key ping goes out at the earliest allowed time, the count starting from 0" );
		tReady = NextKeyPingAt( w.tNow, n );
	}
}

static void TestBackoffClamp()
{
	Case( "the back-off stops doubling after 20 timeouts, whatever the skip limit" );
	TestLimits l;
	l.tStartDelay = 0;
	l.nSkipTimeouts = 1000;
	World w( l );
	w.AddProven( Host( 1 ) );

	bool bWaits = true, bSends = true;
	TimeMs tReady = w.tNow;
	for ( unsigned n = 1; n <= 70; ++n )
	{
		if ( n > 1 )
		{
			w.tNow = tReady - 1;
			Run oWaiting( w, 1000 + n );
			bWaits = bWaits && oWaiting.Step().nKind == Action::Kind::None;
			w.tNow = tReady;
		}
		Run r( w, n );
		bSends = bSends && r.Step().nKind == Action::Kind::KeyPing;
		tReady = NextKeyPingAt( w.tNow, n );
	}
	Check( bWaits, "the IP waits until its time after each of 70 timeouts" );
	Check( bSends, "and a key ping goes out at that time" );
}

static void TestKeyLifetime()
{
	Case( "a key is usable for 86000 s" );
	World w;
	const Endpoint H = Host( 1 );
	const TimeMs t = w.tNow;
	w.AddKeyed( H, 0x10 );
	Candidate oHost;
	Check( Peek( w, H, t + 86000 * kSec - 1, &oHost ) && oHost.bKeyed, "usable 1 ms before its lifetime ends" );
	Check( Peek( w, H, t + 86000 * kSec, &oHost ) && ! oHost.bKeyed, "unusable when the lifetime ends" );
}

// Hosts: proof, hints, quota

static void TestOnlyOwnWordProves()
{
	Case( "only a handshake, the host's own pong or a reply proves a host, and a hint gets a key ping" );
	World w;
	const Endpoint A = Host( 1 ), B = Host( 2 ), C = Host( 3 );
	w.oHosts.OnGuessHost( A, 2, w.tNow );
	w.oHosts.OnGuessHint( B, w.tNow );
	Check( w.oHosts.GetProvenCount() == 1 && w.oHosts.GetHintCount() == 1, "one proven host and one hint" );
	Check( MakePong( A, 0x11, { C } ).nNamed == 2, "the pong names C" );
	Run r0( w, 9 );
	r0.Begin();
	const Action oProven = r0.Step();
	Check( oProven.nKind == Action::Kind::KeyPing && oProven.oTo == A, "the proven host is key-pinged before the hint" );
	r0.KeyPong( oProven, MakePong( A, 0x11, { C } ) );
	Check( w.oHosts.GetProvenCount() == 1 && w.oHosts.GetHintCount() == 2, "an address named in a pong is a hint" );

	World w2;
	w2.oHosts.OnGuessHint( B, w2.tNow );
	Run r( w2, 1 );
	r.Begin();
	const Action oPing = r.Step();
	Check( oPing.nKind == Action::Kind::KeyPing && oPing.oTo == B, "a hint gets a key ping, not a query" );
	Check( r.KeyPong( oPing, MakePong( B, 0x11 ) ), "its reply proves it" );
	Check( w2.oHosts.GetProvenCount() == 1 && w2.oHosts.GetHintCount() == 0, "the hint is now proven" );
	const Action oQuery = r.Step();
	Check( oQuery.nKind == Action::Kind::Query && oQuery.oTo == B, "and only then gets a query" );
}

static void TestHostOrder()
{
	Case( "a phase takes a usable key first, then proven hosts, then hints, newest first" );
	TestLimits l;
	l.nAlphaUnproven = 5;
	World w( l );
	const Endpoint K = Host( 1 ), P = Host( 2 ), H1 = Host( 3 ), H2 = Host( 4 );
	w.AddKeyed( K, 0x10 );
	w.tNow += 10;
	w.AddProven( P );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H1, w.tNow );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H2, w.tNow );
	Run r( w, 1 );
	r.Begin();
	const std::vector< Action > pActions = r.Drain();
	Check( pActions.size() == 4, "all four hosts get an action" );
	Check( Same( pActions, 0, Action::Kind::Query, K ), "first the keyed host, with a query" );
	Check( Same( pActions, 1, Action::Kind::KeyPing, P ), "then the proven host without a key" );
	Check( Same( pActions, 2, Action::Kind::KeyPing, H2 ), "then the newest hint" );
	Check( Same( pActions, 3, Action::Kind::KeyPing, H1 ), "then the older hint" );
}

static void TestOrderIgnoresAddress()
{
	Case( "hosts are ordered by state, then age, whatever their address" );
	World w;
	const Endpoint P1 = Host( 3 ), P2 = Host( 4 ), H = Host( 1 );
	w.AddProven( P1 );
	w.tNow += 10;
	w.AddProven( P2 );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H, w.tNow );
	const std::vector< Candidate > pRanked = w.oHosts.Rank( w.tNow );
	Check( pRanked.size() == 3 && pRanked[ 0 ].oHost == P2 && pRanked[ 1 ].oHost == P1, "the newest proven host comes first" );
	Check( pRanked.size() == 3 && pRanked[ 2 ].oHost == H, "a newer hint comes after every proven host" );
}

static void TestPromotedHint()
{
	Case( "a hint that proves itself becomes a proven host, which no hint evicts" );
	World w( TestLimits(), 4 );
	const Endpoint H = Host( 1 );
	w.oHosts.OnGuessHint( H, w.tNow );
	w.tNow += 10;
	w.AddProven( H );
	Candidate oHost;
	Check( Peek( w, H, w.tNow, &oHost ) && oHost.bProven, "it ranks as proven" );
	for ( unsigned i = 2; i <= 6; ++i )
	{
		w.tNow += 10;
		w.oHosts.OnGuessHint( Host( i ), w.tNow );
	}
	Check( w.oHosts.GetProvenCount() == 1 && Peek( w, H, w.tNow, &oHost ), "later hints do not evict it" );
}

static void TestRepliedSlots()
{
	Case( "an IP that gave any matched reply, a not-GUESS one included, needs no slot for IPs that never replied" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	const Endpoint R = Host( 1 );
	w.AddProven( R );
	Run r1( w, 1 );
	const Action oPing = r1.Step();
	Check( r1.KeyPong( oPing, MakePong( R, -1 ) ), "the host replies without a key" );
	w.tNow += 300 * kSec;
	Candidate oHost;
	Check( Peek( w, R, w.tNow, &oHost ) && oHost.nGate == Gate::Ready && oHost.bReplied, "after the not-GUESS mark it has replied" );

	for ( unsigned i = 2; i <= 4; ++i )
		w.AddProven( Host( i ) );
	Run r2( w, 2 );
	const std::vector< Action > pActions = r2.Drain();
	bool bToReplied = false;
	for ( const Action& oAction : pActions ) bToReplied = bToReplied || oAction.oTo == R;
	Check( pActions.size() == 3 && bToReplied, "two key pings to IPs that never replied, and one to this host" );
}

static void TestUnprovenSlots()
{
	Case( "at most 2 of the RPCs in flight go to IPs that never replied" );
	World w;
	for ( unsigned i = 1; i <= 6; ++i )
		w.AddProven( Host( i ) );
	w.AddKeyed( Host( 7 ), 0x10 );
	w.AddKeyed( Host( 8 ), 0x10 );
	Run r( w, 1 );
	r.Begin();
	const std::vector< Action > pActions = r.Drain();
	int nKeyPings = 0, nQueries = 0;
	for ( const Action& oAction : pActions )
	{
		nKeyPings += oAction.nKind == Action::Kind::KeyPing;
		nQueries += oAction.nKind == Action::Kind::Query;
	}
	Check( nQueries == 2, "hosts that replied before are queried" );
	Check( nKeyPings == 2, "two key pings to hosts that never replied, and no third" );
	Check( r.Step().nKind == Action::Kind::None && r.oPhase.GetState() == PhaseState::Running, "the phase waits for a slot" );
}

static void TestHintFilters()
{
	Case( "a hint on a port below 1024, or on a known IP with another port, is not stored" );
	World w;
	w.oHosts.OnGuessHint( Host( 1, 1023 ), w.tNow );
	Check( w.oHosts.GetHintCount() == 0, "port 1023 is not stored" );
	w.oHosts.OnGuessHint( Host( 1, 1024 ), w.tNow );
	Check( w.oHosts.GetHintCount() == 1, "port 1024 is stored" );

	w.AddProven( Host( 2, 6346 ) );
	w.oHosts.OnGuessHint( Host( 2, 7000 ), w.tNow );
	w.oHosts.OnGuessHint( Host( 1, 7000 ), w.tNow );
	Check( w.oHosts.GetProvenCount() == 1 && w.oHosts.GetHintCount() == 1, "another port of a known IP adds no endpoint" );
	const std::vector< Candidate > pRanked = w.oHosts.Rank( w.tNow );
	Check( Find( pRanked, Host( 2, 6346 ) ) && ! Find( pRanked, Host( 2, 7000 ) ), "the proven endpoint stays" );
	Check( Find( pRanked, Host( 1, 1024 ) ) && ! Find( pRanked, Host( 1, 7000 ) ), "the first endpoint named for an IP stays" );

	World w2;
	w2.AddProven( Host( 3 ) );
	Run r( w2, 1 );
	r.Begin();
	const Action oPing = r.Step();
	Check( oPing.nKind == Action::Kind::KeyPing, "the proven host is key-pinged" );
	r.KeyPong( oPing, MakePong( Host( 3 ), 0x11, { Host( 5, 2000 ), Host( 5, 3000 ), Host( 5, 4000 ) } ) );
	Check( w2.oHosts.GetHintCount() == 1, "a pong naming one IP three times gives one hint" );
}

static void TestHintQuota()
{
	Case( "2000 hints keep every proven host and never exceed 512" );
	World w;
	for ( unsigned i = 1; i <= 100; ++i )
		w.AddProven( Host( i ) );
	for ( unsigned i = 0; i < 2000; ++i )
	{
		w.tNow += 1;
		w.oHosts.OnGuessHint( Ep( 40, uint8_t( i >> 8 ), uint8_t( i & 0xFF ), 1 ), w.tNow );
		if ( w.oHosts.GetHintCount() > 512 ) break;
	}
	Check( w.oHosts.GetHintCount() == 512, "hints stop at half the table" );
	Check( w.oHosts.GetProvenCount() == 100, "every proven host is still there" );

	for ( unsigned i = 101; i <= 700; ++i )
	{
		w.tNow += 1;
		w.AddProven( Host( i ) );
	}
	Check( w.oHosts.GetProvenCount() == 700, "proven hosts evict hints, never each other, while hints remain" );
	Check( w.oHosts.GetProvenCount() + w.oHosts.GetHintCount() == 1024, "the table holds 1024 entries" );
}

static void TestDefaultCapacity()
{
	Case( "a table holds 1024 hosts unless told otherwise" );
	HostTable oHosts( Hooks{ &AllowAll, &NewGuid } );
	for ( unsigned i = 1; i <= 1100; ++i )
		oHosts.OnGuessHost( Host( i ), 2, 1000 + i );
	Check( oHosts.GetProvenCount() == 1024, "1024 of 1100 proven hosts stay" );
}

static void TestEvictionOrder()
{
	Case( "a new proven host evicts the oldest hint first, then the least recently seen proven host" );
	World w( TestLimits(), 4 );
	const Endpoint P1 = Host( 1 ), P2 = Host( 2 ), H1 = Host( 3 ), H2 = Host( 4 ), P3 = Host( 5 ), P4 = Host( 6 );
	w.AddProven( P1 );
	w.tNow += 10;
	w.AddProven( P2 );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H1, w.tNow );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H2, w.tNow );
	w.tNow += 10;
	w.AddProven( P3 );
	std::vector< Candidate > pRanked = w.oHosts.Rank( w.tNow );
	Check( ! Find( pRanked, H1 ) && Find( pRanked, H2 ) && Find( pRanked, P1 ) && Find( pRanked, P2 ) && Find( pRanked, P3 ), "the oldest hint went" );
	w.tNow += 10;
	w.AddProven( P4 );
	pRanked = w.oHosts.Rank( w.tNow );
	Check( ! Find( pRanked, H2 ) && pRanked.size() == 4, "then the last hint" );
	w.tNow += 10;
	w.AddProven( Host( 7 ) );
	pRanked = w.oHosts.Rank( w.tNow );
	Check( ! Find( pRanked, P1 ) && Find( pRanked, P2 ) && pRanked.size() == 4, "then the least recently seen proven host" );

	w.oHosts.OnGuessHint( Host( 8 ), w.tNow );
	Check( w.oHosts.GetHintCount() == 0, "a hint evicts no proven host" );
}

static void TestEvictionIgnoresAddress()
{
	Case( "eviction takes the oldest hint, then the oldest proven host, whatever their addresses" );
	World w( TestLimits(), 4 );
	const Endpoint P1 = Host( 2 ), P2 = Host( 1 ), H1 = Host( 4 ), H2 = Host( 3 );
	for ( const Endpoint& oHost : { P1, P2 } )
	{
		w.AddProven( oHost );
		w.tNow += 10;
	}
	for ( const Endpoint& oHost : { H1, H2 } )
	{
		w.oHosts.OnGuessHint( oHost, w.tNow );
		w.tNow += 10;
	}
	Candidate oHost;
	w.AddProven( Host( 5 ) );
	Check( ! Peek( w, H1, w.tNow, &oHost ) && Peek( w, H2, w.tNow, &oHost ), "the oldest hint goes, not the one with the lowest address" );
	w.tNow += 10;
	w.AddProven( Host( 6 ) );
	w.tNow += 10;
	w.AddProven( Host( 7 ) );
	Check( ! Peek( w, P1, w.tNow, &oHost ) && Peek( w, P2, w.tNow, &oHost ), "and the same for proven hosts" );
}

static void TestRepeatedHint()
{
	Case( "a hint named again keeps its age and stays the one evicted, and only proof refreshes a host" );
	World w( TestLimits(), 4 );
	const Endpoint H1 = Host( 1 ), H2 = Host( 2 ), H3 = Host( 3 );
	w.oHosts.OnGuessHint( H1, w.tNow );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H2, w.tNow );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H1, w.tNow );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H3, w.tNow );
	const std::vector< Candidate > pRanked = w.oHosts.Rank( w.tNow );
	Check( ! Find( pRanked, H1 ), "the hint named again went first" );
	Check( Find( pRanked, H2 ) && Find( pRanked, H3 ), "the other hints stay" );

	World w2( TestLimits(), 2 );
	const Endpoint P1 = Host( 4 ), P2 = Host( 5 ), P3 = Host( 6 );
	w2.AddProven( P1 );
	w2.tNow += 10;
	w2.AddProven( P2 );
	w2.tNow += 10;
	w2.AddProven( P1 );
	w2.tNow += 10;
	w2.AddProven( P3 );
	const std::vector< Candidate > pProven = w2.oHosts.Rank( w2.tNow );
	Check( Find( pProven, P1 ) && ! Find( pProven, P2 ) && Find( pProven, P3 ), "a handshake refreshes a proven host: the one not seen since goes first" );
}

static void TestEvictionKeepsInterval()
{
	Case( "evicting a hint keeps its IP's 60 s key-ping interval, and the state drops once the interval ends" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l, 4 );
	const Endpoint H1 = Host( 1 ), H2 = Host( 2 ), H3 = Host( 3 );
	w.oHosts.OnGuessHint( H1, w.tNow );
	Run a( w, 1 );
	const TimeMs t = w.tNow;
	Check( a.Step().nKind == Action::Kind::KeyPing, "the hint is key-pinged" );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H2, w.tNow );
	w.tNow += 10;
	w.oHosts.OnGuessHint( H3, w.tNow );
	Candidate oEvicted;
	Check( ! Peek( w, H1, w.tNow, &oEvicted ), "the oldest hint was evicted" );
	Check( w.oHosts.GetIpCount() >= 1, "its IP is still tracked" );

	w.tNow = t + 5 * kSec;
	w.oHosts.OnGuessHint( H1, w.tNow );
	Run b( w, 2 );
	b.pSkip = { H2.ip, H3.ip };
	Check( b.Step().nKind == Action::Kind::None && b.oPhase.GetState() == PhaseState::Running, "the hint is not pinged again inside 60 s" );
	w.tNow = t + 60 * kSec;
	Check( b.Step().nKind == Action::Kind::KeyPing, "it is pinged when 60 s have passed" );

	World w2( l, 4 );
	w2.oHosts.OnGuessHint( H1, w2.tNow );
	Run c( w2, 3 );
	const TimeMs t2 = w2.tNow;
	c.Step();
	w2.tNow += 10;
	w2.oHosts.OnGuessHint( H2, w2.tNow );
	w2.tNow += 10;
	w2.oHosts.OnGuessHint( H3, w2.tNow );
	Check( w2.oHosts.GetHintCount() == 2, "two newer hints evicted the first" );
	Check( w2.oHosts.PendingKeyPings( t2 + 59 * kSec ) == 0 && w2.oHosts.GetIpCount() == 1, "an IP without a host is tracked while its interval runs" );
	Check( w2.oHosts.PendingKeyPings( t2 + 60 * kSec ) == 0 && w2.oHosts.GetIpCount() == 0, "and dropped when the interval ends" );
}

static void TestReturnForgetsTimeouts()
{
	Case( "an IP that left the table comes back without its timeouts once its key-ping interval is over" );
	for ( int i = 0; i < 2; ++i )
	{
		TestLimits l;
		l.tStartDelay = 0;
		l.nSkipTimeouts = 1;
		World w( l, 2 );
		const Endpoint H = Host( 1 );
		w.oHosts.OnGuessHint( H, w.tNow );
		Run r( w, 1 );
		Check( r.Step().nKind == Action::Kind::KeyPing, "a key ping to the host" );
		w.tNow += 40 * kSec;
		Candidate oHost;
		Check( Peek( w, H, w.tNow, &oHost ) && oHost.nGate == Gate::Skip, "its timeout makes the IP skipped" );
		w.oHosts.OnGuessHint( Host( 2 ), w.tNow );
		Check( ! Peek( w, H, w.tNow, &oHost ), "a newer hint evicts the host" );
		w.tNow += 20 * kSec;
		if ( i == 0 ) w.AddProven( H ); else w.oHosts.OnGuessHint( H, w.tNow );
		Check( Peek( w, H, w.tNow, &oHost ) && oHost.nGate == Gate::Ready, i == 0 ? "it comes back by proof and is ready" : "it comes back as a hint and is ready" );
	}
}

static void TestOneEndpointPerIp()
{
	Case( "the table holds one endpoint per IP, and a handshake keeps the host's key" );
	World w;
	const Endpoint A = Host( 1, 6346 );
	w.AddKeyed( A, 0x10 );
	w.oHosts.OnGuessHost( A, 2, w.tNow );
	Candidate oHost;
	Check( Peek( w, A, w.tNow, &oHost ) && oHost.bKeyed, "a handshake from the same endpoint keeps its key" );
	w.oHosts.OnGuessHost( Host( 1, 6400 ), 2, w.tNow );
	const std::vector< Candidate > pRanked = w.oHosts.Rank( w.tNow );
	Check( pRanked.size() == 1 && pRanked[ 0 ].oHost == Host( 1, 6400 ), "a handshake on another port replaces the endpoint" );
	Check( ! pRanked[ 0 ].bKeyed, "and the key bound to the old endpoint goes with it" );

	World w2;
	w2.oHosts.OnGuessHint( Host( 2, 6346 ), w2.tNow );
	w2.oHosts.OnGuessHost( Host( 2, 6400 ), 2, w2.tNow );
	Check( w2.oHosts.GetHintCount() == 0 && w2.oHosts.GetProvenCount() == 1, "a handshake replaces a hint of the same IP, and the hint count follows" );
}

// Destinations

static void TestDestinations()
{
	Case( "no endpoint at port 0 or in a private, loopback, link-local, reserved, multicast or broadcast range enters the table" );
	World w( TestLimits(), 1024, true );
	const Endpoint pBad[] =
	{
		Ep( 11, 0, 0, 1, 0 ), Ep( 127, 0, 0, 1 ), Ep( 224, 0, 0, 1 ), Ep( 255, 255, 255, 255 ),
		Ep( 10, 0, 0, 1 ), Ep( 192, 168, 1, 1 ), Ep( 172, 16, 0, 1 ), Ep( 169, 254, 1, 1 ),
		Ep( 0, 0, 0, 1 ), Ep( 100, 64, 0, 1 ), Ep( 240, 0, 0, 1 ), Ep( 203, 0, 113, 1 ),
	};
	for ( const Endpoint& oHost : pBad )
	{
		w.oHosts.OnGuessHost( oHost, 2, w.tNow );
		w.oHosts.OnGuessHint( oHost, w.tNow );
	}
	Check( w.oHosts.GetProvenCount() == 0 && w.oHosts.GetHintCount() == 0, "none of them is stored, with a hook that allows everything" );

	Run r( w, 1 );
	r.Begin();
	const Action oAction = r.Step();
	Check( oAction.nKind == Action::Kind::Finished && oAction.nReason == EndReason::NoHosts, "the phase has no destination" );
	Check( r.pSent.empty(), "nothing is sent" );

	w.oHosts.OnGuessHost( Host( 1 ), 2, w.tNow );
	Check( w.oHosts.GetProvenCount() == 1, "an ordinary address passes" );

	Run r2( w, 2 );
	r2.Begin();
	const Action oPing = r2.Step();
	Check( oPing.nKind == Action::Kind::KeyPing && oPing.oTo == Host( 1 ), "the ordinary host is key-pinged" );
	const std::vector< Endpoint > pNamed = { Ep( 224, 0, 0, 1 ), Ep( 11, 5, 5, 5, 0 ), Ep( 127, 0, 0, 1 ), Ep( 10, 0, 0, 1 ) };
	r2.KeyPong( oPing, MakePong( Host( 1 ), 0x11, pNamed ) );
	Check( w.oHosts.GetHintCount() == 0, "a pong that names such endpoints makes none of them a hint" );
}

static void TestHookFilter()
{
	Case( "the hook filters each endpoint on entry and each action before it is returned, not each candidate" );
	World w;
	for ( unsigned i = 1; i <= 50; ++i )
		w.AddProven( Host( i ) );
	g_nAllowedCalls = 0;
	Run r( w, 1 );
	r.Begin();
	const Action oAction = r.Step();
	Check( oAction.nKind == Action::Kind::KeyPing, "an action is returned" );
	Check( g_nAllowedCalls == 1, "the hook ran once for 50 candidates" );

	g_pDenied.push_back( Host( 2 ).ip );
	World w2;
	w2.AddProven( Host( 3 ) );
	w2.oHosts.OnGuessHint( Host( 2 ), w2.tNow );
	Check( w2.oHosts.GetHintCount() == 0, "a denied address does not enter the table" );

	World w3;
	w3.AddProven( Host( 4 ) );
	g_pDenied.push_back( Host( 4 ).ip );
	Run r3( w3, 3 );
	r3.Begin();
	const Action oDenied = r3.Step();
	Check( oDenied.nKind == Action::Kind::Finished && oDenied.nReason == EndReason::NoHosts && r3.pSent.empty(), "a host denied after entry gets no action" );
	Check( w3.oHosts.GetProvenCount() == 0, "and leaves the table" );

	World w4;
	w4.oHosts.OnGuessHint( Host( 5 ), w4.tNow );
	g_pDenied.push_back( Host( 5 ).ip );
	Run r4( w4, 4 );
	r4.Begin();
	const Action oHint = r4.Step();
	Check( oHint.nKind == Action::Kind::Finished && oHint.nReason == EndReason::NoHosts && r4.pSent.empty(), "a hint denied after entry gets no action" );
	Check( w4.oHosts.GetHintCount() == 0 && w4.oHosts.Rank( w4.tNow ).empty(), "and leaves the table, hint count included" );
}

static void TestNeighbours()
{
	Case( "nothing goes to the IP of a connected G1 neighbour, whatever its port" );
	World w;
	w.AddProven( Host( 1, 6346 ) );
	w.AddProven( Host( 2 ) );
	Run r( w, 1 );
	r.pSkip = { Host( 1 ).ip };
	r.Begin();
	const std::vector< Action > pActions = r.Drain();
	Check( pActions.size() == 1 && pActions[ 0 ].oTo == Host( 2 ), "only the host that is not a neighbour is pinged" );
}

static void TestPerNet()
{
	Case( "a phase tries at most 2 IPs per /24" );
	World w;
	for ( unsigned i = 1; i <= 5; ++i )
		w.AddProven( Ep( 12, 1, 1, uint8_t( i ) ) );
	for ( unsigned i = 1; i <= 3; ++i )
		w.AddProven( Host( i ) );
	Run r( w, 1 );
	r.Begin();
	RunAuto( &r, 200 );
	int nSameNet = 0, nOthers = 0;
	std::vector< uint32_t > pSeen;
	for ( const Action& oAction : r.pSent )
	{
		if ( std::find( pSeen.begin(), pSeen.end(), oAction.oTo.ip ) != pSeen.end() ) continue;
		pSeen.push_back( oAction.oTo.ip );
		( ( ToHostOrder( oAction.oTo.ip ) >> 8 ) == ( ( 12u << 16 ) | ( 1u << 8 ) | 1u ) ? nSameNet : nOthers )++;
	}
	Check( nSameNet == 2, "2 of the 5 hosts in one /24 are tried" );
	Check( nOthers == 3, "the other /24s are tried in full" );
	Check( r.nReason == EndReason::NoHosts, "the phase ends when nothing else is left" );
}

static void TestPerNetUnanswered()
{
	Case( "an IP that only got a key ping counts toward its /24" );
	TestLimits l;
	l.nAlphaUnproven = 5;
	World w( l );
	for ( unsigned i = 1; i <= 4; ++i )
		w.AddProven( Ep( 12, 1, 1, uint8_t( i ) ) );
	Run r( w, 1 );
	r.Begin();
	Check( r.Drain().size() == 2 && r.nKeyPings == 2, "two key pings into the /24, and no third while they wait" );
}

// Rate and refused sends

static void TestRefusedSend()
{
	Case( "a refused send takes no slot and counts no timeout, back-off or host-cap count, but counts toward the rate" );
	TestLimits l;
	l.tStartDelay = 0;
	l.nIPs = 3;
	l.nNoReply = 3;
	World w( l );
	for ( unsigned i = 1; i <= 12; ++i )
		w.AddProven( Host( i ) );
	Run r( w, 1 );
	const TimeMs t = w.tNow;
	std::vector< Endpoint > pTried;
	for ( int i = 0; i < 5; ++i )
	{
		const Action oAction = r.Step( false );
		Check( oAction.nKind == Action::Kind::KeyPing, "a key ping to try" );
		pTried.push_back( oAction.oTo );
	}
	Check( r.Step( false ).nKind == Action::Kind::None, "the refused sends used up the rate" );
	w.tNow = t + 999;
	Check( r.Step( false ).nKind == Action::Kind::None, "still spent 1 ms before the second ends" );
	w.tNow = t + 1000;
	for ( int i = 0; i < 5; ++i )
	{
		const Action oAction = r.Step( false );
		Check( oAction.nKind == Action::Kind::KeyPing, "5 more after a second" );
		pTried.push_back( oAction.oTo );
	}
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 0, "no refused send holds a slot" );
	bool bRepeated = false;
	for ( size_t i = 0; i < pTried.size(); ++i )
		for ( size_t j = i + 1; j < pTried.size(); ++j )
			bRepeated = bRepeated || pTried[ i ] == pTried[ j ];
	Check( ! bRepeated, "the phase does not try a refused endpoint again" );

	w.tNow = t + 2000;
	for ( int i = 0; i < 2; ++i ) r.Step( false );
	const Action oEnd = r.Step( false );
	Check( oEnd.nKind == Action::Kind::Finished && oEnd.nReason == EndReason::NoHosts, "12 refusals end with NoHosts, not HostCap or NoReplies" );

	Run b( w, 2 );
	const Action oAgain = b.Step();
	Check( oAgain.nKind == Action::Kind::KeyPing, "a refused send sets no key-ping interval and no back-off" );
}

static void TestRefusedQuery()
{
	Case( "a refused query counts toward the rate, and the phase does not query that host again" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	for ( unsigned i = 1; i <= 6; ++i )
		w.AddKeyed( Host( i ), 0x10 );
	Run r( w, 1 );
	std::vector< Endpoint > pTried;
	for ( int i = 0; i < 5; ++i )
	{
		const Action oAction = r.Step( false );
		Check( oAction.nKind == Action::Kind::Query, "a query to try" );
		Check( std::find( pTried.begin(), pTried.end(), oAction.oTo ) == pTried.end(), "to a host not tried before" );
		pTried.push_back( oAction.oTo );
	}
	Check( r.Step( false ).nKind == Action::Kind::None, "5 refused queries used up the rate" );
	w.tNow += kSec;
	const Action oLast = r.Step( false );
	Check( oLast.nKind == Action::Kind::Query && std::find( pTried.begin(), pTried.end(), oLast.oTo ) == pTried.end(), "a second later, the last host" );
	const Action oEnd = r.Step( false );
	Check( oEnd.nKind == Action::Kind::Finished && oEnd.nReason == EndReason::NoHosts, "then no host is left" );
}

static void TestRate()
{
	Case( "at most 5 GUESS datagrams go out per second, retries included" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	for ( unsigned i = 1; i <= 4; ++i )
		w.AddProven( Host( i ) );
	Run r( w, 1 );
	const TimeMs t = w.tNow;
	int nSent = 0;
	for ( int i = 0; i < 20; ++i )
	{
		const Action oAction = r.Step();
		if ( oAction.nKind == Action::Kind::KeyPing )
		{
			++nSent;
			r.KeyPong( oAction, MakePong( oAction.oTo, 0x11 ) );
		}
		else if ( oAction.nKind == Action::Kind::Query )
		{
			++nSent;
			r.Ack( oAction, MakePong( oAction.oTo, -1 ) );
		}
	}
	Check( nSent == 5, "5 datagrams in the first second" );
	w.tNow = t + 999;
	Check( r.Step().nKind == Action::Kind::None, "no sixth at 999 ms" );
	w.tNow = t + 1000;
	Check( r.Step().nKind != Action::Kind::None, "sending resumes after a second" );
}

// Hits

static void TestHitBinding()
{
	Case( "GUESS accepts a hit only from an IP its phase queried in the last 300 s, within the hit budget" );
	HitBinding hb;
	const Correlator G = Guid( 1 );
	const uint32_t A = Ip( 11, 0, 1, 1 ), B = Ip( 11, 0, 2, 1 );
	const TimeMs t = 5000000;
	Check( hb.OnHit( G, A, t ) == HitVerdict::NotGuess, "a GUID no phase queried with is not GUESS" );
	hb.OnQuery( G, A, t );
	Check( hb.OnHit( Guid( 2 ), A, t ) == HitVerdict::NotGuess, "another GUID is not GUESS" );
	Check( hb.OnHit( G, B, t ) == HitVerdict::Reject, "an IP that was not queried is rejected" );
	Check( hb.OnHit( G, A, t + 300 * kSec - 1 ) == HitVerdict::Accept, "accepted 1 ms before 300 s" );
	Check( hb.OnHit( G, A, t + 300 * kSec ) == HitVerdict::Reject, "rejected at 300 s" );
	Check( hb.OnHit( G, B, t + 300 * kSec ) == HitVerdict::Reject, "the GUID stays GUESS after its entries lapse" );

	HitBinding hb2;
	hb2.OnQuery( G, A, t );
	int nAccepted = 0;
	for ( int i = 0; i < 60; ++i )
		nAccepted += hb2.OnHit( G, A, t + i ) == HitVerdict::Accept;
	Check( nAccepted == 50, "50 hit datagrams per queried IP" );
	hb2.OnQuery( G, A, t + 100 );
	Check( hb2.OnHit( G, A, t + 200 ) == HitVerdict::Reject, "a retry does not refill the budget" );
	Check( hb2.OnHit( G, A, t + 100 * kSec ) == HitVerdict::Reject, "and the budget stays spent" );
}

static void TestHitRetry()
{
	Case( "a retry to the same IP refreshes its query time and keeps what is left of its budget" );
	HitBinding hb;
	const Correlator G = Guid( 1 );
	const uint32_t A = Ip( 11, 0, 1, 1 );
	const TimeMs t = 5000000;
	hb.OnQuery( G, A, t );
	for ( int i = 0; i < 10; ++i ) hb.OnHit( G, A, t + i );
	hb.OnQuery( G, A, t + 200 * kSec );
	int nAccepted = 0;
	for ( int i = 0; i < 60; ++i )
		nAccepted += hb.OnHit( G, A, t + 400 * kSec + i ) == HitVerdict::Accept;
	Check( nAccepted == 40, "the retry refreshed the time and kept the 40 hits left" );
}

static void TestHitForget()
{
	Case( "after Forget a GUESS GUID is not GUESS, and each search has its own budget" );
	HitBinding hb;
	const Correlator G = Guid( 1 ), H = Guid( 2 );
	const uint32_t A = Ip( 11, 0, 1, 1 );
	const TimeMs t = 5000000;
	hb.OnQuery( G, A, t );
	hb.OnQuery( H, A, t );
	hb.Forget( G );
	Check( hb.OnHit( G, A, t ) == HitVerdict::NotGuess, "a forgotten GUID takes the TTL check" );
	Check( hb.OnHit( H, A, t ) == HitVerdict::Accept, "another search is untouched" );
}

static void TestHitsAfterFinished()
{
	Case( "hits stay bound for 300 s after Finished, and an IP that only got a key ping is rejected" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	const Endpoint Q = Host( 1 ), P = Host( 2 );
	w.AddKeyed( Q, 0x10 );
	Run r( w, 1 );
	const Action oQuery = r.Step();
	Check( oQuery.nKind == Action::Kind::Query && oQuery.oTo == Q, "a query to the keyed host" );
	w.tNow += 1000;
	w.AddProven( P );
	const Action oPing = r.Step();
	Check( oPing.nKind == Action::Kind::KeyPing && oPing.oTo == P, "a key ping to the other host" );

	r.nResults = r.nCap;
	const TimeMs tFinished = w.tNow + kSec;
	w.tNow = tFinished;
	Check( r.Step().nKind == Action::Kind::Finished, "the phase finishes" );
	Check( w.oHits.OnHit( r.oGuid, Q.ip, tFinished + 200 * kSec ) == HitVerdict::Accept, "a hit from the queried IP is accepted after Finished" );
	Check( w.oHits.OnHit( r.oGuid, P.ip, tFinished + 200 * kSec ) == HitVerdict::Reject, "a hit from the IP that got only a key ping is rejected" );
}

// Ends

static void TestResultCapDrops()
{
	Case( "ResultCap drops what is in flight: no timeout is counted and key pings are cancelled" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	const Endpoint Q = Host( 1 ), P = Host( 2 );
	w.AddKeyed( Q, 0x10 );
	w.AddProven( P );
	Run a( w, 1 );
	const Action oQuery = a.Step();
	const Action oPing = a.Step();
	Check( oQuery.nKind == Action::Kind::Query && oPing.nKind == Action::Kind::KeyPing, "a query and a key ping are in flight" );
	a.nResults = a.nCap;
	w.tNow += kSec;
	const Action oEnd = a.Step();
	Check( oEnd.nKind == Action::Kind::Finished && oEnd.nReason == EndReason::ResultCap, "Finished(ResultCap)" );
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 0, "the key ping is cancelled" );
	for ( int i = 0; i < 3; ++i ) Check( a.Step().nKind == Action::Kind::None, "nothing more is returned" );
	Check( a.nFinished == 1, "Finished once" );

	w.tNow += 40 * kSec;
	a.Step();
	Run b( w, 2 );
	b.pSkip = { P.ip };
	Check( b.Step().nKind == Action::Kind::Query, "a dropped query leaves its IP with no back-off" );
}

static void TestEnd()
{
	Case( "End drops what is in flight and returns no Finished action" );
	TestLimits l;
	l.tStartDelay = 0;
	World w( l );
	const Endpoint Q = Host( 1 ), P = Host( 2 );
	w.AddKeyed( Q, 0x10 );
	w.AddProven( P );
	Run a( w, 1 );
	a.Step();
	a.Step();
	a.oPhase.End( w.oHosts );
	Check( a.oPhase.GetState() == PhaseState::Finished, "the phase is finished" );
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 0, "its key ping is cancelled" );
	w.tNow += 40 * kSec;
	Check( a.Step().nKind == Action::Kind::None && a.nFinished == 0, "no Finished action follows End" );
	Run b( w, 2 );
	b.pSkip = { P.ip };
	Check( b.Step().nKind == Action::Kind::Query, "the dropped query counted no timeout" );
}

static void TestNoHosts()
{
	Case( "a phase with no host to use ends with NoHosts once" );
	World w;
	Run r( w, 1 );
	r.Begin();
	const Action oAction = r.Step();
	Check( oAction.nKind == Action::Kind::Finished && oAction.nReason == EndReason::NoHosts, "Finished(NoHosts)" );
	for ( int i = 0; i < 3; ++i ) r.Step();
	Check( r.nFinished == 1, "once" );
}

static void TestHostCap()
{
	Case( "a phase ends with HostCap at 100 queried IPs, and key pings do not count" );
	World w;
	for ( unsigned i = 1; i <= 130; ++i )
	{
		w.AddProven( Host( i ) );
		w.tNow += 1;
	}
	Run r( w, 1 );
	r.Begin();
	RunAuto( &r, 4000 );
	Check( r.nReason == EndReason::HostCap, "Finished(HostCap)" );
	Check( r.nQueries == 100, "exactly 100 IPs were queried" );
	Check( r.nKeyPings >= 100, "the key pings to get there did not count" );
	for ( int i = 0; i < 3; ++i ) r.Step();
	Check( r.nFinished == 1, "once" );
}

static void TestHostCapDrains()
{
	Case( "after HostCap replies and timeouts still count and nothing is sent" );
	TestLimits l;
	l.tStartDelay = 0;
	l.nIPs = 2;
	World w( l );
	for ( unsigned i = 1; i <= 4; ++i )
	{
		w.AddKeyed( Host( i ), 0x10 );
		w.tNow += 1;
	}
	Run r( w, 1 );
	const Action q0 = r.Step();
	const Action q1 = r.Step();
	const TimeMs tSent = w.tNow;
	Check( q0.nKind == Action::Kind::Query && q1.nKind == Action::Kind::Query, "two queries are in flight" );
	const Action oEnd = r.Step();
	Check( oEnd.nKind == Action::Kind::Finished && oEnd.nReason == EndReason::HostCap, "Finished(HostCap)" );
	Check( r.Step().nKind == Action::Kind::None && r.pSent.size() == 2, "nothing more is sent" );

	w.tNow = tSent + 10 * kSec;
	r.Ack( q0, MakePong( q0.oTo, -1, { Host( 90 ), Host( 91 ) } ) );
	Check( w.oHosts.GetHintCount() == 2, "a reply after Finished still counts" );

	w.tNow = tSent + 35 * kSec;
	Check( r.Step().nKind == Action::Kind::None, "the draining phase sends nothing" );
	Run b( w, 2 );
	b.pSkip = { q0.oTo.ip, Host( 1 ).ip, Host( 2 ).ip, Host( 90 ).ip, Host( 91 ).ip };
	w.tNow = tSent + 35 * kSec + 9999;
	Check( b.Step().nKind == Action::Kind::None, "a timeout after Finished is counted: the IP waits" );
	w.tNow = tSent + 35 * kSec + 10000;
	const Action oOther = b.Step();
	Check( oOther.nKind == Action::Kind::Query && oOther.oTo == q1.oTo, "and releases it 10 s later" );
}

static void TestHasPending()
{
	Case( "a phase has RPCs pending from the send until the reply or the timeout, also after Finished" );
	TestLimits l;
	l.tStartDelay = 0;
	l.nIPs = 1;
	for ( int nPass = 0; nPass < 2; ++nPass )
	{
		World w( l );
		w.AddKeyed( Host( 1 ), 0x10 );
		Run r( w, 1 );
		Check( ! r.oPhase.HasPending(), "nothing is pending before a send" );
		const Action oQuery = r.Step();
		Check( oQuery.nKind == Action::Kind::Query, "a query is sent" );
		const TimeMs tSent = w.tNow;
		Check( r.oPhase.HasPending(), "the query is pending" );
		const Action oEnd = r.Step();
		Check( oEnd.nKind == Action::Kind::Finished && oEnd.nReason == EndReason::HostCap, "Finished(HostCap) with the query in flight" );
		Check( r.oPhase.HasPending(), "it is still pending after Finished" );
		if ( nPass == 0 )
		{
			w.tNow = tSent + 10 * kSec;
			r.Ack( oQuery, MakePong( oQuery.oTo, -1 ) );
			Check( ! r.oPhase.HasPending(), "a reply ends it" );
		}
		else
		{
			w.tNow = tSent + 35 * kSec - 1;
			r.Step();
			Check( r.oPhase.HasPending(), "it is pending until its timeout" );
			w.tNow = tSent + 35 * kSec;
			r.Step();
			Check( ! r.oPhase.HasPending(), "the timeout ends it" );
		}
	}
}

static void TestTimeCap()
{
	Case( "a phase ends with TimeCap 10 min after the delay, and replies still count after it" );
	TestLimits l;
	l.tRpcTimeout = 2000 * kSec;
	World w( l );
	w.AddKeyed( Host( 1 ), 0x10 );
	Run r( w, 1 );
	r.Begin();
	const TimeMs t0 = w.tNow;
	const Action oQuery = r.Step();
	Check( oQuery.nKind == Action::Kind::Query, "a query is in flight" );
	w.tNow = t0 + 600 * kSec - 1;
	Check( r.Step().nKind == Action::Kind::None, "the phase runs until 10 min" );
	w.tNow = t0 + 600 * kSec;
	const Action oEnd = r.Step();
	Check( oEnd.nKind == Action::Kind::Finished && oEnd.nReason == EndReason::TimeCap, "Finished(TimeCap)" );
	Check( r.Step().nKind == Action::Kind::None && r.nFinished == 1, "once, then nothing is sent" );
	w.tNow = t0 + 610 * kSec;
	r.Ack( oQuery, MakePong( oQuery.oTo, -1, { Host( 90 ) } ) );
	Check( w.oHosts.GetHintCount() == 1, "a reply after TimeCap still counts" );
}

static void TestNoReplies()
{
	Case( "a phase ends with NoReplies after 10 timeouts in a row and drops what is in flight" );
	TestLimits l;
	l.nAlphaUnproven = 5;
	World w( l );
	for ( unsigned i = 1; i <= 30; ++i )
	{
		w.AddProven( Host( i ) );
		w.tNow += 1;
	}
	Run r( w, 1 );
	r.Begin();
	Check( r.Drain().size() == 5, "five key pings in flight" );
	w.tNow += 35 * kSec;
	Check( r.Drain().size() == 5, "5 timeouts do not end the phase" );
	w.tNow += 35 * kSec;
	const Action oEnd = r.Step();
	Check( oEnd.nKind == Action::Kind::Finished && oEnd.nReason == EndReason::NoReplies, "10 timeouts in a row end it" );
	Check( w.oHosts.PendingKeyPings( w.tNow ) == 0, "nothing stays pending" );
	r.Step();
	Check( r.nFinished == 1, "once" );
}

static void TestNoRepliesDrops()
{
	Case( "NoReplies cancels the key pings still in flight" );
	TestLimits l;
	l.tStartDelay = 0;
	l.nNoReply = 1;
	World w( l );
	w.AddProven( Host( 1 ) );
	w.AddProven( Host( 2 ) );
	Run r( w, 1 );
	Check( r.Step().nKind == Action::Kind::KeyPing, "a first key ping" );
	w.tNow += 10 * kSec;
	Check( r.Step().nKind == Action::Kind::KeyPing, "a second, 10 s later" );
	w.tNow += 25 * kSec;
	Check( r.Step().nKind == Action::Kind::Finished && r.nReason == EndReason::NoReplies, "the first timeout ends the phase" );
	Check( ! r.oPhase.HasPending() && w.oHosts.PendingKeyPings( w.tNow ) == 0, "the second key ping holds no slot" );
}

int main()
{
	TestQkLength();
	TestKeyCompare();
	TestGue();
	TestXGuess();
	TestIpp();
	TestNullPayload();
	TestAbsentItems();
	TestStartDelay();
	TestResultCapAtStart();
	TestSecondStart();
	TestKeyed();
	TestNoReplyCount();
	TestAckResetsNoReplyCount();
	TestNotGuess();
	TestEmptyQkDiscardsPong();
	TestPendingKeyPing();
	TestSettledKeep();
	TestUnansweredIsClosed();
	TestStrayReplies();
	TestStrayQueryReplies();
	TestKeyUnderDestination();
	TestBadKey();
	TestSelfNamedHint();
	TestAckNoRetry();
	TestAlpha();
	TestKeyPingSlots();
	TestSlotsFreedWithoutSteps();
	TestRepeatedGuid();
	TestKeyPingGap();
	TestIpTimeoutsAndSkip();
	TestReplyResetsTimeouts();
	TestReplyAfterTimeout();
	TestNotGuessResetsTimeouts();
	TestBackoffClamp();
	TestKeyLifetime();
	TestOnlyOwnWordProves();
	TestHostOrder();
	TestOrderIgnoresAddress();
	TestPromotedHint();
	TestRepliedSlots();
	TestUnprovenSlots();
	TestHintFilters();
	TestHintQuota();
	TestDefaultCapacity();
	TestEvictionOrder();
	TestEvictionIgnoresAddress();
	TestRepeatedHint();
	TestEvictionKeepsInterval();
	TestReturnForgetsTimeouts();
	TestOneEndpointPerIp();
	TestDestinations();
	TestHookFilter();
	TestNeighbours();
	TestPerNet();
	TestPerNetUnanswered();
	TestRefusedSend();
	TestRefusedQuery();
	TestRate();
	TestHitBinding();
	TestHitRetry();
	TestHitForget();
	TestHitsAfterFinished();
	TestResultCapDrops();
	TestEnd();
	TestNoHosts();
	TestHostCap();
	TestHostCapDrains();
	TestHasPending();
	TestTimeCap();
	TestNoReplies();
	TestNoRepliesDrops();

	if ( g_nFailed == 0 )
		std::printf( "g1 guess: all %d checks in %d cases passed\n", g_nChecks, g_nCases );
	return g_nFailed ? 1 : 0;
}
