//
// SearchManager.cpp
//
// Copyright (c) Shareaza Development Team, 2002-2010.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2 of
// the License, or (at your option) any later version.
//
// Shareaza is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with Shareaza; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
//

#include "StdAfx.h"
#include "Shareaza.h"
#include "Settings.h"
#include "Security.h"
#include "HostCache.h"
#include "G2Packet.h"
#include "G2QueryAck.h"
#include "G2UdpIntake.h"
#include "ManagedSearch.h"
#include "Neighbour.h"
#include "Neighbours.h"
#include "Network.h"
#include "QuerySearch.h"
#include "QueryHit.h"
#include "SearchManager.h"

#ifdef _DEBUG
#undef THIS_FILE
static char THIS_FILE[]=__FILE__;
#define new DEBUG_NEW
#endif

CSearchManager SearchManager;

namespace
{
	// The hooks run under SearchManager.m_pSection, so the Security lock comes after it.
	bool GuessIsAllowed(G1Guess::Endpoint oTo)
	{
		IN_ADDR oAddress = {};
		oAddress.S_un.S_addr = oTo.ip;
		return ! Network.IsFirewalledAddress( &oAddress, TRUE, TRUE ) && ! Security.IsDenied( &oAddress );
	}

	void GuessNewGuid(G1Guess::Correlator* pOut)
	{
		Hashes::Guid oGuid;
		Network.CreateID( oGuid );
		CopyMemory( pOut->bytes, &oGuid[ 0 ], sizeof( pOut->bytes ) );
	}

	const ULONGLONG GUESS_LOG_INTERVAL = 60 * 1000;
}


//////////////////////////////////////////////////////////////////////
// CSearchManager construction

CSearchManager::CSearchManager()
	: m_tLastTick( 0 )
	, m_nPriorityClass( 0 )
	, m_nPriorityCount( 0 )
	, m_oGuessHosts( G1Guess::Hooks{ &GuessIsAllowed, &GuessNewGuid } )
	, m_tGuessLogged( 0 )
	, m_nGuessLoggedProven( 0 )
	, m_nGuessLoggedHints( 0 )
{
}

CSearchManager::~CSearchManager()
{
	ASSERT( m_pList.IsEmpty() );
}

//////////////////////////////////////////////////////////////////////
// CSearchManager add and remove

bool CSearchManager::Add(CManagedSearch* pSearch)
{
	ASSUME_LOCK( m_pSection );

	POSITION pos = m_pList.Find( pSearch );
	if ( pos )
		// Already started
		return false;

	pSearch->ComAddRef( NULL );
	m_pList.AddHead( pSearch );

	return true;
}

bool CSearchManager::Remove(CManagedSearch* pSearch)
{
	ASSUME_LOCK( m_pSection );

	POSITION pos = m_pList.Find( pSearch );
	if ( ! pos )
		// Already stopped
		return false;

	pSearch->m_oGuess.End( m_oGuessHosts );
	{
		CSingleLock oHitLock( &m_pGuessHitSection, TRUE );
		m_oGuessHits.Forget( GuessCorrelator( pSearch->m_oGuessGUID ) );
	}

	m_pList.RemoveAt( pos );
	pSearch->ComRelease( NULL );

	return true;
}

//////////////////////////////////////////////////////////////////////
// CSearchManager list access

CSearchPtr CSearchManager::Find(const Hashes::Guid& oGUID) const
{
	ASSUME_LOCK( m_pSection );

	for ( POSITION pos = m_pList.GetHeadPosition() ; pos ; )
	{
		CSearchPtr pManaged = m_pList.GetNext( pos );

		if ( pManaged->IsEqualGUID( oGUID ) )
			return pManaged;
	}

	return CSearchPtr();
}

//////////////////////////////////////////////////////////////////////
// CSearchManager run event (FROM CNetwork THREAD)

void CSearchManager::OnRun()
{
	// Don't run too often to avoid excess CPU use (and router flooding)
	DWORD tNow = GetTickCount();
	if ( ( tNow - m_tLastTick ) < 125 ) return;
	m_tLastTick = tNow;

	// Don't run if we aren't connected
	if ( ! Network.IsWellConnected() ) return;

	CSingleLock pLock( &m_pSection );
	if ( ! pLock.Lock( 100 ) )
		return;

	LogGuessHosts();

	const int nPriorityFactor[ 3 ] = { 8, 4, 1 };

	if ( m_nPriorityCount >= nPriorityFactor[ m_nPriorityClass ] )
	{
		m_nPriorityCount = 0;
		m_nPriorityClass = ( m_nPriorityClass + 1 ) % CManagedSearch::spMax;
	}

	for ( int nClass = 0 ; nClass <= CManagedSearch::spMax ; nClass++ )
	{
		for ( POSITION pos = m_pList.GetHeadPosition(); pos ; )
		{
			POSITION posCur = pos;
			CManagedSearch* pSearch = m_pList.GetNext( pos );

			if ( pSearch->Execute( m_nPriorityClass ) )
			{
				m_pList.RemoveAt( posCur );
				m_pList.AddTail( pSearch );
				m_nPriorityCount++;
				return;
			}
		}

		m_nPriorityCount = 0;
		m_nPriorityClass = ( m_nPriorityClass + 1 ) % CManagedSearch::spMax;
	}
}

//////////////////////////////////////////////////////////////////////
// CSearchManager query acknowledgment

// pSender is the G2 neighbour that delivered the acknowledgement on its own connection, or none
// when CG2Packet::OnQueryAck passes it on.
BOOL CSearchManager::OnQueryAck(CG2Packet* pPacket, const SOCKADDR* pAddress, CG2Neighbour* pSender, Hashes::Guid& oGUID)
{
	if ( ! pPacket->m_bCompound )
		AfxThrowUserException();

	SOCKADDR_IN* pAddressIPv4 = pAddress->sa_family == AF_INET ? ( SOCKADDR_IN* ) pAddress: NULL;
	SOCKADDR_IN6* pAddressIPv6 = pAddress->sa_family == AF_INET6 ? ( SOCKADDR_IN6* ) pAddress: NULL;

	DWORD nFromIP = pAddressIPv4 ? pAddressIPv4->sin_addr.S_un.S_addr: 0;
	IN6_ADDR nFromIPv6 = {};
	if ( pAddressIPv6 )
		nFromIPv6 = pAddressIPv6->sin6_addr;

	LONG tAdjust = 0;
	DWORD tNow = static_cast< DWORD >( time( NULL ) );
	DWORD nHubs = 0, nLeaves = 0, nSuggestedHubs = 0;
	DWORD nRetryAfter = 0;
	CArray< DWORD > pDone;

	// Hosts added to the cache from one acknowledgement stop at G2UdpIntake::TakeHub
	size_t nHostsRead = 0;
	auto TakeHost = [&]() { return G2UdpIntake::TakeHub( nHostsRead++ ); };

	G2_PACKET nType;
	DWORD nLength;

	while ( pPacket->ReadPacket( nType, nLength ) )
	{
		DWORD nOffset = pPacket->m_nPosition + nLength;

		if ( nType == G2_PACKET_QUERY_DONE )
		{
			if ( nLength == 4 || nLength == 4 + 2 || nLength == 4 + 2 + 2 )
			{
				DWORD nAddress = pPacket->ReadLongLE();
				pDone.Add( nAddress );

				if ( nLength == 4 + 2 )
				{
					WORD nPort = pPacket->ReadShortBE();
					// Only add hosts of the sender's own family: the other pointer is NULL
					if ( nAddress && pAddressIPv4 && TakeHost() )
						HostCache.Gnutella2.Add( (IN_ADDR*)&nAddress, nPort, &pAddressIPv4->sin_addr, tNow );
				}

				if ( nLength == 4 + 2 + 2 )
				{
					pPacket->ReadShortBE();	// Port
					nLeaves += pPacket->ReadShortBE();
				}

				nHubs ++;
			}

			if ( nLength == 16 || nLength == 16 + 2 || nLength == 16 + 2 + 2 || nLength == 4 + 2 + 2 + 16 )
			{
				IN6_ADDR nAddress = {};
				pPacket->Read( &nAddress, sizeof(IN6_ADDR) );
				pDone.Add( CManagedSearch::Compress( nAddress ) );

				if ( nLength == 16 + 2 )
				{
					WORD nPort = pPacket->ReadShortBE();

					if ( pAddressIPv6 && TakeHost() )
						HostCache.Gnutella2.AddIPv6( &nAddress, nPort, &pAddressIPv6->sin6_addr, tNow );
				}

				if ( nLength == 16 + 2 + 2 )
				{
					pPacket->ReadShortBE();	// Port
					nLeaves += pPacket->ReadShortBE();
				}

				nHubs ++;
			}
		}
		else if ( nType == G2_PACKET_QUERY_SEARCH )
		{
			if ( nLength == 6 || nLength == 6 + 4 || nLength == 6 + 18 
				|| nLength == 6 + 4 + 18 || nLength == 6 + 4 + 18 + 4 )
			{
				DWORD nAddress	= pPacket->ReadLongLE();
				WORD nPort		= pPacket->ReadShortBE();
				DWORD tSeen		= ( nLength == 6 + 4 || nLength == 6 + 4 + 18 || nLength == 6 + 4 + 18 + 4  ) ?
					(DWORD)( (LONG)pPacket->ReadLongBE() + tAdjust ) : tNow;
				if ( nAddress && pAddressIPv4 && TakeHost() )
					HostCache.Gnutella2.Add( (IN_ADDR*)&nAddress, nPort, &pAddressIPv4->sin_addr, min( tNow, tSeen ) );
			}
			
			if ( nLength == 18 || nLength == 18 + 4 || nLength == 6 + 18 
				|| nLength == 6 + 4 + 18 || nLength == 6 + 4 + 18 + 4 )
			{
				IN6_ADDR nAddressIPv6 = {};
				pPacket->Read( &nAddressIPv6, sizeof( IN6_ADDR ) );
				WORD nPort = pPacket->ReadShortBE();
				DWORD tSeen		= ( nLength == 18 + 4 || nLength == 6 + 4 + 18 + 4 ) ?
					(DWORD)( (LONG)pPacket->ReadLongBE() + tAdjust ) : tNow;
				if ( pAddressIPv6 && TakeHost() )
					HostCache.Gnutella2.AddIPv6( &nAddressIPv6, nPort, &pAddressIPv6->sin6_addr, min( tNow, tSeen ) );
			}

			nSuggestedHubs ++;
		}
		else if ( nType == G2_PACKET_TIMESTAMP && nLength >= 4 )
		{
			tAdjust = (LONG)tNow - (LONG)pPacket->ReadLongBE();
		}
		else if ( nType == G2_PACKET_RETRY_AFTER && nLength >= 2 )
		{
			if ( nLength >= 4 )
			{
				nRetryAfter = pPacket->ReadLongBE();
			}
			else
			{
				nRetryAfter = pPacket->ReadShortBE();
			}
		}
		else if ( nType == G2_PACKET_FROM_ADDRESS )
		{
			if ( nLength == 4 || nLength == 4 + 16 )
				nFromIP = pPacket->ReadLongLE();

			if ( nLength == 16 || nLength == 4 + 16 )
				pPacket->Read( &nFromIPv6, sizeof(IN6_ADDR) );
		}

		pPacket->m_nPosition = nOffset;
	}

	if ( pPacket->GetRemaining() < 16 )
		AfxThrowUserException();

	pPacket->Read( oGUID );

	theApp.Message( MSG_DEBUG | MSG_FACILITY_SEARCH,
		_T("Processing query acknowledge from %s (time adjust %+d seconds): %d hubs, %d leaves, %d suggested hubs, retry after %d seconds."),
		(LPCTSTR)HostToString( pAddress ), tAdjust,
		nHubs, nLeaves, nSuggestedHubs, nRetryAfter );

	// The IPv4 address the acknowledgement came from, 0 for IPv6
	const DWORD nSenderIP = pAddressIPv4 ? pAddressIPv4->sin_addr.S_un.S_addr : 0;

	// Update the cached host G2QueryAck::RetryNamesHost names, within G2QueryAck::RetryUntil. Only
	// the host cache takes a retry time from an acknowledgement.
	if ( nFromIP && nRetryAfter )
	{
		CQuickLock oLock( HostCache.Gnutella2.m_pSection );
		CHostCacheHostPtr pHost = HostCache.Gnutella2.Find( (IN_ADDR*)&nFromIP );
		if ( pHost && G2QueryAck::RetryNamesHost( pSender != NULL, pHost->m_tAck != 0, nFromIP, nSenderIP ) )
		{
			pHost->m_tRetryAfter = G2QueryAck::RetryUntil( tNow, pHost->m_tRetryAfter, nRetryAfter, G2QueryAck::kRetryCap );
		}
	}
	
	CSingleLock oLock( &m_pSection );
	if ( ! oLock.Lock( 100 ) )
	{
		theApp.Message( MSG_ERROR | MSG_FACILITY_SEARCH,
			_T("Rejecting query ack operation, search manager overloaded.") );
		return FALSE;
	}

	// Is it our search?
	if ( CSearchPtr pSearch = Find( oGUID ) )
	{
		pSearch->m_nHubs += nHubs;
		pSearch->m_nLeaves += nLeaves;


		// (technically not required, but..)
		pSearch->OnHostAcknowledge( nFromIP ? nFromIP : CManagedSearch::Compress( nFromIPv6 ) );

		for ( int nItem = 0 ; nItem < pDone.GetSize() ; nItem++ )
		{
			DWORD nAddress = pDone.GetAt( nItem );
			pSearch->OnHostAcknowledge( nAddress );
		}

		return FALSE;
	}

	// Route it!
	return TRUE;
}

//////////////////////////////////////////////////////////////////////
// CSearchManager query hits

BOOL CSearchManager::OnQueryHits(const CQueryHit* pHits)
{
	CSingleLock oLock( &m_pSection );
	if ( ! oLock.Lock( 100 ) )
	{
		theApp.Message( MSG_ERROR | MSG_FACILITY_SEARCH,
			_T("Rejecting query hit operation, search manager overloaded.") );
		return FALSE;
	}

	if ( CSearchPtr pSearch = Find( pHits->m_oSearchID ) )
	{
		if ( pHits->IsIPv6Hit() )
			pSearch->OnHostAcknowledge( CManagedSearch::Compress( pHits->m_pAddressIPv6 ) );
		else
			pSearch->OnHostAcknowledge( *(DWORD*)&pHits->m_pAddress );

		while ( pHits != NULL )
		{
			++pSearch->m_nHits;
			pHits = pHits->m_pNext;
		}

		return FALSE;
	}

	// Route it!
	return TRUE;
}

// True if a search of this client owns the GUID. False when the lock is not free within 100 ms,
// and then *pbBusy, when given, is set to true.
bool CSearchManager::IsLocalSearch(const Hashes::Guid& oGUID, bool* pbBusy)
{
	CSingleLock oLock( &m_pSection );
	if ( ! oLock.Lock( 100 ) )
	{
		if ( pbBusy )
			*pbBusy = true;
		return false;
	}

	return ! ! Find( oGUID );
}

//////////////////////////////////////////////////////////////////////
// CSearchManager query status request

WORD CSearchManager::OnQueryStatusRequest(const Hashes::Guid& oGUID)
{
	CSingleLock pLock( &m_pSection );
	if ( pLock.Lock( 100 ) )
	{
		if ( CSearchPtr pSearch = Find( oGUID ) )
		{
			return (WORD)min( DWORD(0xFFFE), pSearch->m_nHits );
		}
	}
	return 0xFFFF;
}

//////////////////////////////////////////////////////////////////////
// CSearchManager GUESS hosts

void CSearchManager::OnGuessHost(const IN_ADDR& oAddress, WORD nPort, BYTE nVersion)
{
	if ( ! Settings.Gnutella1.EnableGuess )
		return;

	CSingleLock oLock( &m_pSection );
	if ( ! oLock.Lock( 100 ) )
		return;

	m_oGuessHosts.OnGuessHost( G1Guess::Endpoint{ oAddress.S_un.S_addr, nPort }, nVersion, GetTickCount64() );
	LogGuessHosts();
}

void CSearchManager::OnGuessHint(const IN_ADDR& oAddress, WORD nPort)
{
	if ( ! Settings.Gnutella1.EnableGuess )
		return;

	CSingleLock oLock( &m_pSection );
	if ( ! oLock.Lock( 100 ) )
		return;

	m_oGuessHosts.OnGuessHint( G1Guess::Endpoint{ oAddress.S_un.S_addr, nPort }, GetTickCount64() );
	LogGuessHosts();
}

// A pong settles a pending key ping of the table, or acks the pending query of the search that owns
// its GUID. Any other pong changes nothing.
void CSearchManager::OnGuessPong(const Hashes::Guid& oGUID, const IN_ADDR& oFrom, const G1Guess::PongItems& oItems)
{
	G1Guess::Pong oPong;
	if ( ! G1Guess::ParsePong( oItems, &oPong ) )
		return;

	CSingleLock oLock( &m_pSection );
	if ( ! oLock.Lock( 100 ) )
		return;

	const G1Guess::Correlator oGuid = GuessCorrelator( oGUID );
	const uint32_t nFromIP = oFrom.S_un.S_addr;
	const ULONGLONG tNow = GetTickCount64();

	if ( m_oGuessHosts.OnKeyPong( oGuid, nFromIP, oPong, tNow ) )
		return;

	for ( POSITION pos = m_pList.GetHeadPosition() ; pos ; )
	{
		CManagedSearch* pSearch = m_pList.GetNext( pos );
		if ( pSearch->IsGuessGUID( oGUID ) )
		{
			pSearch->m_oGuess.OnPong( m_oGuessHosts, nFromIP, oPong, tNow );
			return;
		}
	}
}

// Takes m_pGuessHitSection alone and waits for it, so lock contention rejects no hit. Its holders
// do one bounded map operation and take no lock under it.
G1Guess::HitVerdict CSearchManager::CheckGuessHit(const Hashes::Guid& oGUID, const IN_ADDR& oFrom)
{
	const G1Guess::Correlator oGuid = GuessCorrelator( oGUID );

	CSingleLock oLock( &m_pGuessHitSection, TRUE );
	return m_oGuessHits.OnHit( oGuid, oFrom.S_un.S_addr, GetTickCount64() );
}

// The phase queried nIP: one HitBinding call under the leaf lock, and nothing else.
void CSearchManager::OnGuessQuerySent(const G1Guess::Correlator& oGuessGuid, uint32_t nIP, ULONGLONG tNow)
{
	ASSUME_LOCK( m_pSection );

	CSingleLock oLock( &m_pGuessHitSection, TRUE );
	m_oGuessHits.OnQuery( oGuessGuid, nIP, tNow );
}

// Logs the host counts when they changed, at most once a minute.
void CSearchManager::LogGuessHosts()
{
	ASSUME_LOCK( m_pSection );

	const ULONGLONG tNow = GetTickCount64();
	if ( G1Guess::Elapsed( tNow, m_tGuessLogged ) < GUESS_LOG_INTERVAL )
		return;

	const size_t nProven = m_oGuessHosts.GetProvenCount();
	const size_t nHints = m_oGuessHosts.GetHintCount();
	if ( nProven == m_nGuessLoggedProven && nHints == m_nGuessLoggedHints )
		return;

	m_tGuessLogged = tNow;
	m_nGuessLoggedProven = nProven;
	m_nGuessLoggedHints = nHints;
	theApp.Message( MSG_DEBUG, _T("GUESS hosts: %u proven, %u hints"),
		static_cast< UINT >( nProven ), static_cast< UINT >( nHints ) );
}
