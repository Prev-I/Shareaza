//
// Network.cpp
//
// Copyright (c) Shareaza Development Team, 2002-2017.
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
#include "BTPacket.h"
#include "ChatCore.h"
#include "CrawlSession.h"
#include "Datagrams.h"
#include "DiscoveryServices.h"
#include "Downloads.h"
#include "Firewall.h"
#include "G1Neighbour.h"
#include "G1Packet.h"
#include "G2Addressed.h"
#include "G2Packet.h"
#include "GProfile.h"
#include "Handshakes.h"
#include "HostCache.h"
#include "Library.h"
#include "LocalSearch.h"
#include "Neighbours.h"
#include "Network.h"
#include "HangDetector.h"
#include "QueryHashMaster.h"
#include "QueryHit.h"
#include "QueryKeys.h"
#include "ReservedAddresses.h"
#include "RouteCache.h"
#include "SearchManager.h"
#include "Statistics.h"
#include "Transfers.h"
#include "WebRequest.h"
#include "WndHitMonitor.h"
#include "WndMain.h"
#include "WndSearch.h"
#include "WndSearchMonitor.h"
#include "XML.h"

#include "MiniUPnP.h"		// UPnP tier 0 - MiniUPnPc library
#include "UPnPNAT.h"		// UPnP tier 1 - Windows modern
#include "UPnPFinder.h"		// UPnP tier 2 - Windows legacy
#define UPNP_MAX		2	// UPnP max tier number (0,1,2)

#ifdef _DEBUG
#undef THIS_FILE
static char THIS_FILE[]=__FILE__;
#define new DEBUG_NEW
#endif

inline bool IsValidDomainSymbol(TCHAR c)
{
	return ( ( c == _T('.') ) ||
			 ( c >= _T('a') && c <= _T('z') ) ||
			 ( c >= _T('0') && c <= _T('9') ) ||
			 ( c == _T('-') ) ||
			 ( c >= _T('A') && c <= _T('Z') ) );
}

inline bool IsValidDomain(LPCTSTR pszHost)
{
	if ( ! pszHost || ! *pszHost )
		// Empty
		return false;

	int dot = 0;
	for ( LPCTSTR p = pszHost; *p; ++p )
	{
		if ( ! IsValidDomainSymbol( *p ) )
			// Invalid symbol
			return false;

		if ( *p == _T('.') )
		{
			if ( dot == 0 )
				// Two dots or starting dot
				return false;
			dot = 0;
		}
		else
		{
			++dot;
			if ( dot > 63 )
				// Too long sub-name
				return false;
		}
	}
	if ( dot == 0 )
		// Ending dot
		return false;

	return true;
}

CNetwork Network;

//////////////////////////////////////////////////////////////////////
// CNetwork construction

CNetwork::CNetwork()
	: NodeRoute				( new CRouteCache() )
	, QueryRoute			( new CRouteCache() )
	, QueryKeys				( new CQueryKeys() )
	, UPnPFinder			( NULL )
	, m_nHeartbeat			( 0 )
	, m_nRunningThreadId	( 0 )
	, m_pHost				()
	, m_pHostIPv6			()
	, m_bAutoConnect		( FALSE )
	, m_bConnected			( false )
	, m_tStartedConnecting	( 0 )
	, m_nUPnPTier			( 0 )
	, m_bUPnPPortsForwarded	( TRI_UNKNOWN )
	, m_tUPnPMap			( 0 )
	, m_bHomeNetworkNAT		( FALSE )
	, m_nOwnAddresses		( 0 )
	, m_tOwnAddresses		( 0 )
	, m_bOwnAddressesRead	( false )
	, m_nIncoming			( 0 )
	, m_nFirewallCheckedPort	( 0 )
{
	m_pHost.sin_family = AF_INET;
	m_pHostIPv6.sin6_family = AF_INET6;
}

CNetwork::~CNetwork()
{
}

BOOL CNetwork::Init()
{
	// Start Windows Sockets 1.1
	WSADATA wsaData = {};
	for ( int i = 1; i <= 2; i++ )
	{
		if ( WSAStartup( MAKEWORD( 1, 1 ), &wsaData ) )
			return FALSE;
		if ( MAKEWORD( HIBYTE ( wsaData.wVersion ), LOBYTE( wsaData.wVersion ) ) >= MAKEWORD( 1, 1 ) )
			break;
		if ( i == 2 )
			return FALSE;
		Cleanup();
	}

	return TRUE;
}

// Check, without changing anything, that Windows Firewall lets Shareaza receive traffic on the
// port it listens on. The client has no administrator rights: the installer's firewall option
// creates the rule. Runs on the network thread, so it uses its own CFirewall: COM interfaces
// belong to the apartment of the thread that created them.
void CNetwork::CheckFirewall(WORD nPort)
{
	m_nFirewallCheckedPort = nPort;

	CFirewall oFirewall;
	if ( ! oFirewall.Init() || ! oFirewall.IsFirewallOn() )
		return;

	BOOL bTCP = TRUE, bUDP = TRUE;
	const LONG nPortNumber = static_cast< LONG >( nPort );
	const BOOL bHaveTCP = oFirewall.IsInboundAllowed( theApp.m_strBinaryPath, nPortNumber, NET_FW_IP_PROTOCOL_TCP, &bTCP );
	const BOOL bHaveUDP = oFirewall.IsInboundAllowed( theApp.m_strBinaryPath, nPortNumber, NET_FW_IP_PROTOCOL_UDP, &bUDP );

	// A blocked protocol is reported even when the other query failed
	const BOOL bBlockedTCP = bHaveTCP && ! bTCP;
	const BOOL bBlockedUDP = bHaveUDP && ! bUDP;

	if ( ! bHaveTCP && ! bHaveUDP )
		theApp.Message( MSG_INFO, _T("Windows Firewall: could not check whether incoming connections are allowed.") );
	else if ( bBlockedTCP || bBlockedUDP )
		theApp.Message( MSG_NOTICE, _T("Windows Firewall blocks incoming %s for Shareaza on this network. If Windows treats this network as Public, set it to Private; otherwise run the installer again with the firewall option, or allow Shareaza.exe in Windows Firewall."),
			bBlockedTCP && bBlockedUDP ? _T("TCP and UDP") : ( bBlockedTCP ? _T("TCP") : _T("UDP") ) );
}

void CNetwork::Clear()
{
	// Remove port mappings
	DeletePorts();

	UPnPFinder.Free();
	QueryKeys.Free();
	QueryRoute.Free();
	NodeRoute.Free();

	Cleanup();
}

//////////////////////////////////////////////////////////////////////
// CNetwork attributes

static ExternalAddress::AddressV6 ToAddressV6(const IN6_ADDR& pAddress)
{
	ExternalAddress::AddressV6 oAddress;
	memcpy( oAddress.b, pAddress.u.Byte, sizeof( oAddress.b ) );
	return oAddress;
}

BOOL CNetwork::IsSelfIP(const IN_ADDR& nAddress) const
{
	if ( nAddress.s_addr == INADDR_ANY ||
		 nAddress.s_addr == INADDR_NONE )
	{
		return FALSE;
	}
	if ( nAddress.s_addr == m_pHost.sin_addr.s_addr )
	{
		return TRUE;
	}
	if ( nAddress.s_net == 127 )
	{
		return TRUE;
	}

	CQuickLock oHALock( m_pHASection );
	return m_oExternal.Contains( ntohl( nAddress.s_addr ) );
}

BOOL CNetwork::IsSelfIP(const IN6_ADDR& nAddress) const
{
	if ( IN6_IS_ADDR_UNSPECIFIED( &nAddress ) )
		return FALSE;

	if ( IN6_IS_ADDR_LOOPBACK( &nAddress ) )
		return TRUE;

	if ( IN6_ADDR_EQUAL( &nAddress, &m_pHostIPv6.sin6_addr ) )
		return TRUE;

	CQuickLock oHALock( m_pHASection );
	return m_oExternal.Contains( ToAddressV6( nAddress ) );
}

HINTERNET CNetwork::InternetOpen()
{
	__try
	{
		return ::InternetOpen( Settings.SmartAgent(), INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0 );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		// Something blocked WinAPI (for example application level firewall)
	}

	return NULL;
}

bool CNetwork::InternetConnect()
{
	__try
	{
		return ( ::InternetAttemptConnect( 0 ) == ERROR_SUCCESS );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		// Something blocked WinAPI (for example application level firewall)
	}

	return false;
}

bool CNetwork::IsAvailable() const
{
	DWORD dwState = 0ul;

	__try
	{
		if ( ::InternetGetConnectedState( &dwState, 0 ) )
		{
			if ( !( dwState & INTERNET_CONNECTION_OFFLINE ) )
				return true;
		}
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		// Something blocked WinAPI (for example application level firewall)
	}

	return false;
}

bool CNetwork::IsConnected() const
{
	return m_bConnected;
}

bool CNetwork::IsListening() const
{
	return ( IsConnected() )
		&& ( m_pHost.sin_addr.S_un.S_addr != 0 )
		&& ( m_pHost.sin_port != 0 )
		&& ( Handshakes.IsValid() )
		&& ( Datagrams.IsValid() );
}


bool CNetwork::IsListeningIPv6() const
{
	return ( IsConnected() )
		&& ( !IN6_IS_ADDR_UNSPECIFIED( &m_pHostIPv6.sin6_addr ) )
		&& ( m_pHostIPv6.sin6_port != 0 )
		&& ( Handshakes.IsValid( true ) )
		&& ( Datagrams.IsValid( true ) );
}

bool CNetwork::IsWellConnected() const
{
	return IsConnected() && ( Neighbours.GetStableCount() != 0 );
}

bool CNetwork::IsStable() const
{
#ifdef LAN_MODE
	return IsListening();
#else // LAN_MODE
	return IsListening() && IsWellConnected();
#endif // LAN_MODE
}

BOOL CNetwork::IsFirewalled(int nCheck) const
{
#ifdef LAN_MODE
	UNUSED_ALWAYS( nCheck );
	return FALSE;
#else // LAN_MODE
	if ( Settings.Connection.FirewallState == CONNECTION_OPEN )	// CHECK_BOTH, CHECK_TCP, CHECK_UDP, CHECK_TCP6, CHECK_UDP6
		return FALSE;		// We know we are not firewalled on both TCP and UDP
	else if ( nCheck == CHECK_IP )
		return IsFirewalledAddress( &Network.m_pHost.sin_addr ) || IsReserved( &Network.m_pHost.sin_addr );
	else if ( nCheck == CHECK_IP6 )
		return IsFirewalledAddress( &Network.m_pHostIPv6.sin6_addr ) || IsReserved( &Network.m_pHostIPv6.sin6_addr );
	else if ( Settings.Connection.FirewallState == CONNECTION_OPEN_TCPONLY && nCheck == CHECK_TCP )
		return FALSE;		// We know we are not firewalled on TCP port
	else if ( Settings.Connection.FirewallState == CONNECTION_OPEN_UDPONLY && nCheck == CHECK_UDP )
		return FALSE;		// We know we are not firewalled on UDP port
	else if ( Settings.Connection.FirewallState == CONNECTION_AUTO )
	{
		// Open only with a proof from outside that is still valid: Reachability.h
		bool bTCPProof, bUDPProof, bTCP6Proof, bUDP6Proof;
		{
			CQuickLock oLock( m_pReachSection );
			const uint32_t tNow = ReachabilityNow();
			bTCPProof = m_oProofTCP.Valid( tNow );
			bUDPProof = m_oProofUDP.Valid( tNow );
			bTCP6Proof = m_oProofTCP6.Valid( tNow );
			bUDP6Proof = m_oProofUDP6.Valid( tNow );
		}
		return Reachability::FirewalledOnAuto( nCheck,
			bTCPProof && IsListening(),
			bUDPProof && Datagrams.IsValid(),
			bTCP6Proof && IsListeningIPv6(),
			bUDP6Proof && Datagrams.IsValid( true ) );
	}
	return TRUE;			// We know we are firewalled
#endif // LAN_MODE
}

DWORD CNetwork::GetStableTime() const
{
	return IsStable() ? Handshakes.GetStableTime() : 0;
}

BOOL CNetwork::IsConnectedTo(const IN_ADDR* pAddress) const
{
	return IsSelfIP( *pAddress ) ||
		Handshakes.IsConnectedTo( pAddress ) ||
		Neighbours.Get( *pAddress ) ||
		Transfers.IsConnectedTo( pAddress );
}

BOOL CNetwork::IsConnectedTo(const IN6_ADDR* pAddress) const
{
	return IsSelfIP( *pAddress ) ||
		Handshakes.IsConnectedTo( pAddress ) ||
		Neighbours.Get( *pAddress ) ||
		Transfers.IsConnectedTo( pAddress );
}

BOOL CNetwork::ReadyToTransfer(DWORD tNow) const
{
	if ( !IsConnected() )
		return FALSE;

	// If a connection isn't needed for transfers, we can start any time
	if ( !Settings.Connection.RequireForTransfers )
		return TRUE;

	// If we have not started connecting, we're not ready to transfer.
	if ( m_tStartedConnecting == 0 )
		return FALSE;

	// We should wait a short time after starting the connection sequence before starting downloads
	if ( Settings.Connection.SlowConnect )
		return ( ( tNow - m_tStartedConnecting ) > 8000 );		// 8 seconds for XPsp2 users
	else
		return ( ( tNow - m_tStartedConnecting ) > 4000 );		// 4 seconds for others
}

//////////////////////////////////////////////////////////////////////
// CNetwork connection

BOOL CNetwork::Connect(BOOL bAutoConnect)
{
	if ( theApp.m_bClosing )
		return FALSE;

	CSingleLock pLock( &m_pSection, TRUE );

	if ( bAutoConnect )
	{
		m_bAutoConnect = TRUE;
	}

	// If we are already connected exit.
	if ( IsConnected() )
		return TRUE;

	m_tStartedConnecting	= GetTickCount();
	// While Disconnect waits for the network thread to end, this starts nothing: connect again later
	BeginThread( "Network" );

	return TRUE;
}

//////////////////////////////////////////////////////////////////////
// CNetwork disconnect

void CNetwork::Disconnect()
{
	CSingleLock pLock( &m_pSection, TRUE );

	if ( !IsConnected() )
		return;

	theApp.Message( MSG_INFO, _T("") );
	theApp.Message( MSG_NOTICE, IDS_NETWORK_DISCONNECTING );

	m_bAutoConnect			= FALSE;
	m_tStartedConnecting	= 0;

	const DWORD nThreadID = GetThreadID();

	pLock.Unlock();

	CloseThread();

	// A network thread ended by force never reaches its own reset of this id. A thread that
	// Connect() started since then keeps its own.
	InterlockedCompareExchange( &m_nRunningThreadId, 0, (LONG)nThreadID );
}

//////////////////////////////////////////////////////////////////////
// CNetwork host connection

BOOL CNetwork::ConnectTo(LPCTSTR pszAddress, int nPort, PROTOCOLID nProtocol, BOOL bNoUltraPeer)
{
	if ( nPort <= 0 || nPort > USHRT_MAX )
	{
		nPort = protocolPorts[ ( nProtocol == PROTOCOL_ANY ) ? PROTOCOL_NULL : nProtocol ];
	}

	SOCKADDR_IN6 saHost;
	if ( IPv6FromString( pszAddress, &saHost ) )
	{
		if ( saHost.sin6_port == 0 )
			saHost.sin6_port = htons( nPort );

		// It's IPv6 address
		HostCache.ForProtocol( nProtocol )->AddIPv6( &saHost.sin6_addr, ntohs( saHost.sin6_port ), NULL );

		Neighbours.ConnectTo( saHost.sin6_addr, ntohs( saHost.sin6_port ), nProtocol, FALSE, bNoUltraPeer );
		return TRUE;
	}
	else
	{
		// Try to quick resolve dotted IP address
		SOCKADDR_IN saHost;
		if ( ! Resolve( pszAddress, nPort, &saHost, FALSE ) )
			// Bad address
			return FALSE;

		if ( saHost.sin_addr.s_addr != INADDR_ANY )
		{
			// It's dotted IP address
			HostCache.ForProtocol( nProtocol )->Add( &saHost.sin_addr, ntohs( saHost.sin_port ), NULL );

			Neighbours.ConnectTo( saHost.sin_addr, ntohs( saHost.sin_port ), nProtocol, FALSE, bNoUltraPeer );
			return TRUE;
		}
	}

	return AsyncResolve( pszAddress, (WORD)nPort, nProtocol, bNoUltraPeer ? (BYTE)RESOLVE_CONNECT : (BYTE)RESOLVE_CONNECT_ULTRAPEER );
}

//////////////////////////////////////////////////////////////////////
// CNetwork local IP acquisition and sending

BOOL CNetwork::AcquireLocalAddress(AddressSource nSource, SOCKET hSocket, bool bPort, const IN_ADDR* pFromAddress, const IN6_ADDR* pFromIPv6Address)
{
	// Ask the socket what it thinks our IP address on this end is
	SOCKADDR_IN pAddress = {};
	int nSockLen = sizeof( pAddress );
	if ( getsockname( hSocket, (SOCKADDR*)&pAddress, &nSockLen ) != 0 )
	{
		SOCKADDR_IN6 pAddress = {};
		nSockLen = sizeof( pAddress );
		if ( getsockname( hSocket, (SOCKADDR*)&pAddress, &nSockLen ) != 0 )
			return FALSE;

		if ( bPort && pAddress.sin6_port )
			return AcquireLocalAddress( nSource, pAddress.sin6_addr, ntohs( pAddress.sin6_port ), pFromIPv6Address );
		else
			return AcquireLocalAddress( nSource, pAddress.sin6_addr, 0, pFromIPv6Address );
	}
	else
		return AcquireLocalAddress( nSource, pAddress.sin_addr, 0, pFromAddress );
}

BOOL CNetwork::AcquireLocalAddress(AddressSource nSource, LPCTSTR pszHeader, WORD nPort, const IN_ADDR* pFromAddress, const IN6_ADDR* pFromIPv6Address)
{
	int nIPb1, nIPb2, nIPb3, nIPb4;
	if ( _stscanf( pszHeader, _T("%i.%i.%i.%i"), &nIPb1, &nIPb2, &nIPb3, &nIPb4 ) != 4 ||
		nIPb1 < 0 || nIPb1 > 255 ||
		nIPb2 < 0 || nIPb2 > 255 ||
		nIPb3 < 0 || nIPb3 > 255 ||
		nIPb4 < 0 || nIPb4 > 255 )
	{
		SOCKADDR_IN6 pHost;

		if ( IPv6FromString( pszHeader, &pHost ) )
			return AcquireLocalAddress( nSource, pHost.sin6_addr, nPort, pFromIPv6Address );
		else
			return FALSE;
	}

	IN_ADDR pAddress;
	pAddress.S_un.S_un_b.s_b1 = (BYTE)nIPb1;
	pAddress.S_un.S_un_b.s_b2 = (BYTE)nIPb2;
	pAddress.S_un.S_un_b.s_b3 = (BYTE)nIPb3;
	pAddress.S_un.S_un_b.s_b4 = (BYTE)nIPb4;
	return AcquireLocalAddress( nSource, pAddress, nPort, pFromAddress );
}

BOOL CNetwork::AcquireLocalAddress(AddressSource nSource, const IN_ADDR& pAddress, WORD nPort, const IN_ADDR* pFromAddress)
{
	if ( nPort )
		m_pHost.sin_port = htons( nPort );

	if ( pAddress.s_addr == INADDR_ANY ||
		 pAddress.s_addr == INADDR_NONE )
		return FALSE;

	if ( IsReserved( &pAddress ) )
		return FALSE;

	// A public address: ExternalAddress.h. The proofs of reachability belong to the address they
	// were made for; m_pReachSection is taken after m_pHASection is released.
	if ( ExternalAddress::IsPublic( ntohl( pAddress.s_addr ) ) )
	{
		ExternalAddress::Result oResult = {};
		{
			CQuickLock oHALock( m_pHASection );
			oResult = m_oExternal.Report( nSource, ntohl( pAddress.s_addr ),
				pFromAddress ? ntohl( pFromAddress->s_addr ) : 0,
				ntohl( m_pHost.sin_addr.s_addr ), ReachabilityNow() );
			if ( oResult.nVerdict == ExternalAddress::Verdict::Adopt )
				m_pHost.sin_addr.s_addr = pAddress.s_addr;
		}
		if ( oResult.nVerdict == ExternalAddress::Verdict::Adopt )
			theApp.Message( MSG_INFO, _T("External address is now %s."), (LPCTSTR)CString( inet_ntoa( pAddress ) ) );
		if ( oResult.bReplaced )
			ClearReachability( false );
		return TRUE;
	}

	if ( m_pHost.sin_addr.s_addr != pAddress.s_addr )
	{
		if ( pFromAddress != NULL && ! IsValidAddressFor( pFromAddress, &pAddress ) )
			return FALSE;

		int nNet = GetNetworkLevel( &pAddress );

		if ( nNet == 1 ) // local area network
			m_bHomeNetworkNAT = TRUE;

		if ( nNet >= 3 ) // loopback or reserved
			return FALSE;


		CQuickLock oHALock( m_pHASection );

		if ( nSource == AddressSource::Local )
			m_oExternal.OwnV4().AddLocal( ntohl( pAddress.s_addr ) );

		if ( IsFirewalledAddress( &pAddress ) )
			return FALSE;

		// Allow real IP only

		int nMyNet = GetNetworkLevel( &m_pHost.sin_addr );

		if ( nMyNet >= nNet )
		{
			if ( m_pHost.sin_addr.s_addr )
				m_oExternal.OwnV4().AddHeld( ntohl( m_pHost.sin_addr.s_addr ) );
			m_oExternal.OwnV4().AddHeld( ntohl( pAddress.s_addr ) );

			m_pHost.sin_addr.s_addr = pAddress.s_addr;
		}
	}

	return TRUE;
}

BOOL CNetwork::AcquireLocalAddress(AddressSource nSource, const IN6_ADDR& pAddress, WORD nPort, const IN6_ADDR* pFromAddress)
{
	// IPv6 is opt-in: with it off, our IPv6 address stays unknown and is never sent
	if ( ! Settings.Connection.EnableIPv6 )
		return FALSE;

	if ( nPort )
		m_pHostIPv6.sin6_port = htons( nPort );

	int nFromNet = GetNetworkLevel( pFromAddress );
	int nNet = GetNetworkLevel( &pAddress );
	int nMyNet = GetNetworkLevel( &m_pHostIPv6.sin6_addr );

	// An address of the internet level: ExternalAddress.h
	if ( nNet == 0 )
	{
		const ExternalAddress::AddressV6 oAddress = ToAddressV6( pAddress );

		ExternalAddress::Result oResult = {};
		{
			CQuickLock oHALock( m_pHASection );
			oResult = m_oExternal.Report( nSource, oAddress, ToAddressV6( m_pHostIPv6.sin6_addr ) );
			if ( oResult.nVerdict == ExternalAddress::Verdict::Adopt )
				m_pHostIPv6.sin6_addr = pAddress;
		}
		if ( oResult.nVerdict == ExternalAddress::Verdict::Adopt )
			theApp.Message( MSG_INFO, _T("External IPv6 address is now %s."), (LPCTSTR)IPv6ToString( &pAddress, false ) );
		if ( oResult.bReplaced )
			ClearReachability( true );
		return TRUE;
	}

	if ( ! pFromAddress || ( nFromNet < 4 && nFromNet >= nNet ) )
	{
		if ( nNet >= 3 ) // loopback or reserved
			return FALSE;

		CQuickLock oHALock( m_pHASection );

		if ( nSource == AddressSource::Local )
			m_oExternal.OwnV6().AddLocal( ToAddressV6( pAddress ) );

		if ( nMyNet >= nNet )
		{
			if ( ! IN6_IS_ADDR_UNSPECIFIED( &m_pHostIPv6.sin6_addr ) )
				m_oExternal.OwnV6().AddHeld( ToAddressV6( m_pHostIPv6.sin6_addr ) );
			m_oExternal.OwnV6().AddHeld( ToAddressV6( pAddress ) );

			m_pHostIPv6.sin6_addr = pAddress;
		}
	}
	return TRUE;
}

//////////////////////////////////////////////////////////////////////
// CNetwork GGUID generation

void CNetwork::CreateID(Hashes::Guid& oID)
{
	VERIFY( SUCCEEDED( CoCreateGuid( reinterpret_cast<GUID*>( &oID[ 0 ] ) ) ) );
	VERIFY( oID.validate() );
}

//////////////////////////////////////////////////////////////////////
// CNetwork name resolution

BOOL CNetwork::Resolve(LPCTSTR pszHost, int nPort, SOCKADDR_IN* pHost, BOOL bNames)
{
	ZeroMemory( pHost, sizeof(*pHost) );
	pHost->sin_family	= PF_INET;
	pHost->sin_port		= htons( u_short( nPort ) );

	if ( pszHost == NULL || *pszHost == 0 ) return FALSE;

	CString strHost( pszHost );

	int nColon = strHost.Find( ':' );

	if ( nColon >= 0 )
	{
		if ( _stscanf( strHost.Mid( nColon + 1 ), _T("%i"), &nPort ) == 1 )
		{
			pHost->sin_port = htons( u_short( nPort ) );
		}

		strHost = strHost.Left( nColon );
	}

	if ( ! IsValidDomain( strHost ) )
		return FALSE;

	CT2CA pszaHost( (LPCTSTR)strHost );

	DWORD dwIP = inet_addr( pszaHost );

	if ( dwIP == INADDR_NONE )
	{
		if ( ! bNames ) return TRUE;

		HOSTENT* pLookup = gethostbyname( pszaHost );

		if ( pLookup == NULL ) return FALSE;

		CopyMemory( &pHost->sin_addr, pLookup->h_addr, sizeof pHost->sin_addr );
	}
	else
	{
		CopyMemory( &pHost->sin_addr, &dwIP, sizeof pHost->sin_addr );
	}

	return TRUE;
}

BOOL CNetwork::AsyncResolve(LPCTSTR pszAddress, WORD nPort, PROTOCOLID nProtocol, BYTE nCommand)
{
	theApp.Message( MSG_INFO, IDS_NETWORK_RESOLVING, pszAddress );

	auto_ptr< ResolveStruct > pResolve( new ResolveStruct );
	if ( pResolve.get() )
	{
		pResolve->m_sAddress = pszAddress;
		pResolve->m_nProtocol = nProtocol;
		pResolve->m_nPort = nPort;
		pResolve->m_nCommand = nCommand;

		HANDLE hAsync = WSAAsyncGetHostByName( AfxGetMainWnd()->GetSafeHwnd(), WM_WINSOCK,
			CT2CA( pszAddress ), pResolve->m_pBuffer, MAXGETHOSTSTRUCT );
		if ( hAsync )
		{
			CQuickLock pLock( m_pLookupsSection );
			m_pLookups.SetAt( hAsync, pResolve.release() );
			DEBUG_ONLY( theApp.Message( MSG_DEBUG, _T("Network name resolver has %u pending requests."), m_pLookups.GetCount() ) );
			return TRUE;
		}
	}

	theApp.Message( MSG_ERROR, IDS_NETWORK_RESOLVE_FAIL, pszAddress );

	return FALSE;
}

UINT CNetwork::GetResolveCount() const
{
	CQuickLock pLock( m_pLookupsSection );

	return (UINT)m_pLookups.GetCount();
}

CNetwork::ResolveStruct* CNetwork::GetResolve(HANDLE hAsync)
{
	CQuickLock pLock( m_pLookupsSection );

	ResolveStruct* pResolve = NULL;
	if ( m_pLookups.Lookup( hAsync, pResolve ) )
		m_pLookups.RemoveKey( hAsync );

	DEBUG_ONLY( theApp.Message( MSG_DEBUG, _T("Network name resolver has %u pending requests."), m_pLookups.GetCount() ) );

	return pResolve;
}

void CNetwork::ClearResolve()
{
	CQuickLock pLock( m_pLookupsSection );

	for ( POSITION pos = m_pLookups.GetStartPosition() ; pos ; )
	{
		HANDLE pAsync;
		ResolveStruct* pResolve;
		m_pLookups.GetNextAssoc( pos, pAsync, pResolve );
		WSACancelAsyncRequest( pAsync );
		delete pResolve;
	}
	m_pLookups.RemoveAll();
}

BOOL CNetwork::IsValidAddressFor(const IN_ADDR* pForAddress, const IN_ADDR* pAddress) const
{
	ASSERT( pForAddress && pAddress );

	if ( pForAddress == NULL || pAddress == NULL )
		return FALSE;

	if ( pForAddress->s_net == 127 && pAddress->s_net == 127 ) // Loopback
		return TRUE;

	if ( IsReserved( pAddress ) )
		return FALSE;

	if ( ! IsLocalAreaNetwork( pAddress ) ) // This internet address valid for all
		return TRUE;

	// Here pAddress is home or LAN

	if ( pForAddress->s_net == 127 ) // For loopback valid all
		return TRUE;
	
	if ( ! IsLocalAreaNetwork( pForAddress ) ) // pForAddress is internet address and pAddress in not
		return FALSE;

	if ( IsHomeNetwork( pForAddress ) ) // For home network host valid all
		return TRUE;
	
	// Here pForAddress is local area network

	if ( m_bHomeNetworkNAT &&
		 IsHomeNetwork( pAddress ) )
		return FALSE;
		
	// pForAddress and pAddress in local area network 
	return TRUE;
}

BOOL CNetwork::IsValidAddressFor(const IN6_ADDR* pForAddress, const IN6_ADDR* pAddress) const
{
	if ( pForAddress == NULL || pAddress == NULL )
		return FALSE;

	if ( IN6_IS_ADDR_UNSPECIFIED( pForAddress ) && ! IN6_IS_ADDR_GLOBAL( pAddress ) )
		return FALSE;

	if ( GetNetworkLevel( pForAddress ) < GetNetworkLevel( pAddress ) )
		return FALSE;

	return TRUE;
}

int CNetwork::GetNetworkLevel( const IN_ADDR* pAddress ) const
{
	if ( pAddress == NULL )
		return 5; // null

	if ( pAddress->s_net == 127 ) 
		return 3; // loopback

	if ( IsReserved( pAddress ) )
		return 4; // reserved

	if ( IsHomeNetwork( pAddress ) )
		return 2; // home network

	if ( IsLocalAreaNetwork( pAddress ) )
		return 1; // local area network

	return 0; // internet
}

int CNetwork::GetNetworkLevel( const IN6_ADDR* pAddress ) const
{
	if ( pAddress == NULL )
		return 5; // null

	if ( IN6_IS_ADDR_LOOPBACK( pAddress ) ) 
		return 3; // loopback

	if ( IsReserved( pAddress ) )
		return 4; // reserved

	if ( IN6_IS_ADDR_LINKLOCAL( pAddress ) )
		return 2; // home network

	if ( IN6_IS_ADDR_SITELOCAL( pAddress ) )
		return 1; // local area network

	return 0; // internet
}

IN_ADDR CNetwork::GetMyAddressFor( const IN_ADDR* pAddress ) const
{
	IN_ADDR nMyHomeAddress = { 0 };
	IN_ADDR nMyLanAddress = { 0 };
	IN_ADDR nMyInternetAddress = { 0 };


	int nNet = GetNetworkLevel( pAddress );

	if ( nNet <= 1 && IsSelfIP( *pAddress ) )
		nNet++;

	if ( nNet == 3 ) // loopback
	{
		IN_ADDR nMyAddress = { 0 };
		nMyAddress.S_un.S_addr = 0x0100007f; // 127.0.0.1 (loopback)
		return nMyAddress;
	}

	switch ( GetNetworkLevel( &m_pHost.sin_addr ) )
	{
	case 2:
		if ( nNet == 2 ) // For home network host
			return m_pHost.sin_addr; // Our home address
		else
			nMyHomeAddress = m_pHost.sin_addr;
	break;
	case 1:
		if ( nNet == 1 ) // For Local Area Network host
			return m_pHost.sin_addr; // Our LAN address
		else
			nMyLanAddress = m_pHost.sin_addr;
	break;
	case 0:
		if ( nNet == 0 || nNet >= 4 ) // For null, reserved or internet host
			return m_pHost.sin_addr; // Our internet address
		else
			nMyInternetAddress = m_pHost.sin_addr;
	break;
	}

	uint32_t pOwn[ ExternalAddress::kLocal + ExternalAddress::kHeld ];
	size_t nOwn = 0;
	{
		CQuickLock oHALock( m_pHASection );
		for ( ; nOwn < m_oExternal.OwnV4().Count(); ++nOwn )
			pOwn[ nOwn ] = m_oExternal.OwnV4()[ nOwn ];
	}

	for ( size_t i = 0; i < nOwn; ++i )
	{
		IN_ADDR nMyAddress = { 0 };
		nMyAddress.s_addr = htonl( pOwn[ i ] );

		if ( m_pHost.sin_addr.s_addr == nMyAddress.s_addr )
			continue;

		switch ( GetNetworkLevel( &nMyAddress ) )
		{
		case 2:
			if ( nNet == 2 ) // For home network host
				return nMyAddress; // Our home address
			else
				nMyHomeAddress = nMyAddress;
		break;
		case 1:
			if ( nNet == 1 ) // For Local Area Network host
				return nMyAddress; // Our LAN address
			else
				nMyLanAddress = nMyAddress;
		break;
		case 0:
			if ( nNet == 0 || nNet >= 4 ) // For null, reserved or internet host
				return nMyAddress; // Our internet address
			else
				nMyInternetAddress = nMyAddress;
		break;
		}
	}

	if ( nNet == 2 && // For home host
		 nMyLanAddress.S_un.S_addr ) // It can not be that we do not know our home address, but we know the LAN address.
		return nMyLanAddress;
	
	if ( nNet == 1 &&  // For Local Area Network host
		 nMyHomeAddress.S_un.S_addr ) // Perhaps we are connected to a local network without a home router.
		return nMyHomeAddress;
	
	// By default we give our internet address or zero net.
	return nMyInternetAddress;
}

IN6_ADDR CNetwork::GetMyAddressFor( const IN6_ADDR* pAddress ) const
{
	IN6_ADDR nMyHomeAddress = {};
	IN6_ADDR nMyLanAddress = {};
	IN6_ADDR nMyInternetAddress = {};


	int nNet = GetNetworkLevel( pAddress );

	if ( nNet <= 1 && IsSelfIP( *pAddress ) )
		nNet++;

	if ( nNet == 3 ) // loopback
		return in6addr_loopback;

	switch ( GetNetworkLevel( &m_pHostIPv6.sin6_addr ) )
	{
	case 2:
		if ( nNet == 2 ) // For home network host
			return m_pHostIPv6.sin6_addr; // Our home address
		else
			nMyHomeAddress = m_pHostIPv6.sin6_addr;
	break;
	case 1:
		if ( nNet == 1 ) // For Local Area Network host
			return m_pHostIPv6.sin6_addr; // Our LAN address
		else
			nMyLanAddress = m_pHostIPv6.sin6_addr;
	break;
	case 0:
		if ( nNet == 0 || nNet >= 4 ) // For null, reserved or internet host
			return m_pHostIPv6.sin6_addr; // Our internet address
		else
			nMyInternetAddress = m_pHostIPv6.sin6_addr;
	break;
	}

	ExternalAddress::AddressV6 pOwn[ ExternalAddress::kLocal + ExternalAddress::kHeld ];
	size_t nOwn = 0;
	{
		CQuickLock oHALock( m_pHASection );
		for ( ; nOwn < m_oExternal.OwnV6().Count(); ++nOwn )
			pOwn[ nOwn ] = m_oExternal.OwnV6()[ nOwn ];
	}

	for ( size_t i = 0; i < nOwn; ++i )
	{
		IN6_ADDR nMyAddress;
		memcpy( nMyAddress.u.Byte, pOwn[ i ].b, sizeof( pOwn[ i ].b ) );

		if ( IN6_ADDR_EQUAL( &m_pHostIPv6.sin6_addr, &nMyAddress ) )
			continue;

		// An own address that is not public, such as a unique local one, is never given out
		if ( ! ExternalAddress::Giveable( pOwn[ i ], GetNetworkLevel( &nMyAddress ) == 0 ) )
			continue;

		switch ( GetNetworkLevel( &nMyAddress ) )
		{
		case 2:
			if ( nNet == 2 ) // For home network host
				return nMyAddress; // Our home address
			else
				nMyHomeAddress = nMyAddress;
		break;
		case 1:
			if ( nNet == 1 ) // For Local Area Network host
				return nMyAddress; // Our LAN address
			else
				nMyLanAddress = nMyAddress;
		break;
		case 0:
			if ( nNet == 0 || nNet >= 4 ) // For null, reserved or internet host
				return nMyAddress; // Our internet address
			else
				nMyInternetAddress = nMyAddress;
		break;
		}
	}

	if ( nNet == 2 && // For home host
		 !IN6_IS_ADDR_UNSPECIFIED( &nMyLanAddress ) ) // It can not be that we do not know our home address, but we know the LAN address.
		return nMyLanAddress;
	
	if ( nNet == 1 &&  // For Local Area Network host
		 !IN6_IS_ADDR_UNSPECIFIED( &nMyHomeAddress ) ) // Perhaps we are connected to a local network without a home router.
		return nMyHomeAddress;
	
	// By default we give our internet address or zero net.
	return nMyInternetAddress;
}

BOOL CNetwork::IsHomeNetwork(const IN_ADDR* pAddress) const
{
	if ( ! IsLocalAreaNetwork( pAddress ) )
		return FALSE;

	if ( ( pAddress->S_un.S_addr & 0xFFFF ) == 0xFEA9 ) // 169.254.0.0/16
		return TRUE;	

	// Take an IP address table
	char mib[ sizeof(MIB_IPADDRTABLE) + 32 * sizeof(MIB_IPADDRROW) ];
	ULONG nSize = sizeof(mib);
	PMIB_IPADDRTABLE ipAddr = (PMIB_IPADDRTABLE)mib;

	if ( GetIpAddrTable( ipAddr, &nSize, TRUE ) == NO_ERROR )
	{
		DWORD nCount = ipAddr->dwNumEntries;
		for ( DWORD nIf = 0 ; nIf < nCount ; nIf++ )
		{
			DWORD dwAddr = ipAddr->table[ nIf ].dwAddr;
			DWORD dwMask = ipAddr->table[ nIf ].dwMask;
			
			if ( dwAddr == 0x0100007f || dwAddr == 0x0 ) // loopback or 0.0.0.0
				continue; 
			
			IN_ADDR nMyAddress = { 0 };
			nMyAddress.S_un.S_addr = dwAddr;
			
			if ( ! IsLocalAreaNetwork( &nMyAddress ) ) 
				continue;
			
			if ( ( dwAddr & dwMask ) == ( pAddress->S_un.S_addr & dwMask ) ) // We check that the address in the same subnet
			{
				MIB_IFROW ifRow = {};
				ifRow.dwIndex = ipAddr->table[ nIf ].dwIndex;
				// Check interface
				if ( GetIfEntry( &ifRow ) != NO_ERROR || ifRow.dwAdminStatus != MIB_IF_ADMIN_STATUS_UP )
					continue;

				return TRUE;
			}
		}
	}
	return FALSE;
}

BOOL CNetwork::IsLocalAreaNetwork(const IN_ADDR* pAddress) const
{
	if ( ( pAddress->S_un.S_addr & 0xFFFF ) == 0xA8C0 )	// 192.168.0.0/16
		return TRUE;
	if ( ( pAddress->S_un.S_addr & 0xFFFF ) == 0xFEA9 )	// 169.254.0.0/16
		return TRUE;
	if ( ( pAddress->S_un.S_addr & 0xF0FF ) == 0x10AC )	// 172.16.0.0/12
		return TRUE;
	if ( ( pAddress->S_un.S_addr & 0xFF ) == 0x0A )		// 10.0.0.0/8
		return TRUE;
	return FALSE;
}

void CNetwork::RefreshOwnAddresses()
{
	ASSUME_LOCK( m_pSection );

	// The address table is read again at most every 30 s. When it cannot be read it is empty, and
	// m_bOwnAddressesRead stays false.
	const DWORD tNow = GetTickCount();
	if ( ! m_tOwnAddresses || tNow - m_tOwnAddresses >= 30000 )
	{
		m_tOwnAddresses = tNow ? tNow : 1;
		m_nOwnAddresses = 0;
		m_bOwnAddressesRead = false;

		std::vector< DWORD > pBuffer( ( sizeof( MIB_IPADDRTABLE ) + _countof( m_pOwnAddresses ) * sizeof( MIB_IPADDRROW ) ) / sizeof( DWORD ) + 1 );
		ULONG nSize = ULONG( pBuffer.size() * sizeof( DWORD ) );
		DWORD nResult = GetIpAddrTable( (PMIB_IPADDRTABLE)pBuffer.data(), &nSize, FALSE );
		if ( nResult == ERROR_INSUFFICIENT_BUFFER )
		{
			pBuffer.resize( nSize / sizeof( DWORD ) + 1 );
			nSize = ULONG( pBuffer.size() * sizeof( DWORD ) );
			nResult = GetIpAddrTable( (PMIB_IPADDRTABLE)pBuffer.data(), &nSize, FALSE );
		}
		if ( nResult != NO_ERROR )
		{
			theApp.Message( MSG_DEBUG, _T("Could not read the IPv4 address table (error %lu)."), nResult );
		}
		else
		{
			m_bOwnAddressesRead = true;
			const MIB_IPADDRTABLE* pTable = (const MIB_IPADDRTABLE*)pBuffer.data();
			for ( DWORD i = 0; i < pTable->dwNumEntries && m_nOwnAddresses < _countof( m_pOwnAddresses ); ++i )
			{
				const MIB_IPADDRROW& oRow = pTable->table[ i ];
				if ( oRow.wType & ( MIB_IPADDR_DISCONNECTED | MIB_IPADDR_DELETED ) )
					continue;
				m_pOwnAddresses[ m_nOwnAddresses ].nAddress = ntohl( oRow.dwAddr );
				m_pOwnAddresses[ m_nOwnAddresses ].nMask = ntohl( oRow.dwMask );
				++m_nOwnAddresses;
			}
		}
	}
}

bool CNetwork::IsOutside(const IN_ADDR* pAddress)
{
	ASSUME_LOCK( m_pSection );

	RefreshOwnAddresses();

	// Without the table of own addresses no host is known to be outside.
	if ( ! m_bOwnAddressesRead )
		return false;

	return Reachability::IsOutsideV4( ntohl( pAddress->S_un.S_addr ), m_pOwnAddresses, m_nOwnAddresses ) &&
		! IsSelfIP( *pAddress );
}

bool CNetwork::IsOutside(const IN6_ADDR* pAddress) const
{
	std::vector< uint8_t > pOwn;
	{
		CQuickLock oHALock( m_pHASection );
		pOwn.reserve( ( m_oExternal.OwnV6().Count() + 1 ) * 16 );
		const uint8_t* pHost = (const uint8_t*)&m_pHostIPv6.sin6_addr;
		pOwn.insert( pOwn.end(), pHost, pHost + 16 );
		for ( size_t i = 0; i < m_oExternal.OwnV6().Count(); ++i )
		{
			const uint8_t* pAddressOwn = m_oExternal.OwnV6()[ i ].b;
			pOwn.insert( pOwn.end(), pAddressOwn, pAddressOwn + 16 );
		}
	}

	return Reachability::IsOutsideV6( (const uint8_t*)pAddress,
		(const uint8_t (*)[ 16 ])pOwn.data(), pOwn.size() / 16 ) && ! IsSelfIP( *pAddress );
}

//////////////////////////////////////////////////////////////////////
// CNetwork reachability from outside

uint32_t CNetwork::ReachabilityNow()
{
	return static_cast< uint32_t >( GetTickCount64() / 1000 );
}

void CNetwork::OnDatagramSent(const SOCKADDR_IN* pHost)
{
	CQuickLock oLock( m_pReachSection );
	m_oContacted.Add( false, (const uint8_t*)&pHost->sin_addr, ReachabilityNow() );
}

void CNetwork::OnDatagramSent(const SOCKADDR_IN6* pHost)
{
	CQuickLock oLock( m_pReachSection );
	m_oContacted.Add( true, (const uint8_t*)&pHost->sin6_addr, ReachabilityNow() );
}

void CNetwork::OnDatagramReceived(const SOCKADDR_IN* pHost)
{
	CQuickLock oLock( m_pReachSection );
	m_oContacted.Refresh( false, (const uint8_t*)&pHost->sin_addr, ReachabilityNow() );
}

void CNetwork::OnDatagramReceived(const SOCKADDR_IN6* pHost)
{
	CQuickLock oLock( m_pReachSection );
	m_oContacted.Refresh( true, (const uint8_t*)&pHost->sin6_addr, ReachabilityNow() );
}

void CNetwork::OnRelayedPong(const SOCKADDR_IN* pHost)
{
	ASSUME_LOCK( m_pSection );

	{
		CQuickLock oLock( m_pReachSection );
		if ( ! m_oRelayPing.Pending( ReachabilityNow() ) )
			return;
	}

	const bool bOutside = IsOutside( &pHost->sin_addr );

	bool bFirst = false;
	{
		CQuickLock oLock( m_pReachSection );
		const uint32_t tNow = ReachabilityNow();
		if ( Reachability::AcceptRelayedPong( m_oRelayPing.Pending( tNow ), bOutside,
			m_oContacted.Contains( false, (const uint8_t*)&pHost->sin_addr, tNow ) ) )
		{
			bFirst = ! m_oProofUDP.Valid( tNow );
			m_oProofUDP.Record( tNow );
		}
	}
	if ( bFirst )
		theApp.Message( MSG_INFO, _T("UDP port is reachable from outside (IPv4).") );
}

void CNetwork::OnRelayedPong(const SOCKADDR_IN6* pHost)
{
	{
		CQuickLock oLock( m_pReachSection );
		if ( ! m_oRelayPing6.Pending( ReachabilityNow() ) )
			return;
	}

	const bool bOutside = IsOutside( &pHost->sin6_addr );

	bool bFirst = false;
	{
		CQuickLock oLock( m_pReachSection );
		const uint32_t tNow = ReachabilityNow();
		if ( Reachability::AcceptRelayedPong( m_oRelayPing6.Pending( tNow ), bOutside,
			m_oContacted.Contains( true, (const uint8_t*)&pHost->sin6_addr, tNow ) ) )
		{
			bFirst = ! m_oProofUDP6.Valid( tNow );
			m_oProofUDP6.Record( tNow );
		}
	}
	if ( bFirst )
		theApp.Message( MSG_INFO, _T("UDP port is reachable from outside (IPv6).") );
}

bool CNetwork::TakeRelayPing(Reachability::RelayRound& oRound, bool bIPv6)
{
#ifdef LAN_MODE
	UNUSED_ALWAYS( oRound );
	UNUSED_ALWAYS( bIPv6 );
	return false;
#else // LAN_MODE
	if ( Settings.Connection.FirewallState != CONNECTION_AUTO )
		return false;

	CQuickLock oLock( m_pReachSection );
	return oRound.Take( ReachabilityNow(), bIPv6 ? m_oProofUDP6 : m_oProofUDP );
#endif // LAN_MODE
}

void CNetwork::OnRelayPingSent(bool bIPv6)
{
	CQuickLock oLock( m_pReachSection );
	( bIPv6 ? m_oRelayPing6 : m_oRelayPing ).Record( ReachabilityNow() );
}

void CNetwork::OnIncomingConnection(const SOCKADDR_IN* pHost)
{
	// The own address table needs m_pSection, so the network thread checks the host
	if ( ! Reachability::IsOutsideV4( ntohl( pHost->sin_addr.S_un.S_addr ), NULL, 0 ) )
		return;

	CQuickLock oLock( m_pReachSection );
	if ( m_nIncoming < _countof( m_pIncoming ) )
		m_pIncoming[ m_nIncoming++ ] = pHost->sin_addr;
}

void CNetwork::CheckIncomingConnections()
{
	ASSUME_LOCK( m_pSection );

	IN_ADDR pIncoming[ _countof( m_pIncoming ) ];
	size_t nIncoming;
	{
		CQuickLock oLock( m_pReachSection );
		nIncoming = m_nIncoming;
		for ( size_t i = 0; i < nIncoming; ++i )
			pIncoming[ i ] = m_pIncoming[ i ];
		m_nIncoming = 0;
	}

	for ( size_t i = 0; i < nIncoming; ++i )
	{
		if ( ! IsOutside( &pIncoming[ i ] ) )
			continue;

		bool bFirst;
		{
			CQuickLock oLock( m_pReachSection );
			const uint32_t tNow = ReachabilityNow();
			bFirst = ! m_oProofTCP.Valid( tNow );
			m_oProofTCP.Record( tNow );
		}
		if ( bFirst )
			theApp.Message( MSG_INFO, _T("TCP port is reachable from outside (IPv4).") );
		break;
	}
}

void CNetwork::OnIncomingConnection(const SOCKADDR_IN6* pHost)
{
	if ( IsOutside( &pHost->sin6_addr ) )
	{
		bool bFirst;
		{
			CQuickLock oLock( m_pReachSection );
			const uint32_t tNow = ReachabilityNow();
			bFirst = ! m_oProofTCP6.Valid( tNow );
			m_oProofTCP6.Record( tNow );
		}
		if ( bFirst )
			theApp.Message( MSG_INFO, _T("TCP port is reachable from outside (IPv6).") );
	}
}

void CNetwork::ClearUdpReachability()
{
	CQuickLock oLock( m_pReachSection );
	m_oProofUDP.Clear();
	m_oProofUDP6.Clear();
	m_oRelayPing.Clear();
	m_oRelayPing6.Clear();
	m_oConnectBack.Clear();
}

bool CNetwork::TakeConnectBack(Reachability::RelayRound& oRound, bool bTcp)
{
#ifdef LAN_MODE
	UNUSED_ALWAYS( oRound );
	UNUSED_ALWAYS( bTcp );
	return false;
#else // LAN_MODE
	if ( Settings.Connection.FirewallState != CONNECTION_AUTO )
		return false;

	CQuickLock oLock( m_pReachSection );
	return oRound.Take( ReachabilityNow(), bTcp ? m_oProofTCP : m_oProofUDP );
#endif // LAN_MODE
}

bool CNetwork::IsContacted(const IN_ADDR* pAddress)
{
	CQuickLock oLock( m_pReachSection );
	return m_oContacted.Contains( false, (const uint8_t*)pAddress, ReachabilityNow() );
}

void CNetwork::OnConnectBackAsked(uint64_t nConnection, const Hashes::Guid& oGUID)
{
	CQuickLock oLock( m_pReachSection );
	m_oConnectBack.Add( nConnection, &oGUID[ 0 ], ReachabilityNow() );
}

void CNetwork::OnConnectBackNotSent(uint64_t nConnection)
{
	CQuickLock oLock( m_pReachSection );
	m_oConnectBack.Remove( nConnection );
}

bool CNetwork::OnConnectBackPing(const SOCKADDR_IN* pHost, const Hashes::Guid& oGUID)
{
	ASSUME_LOCK( m_pSection );

	{
		CQuickLock oLock( m_pReachSection );
		if ( ! m_oConnectBack.Match( &oGUID[ 0 ], ReachabilityNow() ) )
			return false;
	}

	const bool bOutside = IsOutside( &pHost->sin_addr );

	bool bFirst = false;
	{
		CQuickLock oLock( m_pReachSection );
		const uint32_t tNow = ReachabilityNow();
		if ( Reachability::AcceptRelayedPong( m_oConnectBack.Match( &oGUID[ 0 ], tNow ), bOutside,
			m_oContacted.Contains( false, (const uint8_t*)&pHost->sin_addr, tNow ) ) )
		{
			bFirst = ! m_oProofUDP.Valid( tNow );
			m_oProofUDP.Record( tNow );
		}
	}
	if ( bFirst )
		theApp.Message( MSG_INFO, _T("UDP port is reachable from outside (IPv4).") );
	return true;
}

bool CNetwork::AdmitConnectBackAnswer()
{
	CQuickLock oLock( m_pReachSection );
	return m_oConnectBackAnswers.Admit( ReachabilityNow() );
}

void CNetwork::ClearTcpReachability()
{
	CQuickLock oLock( m_pReachSection );
	m_oProofTCP.Clear();
	m_oProofTCP6.Clear();
	m_nIncoming = 0;
}

void CNetwork::ClearReachability(bool bIPv6)
{
	CQuickLock oLock( m_pReachSection );
	if ( bIPv6 )
	{
		m_oProofUDP6.Clear();
		m_oRelayPing6.Clear();
		m_oProofTCP6.Clear();
	}
	else
	{
		m_oProofUDP.Clear();
		m_oRelayPing.Clear();
		m_oConnectBack.Clear();
		m_oProofTCP.Clear();
		m_nIncoming = 0;
	}
}

bool CNetwork::IsOwnSubnet(const IN_ADDR* pAddress)
{
	ASSUME_LOCK( m_pSection );

	const uint32_t nSource = ntohl( pAddress->S_un.S_addr );
	if ( ! G1UdpIntake::IsPrivateOrLinkLocal( nSource ) )
		return false;

	RefreshOwnAddresses();

	return G1UdpIntake::FromOwnSubnet( nSource, m_pOwnAddresses, m_nOwnAddresses );
}

// CNetwork firewalled address checking

BOOL CNetwork::IsFirewalledAddress(const IN_ADDR* pAddress, BOOL bIncludeSelf, BOOL bIgnoreLocalIP) const
{
	if ( ! pAddress )
		return TRUE;
	if ( ! pAddress->S_un.S_addr )						// 0.0.0.0
		return TRUE;
	if ( bIncludeSelf && IsSelfIP( *pAddress ) )
		return TRUE;
#ifdef LAN_MODE
	if ( IsLocalAreaNetwork( pAddress ) )
		return FALSE;
	return TRUE;
#else // LAN_MODE
	if ( ! bIgnoreLocalIP )
		return FALSE;
	if ( IsLocalAreaNetwork( pAddress ) )
		return TRUE;
	if ( ( pAddress->S_un.S_addr & 0xFF ) == 0x7F )		// 127.0.0.0/8
		return TRUE;
	return FALSE;
#endif // LAN_MODE
}

BOOL CNetwork::IsFirewalledAddress(const IN6_ADDR* pAddress, BOOL bIncludeSelf, BOOL bIgnoreLocalIP) const
{
	if ( ! pAddress )
		return TRUE;
	if ( IN6_IS_ADDR_UNSPECIFIED( pAddress ) )
		return TRUE;
	if ( bIncludeSelf && IsSelfIP( *pAddress ) )
		return TRUE;
	if ( ! bIgnoreLocalIP )
		return FALSE;
	if ( IN6_IS_ADDR_LINKLOCAL( pAddress ) )
		return TRUE;
	if ( IN6_IS_ADDR_SITELOCAL( pAddress ) )
		return TRUE;
	if ( IN6_IS_ADDR_LOOPBACK( pAddress ) )
		return TRUE;

	return FALSE;
}

// Get external incoming port (in host byte order)

WORD CNetwork::GetPort() const
{
	return m_pHost.sin_port ? ntohs( m_pHost.sin_port ) : (WORD)Settings.Connection.InPort;
}

// Returns TRUE if the IP address is reserved: not globally reachable according to
// the IANA Special-Purpose Address Registries, or multicast, 240.0.0.0/4 or broadcast.
// Private-use and link-local addresses are not reserved here; IsFirewalledAddress
// and Connection.IgnoreLocalIP handle them. The table is in ReservedAddresses.h.

BOOL CNetwork::IsReserved(const IN_ADDR* pAddress) const
{
	return Reserved::IsReservedV4( ntohl( pAddress->s_addr ) );
}

BOOL CNetwork::IsReserved(const IN6_ADDR* pAddress) const
{
	return Reserved::IsReservedV6( pAddress->u.Byte );
}

WORD CNetwork::RandomPort() const
{
	return GetRandomNum( 10000ui16, 60000ui16 );
}

//////////////////////////////////////////////////////////////////////
// CNetwork thread run

bool CNetwork::PreRun()
{
	CQuickLock oLock( m_pSection );

	// Begin network startup
	theApp.Message( MSG_NOTICE, IDS_NETWORK_STARTUP );

	// Act like server application
	SetThreadExecutionState( ES_SYSTEM_REQUIRED | ES_CONTINUOUS );

	// Make sure WinINet is connected (IE is not in offline mode)
	if ( Settings.Connection.ForceConnectedState )
	{
		INTERNET_CONNECTED_INFO ici = {};
		HINTERNET hInternet = InternetOpen();

		ici.dwConnectedState = INTERNET_STATE_CONNECTED;
		InternetSetOption( hInternet, INTERNET_OPTION_CONNECTED_STATE, &ici, sizeof(ici) );
		InternetCloseHandle( hInternet );
	}

	if ( ! InternetConnect() )
	{
		theApp.Message( MSG_ERROR, _T("Internet connection attempt failed.") );
		return false;
	}

	m_bConnected = true;

	// Get host name
	gethostname( m_sHostName.GetBuffer( 255 ), 255 );
	m_sHostName.ReleaseBuffer();

	// Get all IPs
	if ( hostent* h = gethostbyname( m_sHostName ) )
	{
		for ( char** p = h->h_addr_list ; p && *p ; p++ )
		{
			AcquireLocalAddress( AddressSource::Local, *(IN_ADDR*)*p );
		}
	}

	if ( Settings.Connection.InPort == 0 ) // random port
		Settings.Connection.InPort = Network.RandomPort();

	Resolve( Settings.Connection.InHost, Settings.Connection.InPort, &m_pHost );

	// An address set in the settings counts as a local source
	if ( m_pHost.sin_addr.s_addr )
	{
		const IN_ADDR pInHost = m_pHost.sin_addr;
		AcquireLocalAddress( AddressSource::Local, pInHost );
	}

	if ( /*IsFirewalled()*/Settings.Connection.FirewallState == CONNECTION_FIREWALLED ) // Temp disable
		theApp.Message( MSG_INFO, IDS_NETWORK_FIREWALLED );

	SOCKADDR_IN pOutgoing;

	if ( Resolve( Settings.Connection.OutHost, 0, &pOutgoing ) )
	{
		theApp.Message( MSG_INFO, IDS_NETWORK_OUTGOING,
			(LPCTSTR)CString( inet_ntoa( pOutgoing.sin_addr ) ),
			htons( pOutgoing.sin_port ) );
	}
	else if ( Settings.Connection.OutHost.GetLength() )
	{
		theApp.Message( MSG_ERROR, IDS_NETWORK_CANT_OUTGOING,
			(LPCTSTR)Settings.Connection.OutHost );
	}

	// Map ports using NAT UPnP and Control Point UPnP methods and acquire external IP on success
	MapPorts();

	return true;
}

void CNetwork::OnRun()
{
	bool bListen = false;

	if ( PreRun() )
	{
		InterlockedExchange( &m_nRunningThreadId, (LONG)GetCurrentThreadId() );

		while ( IsThreadEnabled() )
		{
			Doze( 100 );
			InterlockedIncrement( &m_nHeartbeat );	// Watchdog heartbeat

			if ( ! theApp.m_bLive )
			{
				Sleep( 0 );
				continue;
			}

			if ( UPnPFinder && UPnPFinder->IsAsyncFindRunning() )
			{
				Sleep( 0 );
				continue;
			}

			DWORD tNow = GetTickCount();
			if ( Settings.Connection.EnableUPnP )
			{
				if ( m_bUPnPPortsForwarded == TRI_FALSE )
				{
					// Try another UPnP tier
					if ( m_nUPnPTier < UPNP_MAX )
					{
						++m_nUPnPTier;
						UPnPFinder.Free();
						MapPorts();
						continue;
					}
				}

				// Refresh UPnP port mappings
				if ( tNow > m_tUPnPMap + Settings.Connection.UPnPRefreshTime )
				{
					MapPorts();
					continue;
				}
			}

			CSingleLock oLock( &m_pSection, FALSE );
			if ( oLock.Lock( 100 ) )
			{
				if ( ! bListen )
				{
					if ( ! Handshakes.Listen() || ! Datagrams.Listen() )
					{
						Datagrams.Disconnect();
						Handshakes.Disconnect();

						DeletePorts();

						// Change port to random
						Settings.Connection.InPort = Network.RandomPort();

						oLock.Unlock();

						Sleep( 1000 );

						continue;
					}

					bListen = true;

					Neighbours.Connect();

					NodeRoute->SetDuration( Settings.Gnutella.RouteCache );
					QueryRoute->SetDuration( Settings.Gnutella.RouteCache );

					Neighbours.IsG2HubCapable( FALSE, TRUE );
					Neighbours.IsG1UltrapeerCapable( FALSE, TRUE );
				}

				CheckIncomingConnections();
				DiscoveryServices.Execute();
				Datagrams.OnRun();
				SearchManager.OnRun();
				QueryHashMaster.Build();
				CrawlSession.OnRun();

				oLock.Unlock();

				// Not under m_pSection: the check is a COM call
				// InPort is a DWORD: compare the WORD the socket really uses, or a value above 65535
				// would never match the stored port
				const WORD nPort = static_cast< WORD >( Settings.Connection.InPort );
				if ( Settings.Connection.EnableFirewallException && nPort != m_nFirewallCheckedPort )
					CheckFirewall( nPort );
			}
			else
			{
				static Diag::RateLimiter oLockLimiter;
				LogLockTimeout( oLockLimiter, _T("CNetwork::OnRun") );

				if ( ! bListen )
					continue;
			}

			Neighbours.OnRun();

			RunJobs();

			HostCache.PruneOldHosts();	// Every minute
		}

		// Cleared before PostRun(): PreRun/PostRun are outside the heartbeat stall (a hang there holding m_pSection is caught by the section stall)
		InterlockedExchange( &m_nRunningThreadId, 0 );
	}

	PostRun();
}

void CNetwork::PostRun()
{
	CQuickLock oLock( m_pSection );

	m_bConnected = false;

	Neighbours.Close();
	Handshakes.Disconnect();

	Neighbours.Close();
	Datagrams.Disconnect();

	NodeRoute->Clear();
	QueryRoute->Clear();

	ClearResolve();

	ClearJobs();

	DiscoveryServices.Stop();

	if ( m_bUPnPPortsForwarded == TRI_FALSE )
	{
		m_nUPnPTier = 0;
	}
	DeletePorts();
	UPnPFinder.Free();

	CQuickLock oHALock( m_pHASection );
	m_oExternal.Reset();

	// Forget our IPv6 address too, so a reconnect with Connection.EnableIPv6 off
	// does not keep sending the one learned while it was on
	ZeroMemory( &m_pHostIPv6, sizeof( m_pHostIPv6 ) );
	m_pHostIPv6.sin6_family = AF_INET6;

	// Act like regular application
	SetThreadExecutionState( ES_CONTINUOUS );

	theApp.Message( MSG_NOTICE, IDS_NETWORK_DISCONNECTED );
	theApp.Message( MSG_NOTICE, _T("") );
}

//////////////////////////////////////////////////////////////////////
// CNetwork resolve callback

void CNetwork::OnWinsock(WPARAM wParam, LPARAM lParam)
{
	auto_ptr< const ResolveStruct > pResolve( GetResolve( (HANDLE)wParam ) );
	if ( ! pResolve.get() )
		// Out of memory
		return;

	if ( WSAGETASYNCERROR( lParam ) == 0 )
	{
		const IN_ADDR* pAddress = (const IN_ADDR*)pResolve->m_pHost.h_addr;

		switch ( pResolve->m_nCommand )
		{
		case RESOLVE_ONLY:
			HostCache.OnResolve( pResolve->m_nProtocol, pResolve->m_sAddress, pAddress, pResolve->m_nPort );
			break;

		case RESOLVE_CONNECT_ULTRAPEER:
		case RESOLVE_CONNECT:
			HostCache.OnResolve( pResolve->m_nProtocol, pResolve->m_sAddress, pAddress, pResolve->m_nPort );
			Neighbours.ConnectTo( *pAddress, pResolve->m_nPort, pResolve->m_nProtocol, FALSE, ( pResolve->m_nCommand == RESOLVE_CONNECT ) );
			break;

		case RESOLVE_DISCOVERY:
			DiscoveryServices.OnResolve( pResolve->m_nProtocol, pResolve->m_sAddress, pAddress, pResolve->m_nPort );
			break;

		default:
			;
		}
	}
	else
	{
		theApp.Message( MSG_ERROR, IDS_NETWORK_RESOLVE_FAIL, (LPCTSTR)pResolve->m_sAddress );

		switch ( pResolve->m_nCommand )
		{
		case RESOLVE_ONLY:
			break;

		case RESOLVE_CONNECT_ULTRAPEER:
		case RESOLVE_CONNECT:
			HostCache.OnResolve( pResolve->m_nProtocol, pResolve->m_sAddress );
			break;

		case RESOLVE_DISCOVERY:
			DiscoveryServices.OnResolve( pResolve->m_nProtocol, pResolve->m_sAddress );
			break;

		default:
			;
		}
	}
}

//////////////////////////////////////////////////////////////////////
// CNetwork get node route

BOOL CNetwork::GetNodeRoute(const Hashes::Guid& oGUID, CNeighbour** ppNeighbour, SOCKADDR_IN* pEndpoint)
{
	if ( validAndEqual( oGUID, Hashes::Guid( MyProfile.oGUID ) ) ) return FALSE;

	if ( NodeRoute->Lookup( oGUID, ppNeighbour, pEndpoint ) ) return TRUE;
	if ( ppNeighbour == NULL ) return FALSE;

	for ( POSITION pos = Neighbours.GetIterator() ; pos ; )
	{
		CNeighbour* pNeighbour = Neighbours.GetNext( pos );

		if ( validAndEqual( pNeighbour->m_oGUID, oGUID ) )
		{
			*ppNeighbour = pNeighbour;
			return TRUE;
		}
	}

	return FALSE;
}

//////////////////////////////////////////////////////////////////////
// CNetwork route generic packets

BOOL CNetwork::RoutePacket(CG2Packet* pPacket)
{
	const BYTE* pTo = G2Addressed::To( pPacket->m_pBuffer + pPacket->m_nPosition, pPacket->GetRemaining(),
		pPacket->m_bCompound != FALSE );

	Hashes::Guid oGUID;
	bool bForOther = false;
	if ( pTo )
	{
		CopyMemory( &oGUID[ 0 ], pTo, oGUID.byteCount );
		bForOther = oGUID.validate() && ! validAndEqual( oGUID, Hashes::Guid( MyProfile.oGUID ) );
	}

	switch ( G2Addressed::Classify( pTo != NULL, pPacket->IsType( G2_PACKET_PUSH ) != FALSE, bForOther ) )
	{
	case G2Addressed::Verdict::Local:
		return FALSE;

	case G2Addressed::Verdict::Drop:
		Statistics.Current.Gnutella2.Dropped++;
		if ( ! theApp.IsLogDisabled( MSG_DEBUG ) )
		{
			static Diag::RateLimiter oDropLimiter;
			uint32_t nSuppressed = 0;
			if ( oDropLimiter.Allow( GetTickCount64(), nSuppressed ) )
				theApp.Message( MSG_DEBUG, _T("Dropped %u addressed G2 packet(s) since the last report, the last of type %s"),
					nSuppressed + 1, (LPCTSTR)pPacket->GetType() );
		}
		return TRUE;

	case G2Addressed::Verdict::Forward:
		break;
	}

	CNeighbour* pOrigin = NULL;
	SOCKADDR_IN pEndpoint;

	if ( GetNodeRoute( oGUID, &pOrigin, &pEndpoint ) )
	{
		if ( pOrigin != NULL )
		{
			if ( pOrigin->m_nProtocol == PROTOCOL_G1 &&
				 pPacket->IsType( G2_PACKET_PUSH ) )
			{
				CG1Neighbour* pG1 = (CG1Neighbour*)pOrigin;
				pPacket->SkipCompound();
				pG1->SendG2Push( oGUID, pPacket );
			}
			else
			{
				pOrigin->Send( pPacket, FALSE, TRUE );
			}
		}
		else
		{
			Datagrams.Send( &pEndpoint, pPacket, FALSE );
		}

		Statistics.Current.Gnutella2.Routed++;
	}

	return TRUE;
}

//////////////////////////////////////////////////////////////////////
// CNetwork send a push request

BOOL CNetwork::SendPush(const Hashes::Guid& oGUID, DWORD nIndex)
{
	CSingleLock pLock( &m_pSection );
	if ( ! pLock.Lock( 250 ) )
	{
		static Diag::RateLimiter oLockLimiter;
		LogLockTimeout( oLockLimiter, _T("CNetwork::SendPush") );
		return TRUE;
	}

	if ( ! IsListening() ) return FALSE;

	Hashes::Guid oGUID2 = oGUID;
	SOCKADDR_IN pEndpoint;
	CNeighbour* pOrigin;
	int nCount = 0;

	while ( GetNodeRoute( oGUID2, &pOrigin, &pEndpoint ) )
	{
		if ( pOrigin != NULL && pOrigin->m_nProtocol == PROTOCOL_G1 )
		{
			static_cast< CG1Neighbour* >( pOrigin )->SendPush( oGUID, nIndex );
		}
		else
		{
			CG2Packet* pPacket = CG2Packet::New( G2_PACKET_PUSH, TRUE );

			pPacket->WritePacket( G2_PACKET_TO, 16 );
			pPacket->Write( oGUID );

			pPacket->WriteByte( 0 );
			pPacket->WriteLongLE( m_pHost.sin_addr.S_un.S_addr );
			pPacket->WriteShortBE( htons( m_pHost.sin_port ) );
			pPacket->Write( &m_pHostIPv6.sin6_addr, sizeof( IN6_ADDR ) );
			pPacket->WriteShortBE( htons( m_pHostIPv6.sin6_port ) );

			if ( pOrigin != NULL )
			{
				pOrigin->Send( pPacket );
			}
			else
			{
				Datagrams.Send( &pEndpoint, pPacket );
			}
		}

		oGUID2[15] ++;
		nCount++;
	}

	return nCount > 0;
}

//////////////////////////////////////////////////////////////////////
// CNetwork hit routing

BOOL CNetwork::RouteHits(CQueryHit* pHits, CPacket* pPacket)
{
	SOCKADDR_IN pEndpoint;
	CNeighbour* pOrigin;

	if ( ! QueryRoute->Lookup( pHits->m_oSearchID, &pOrigin, &pEndpoint ) ) return FALSE;

	BOOL bWrapped = FALSE;
	DWORD nWrappedPayload = 0;

	if ( pPacket->m_nProtocol == PROTOCOL_G1 )
	{
		CG1Packet* pG1 = (CG1Packet*)pPacket;
		if ( ! pG1->Hop() ) return FALSE;
	}
	else if ( pPacket->m_nProtocol == PROTOCOL_G2 )
	{
		CG2Packet* pG2 = (CG2Packet*)pPacket;

		if ( pG2->IsType( G2_PACKET_HIT ) && pG2->m_nLength > 17 )
		{
			BYTE* pHops = pG2->m_pBuffer + pG2->m_nLength - 17;
			if ( *pHops > Settings.Gnutella2.MaximumTTL ) return FALSE;
			(*pHops) ++;
		}
		else if ( pG2->IsType( G2_PACKET_HIT_WRAP ) )
		{
			if ( ! pG2->SeekToWrapped( &nWrappedPayload ) ) return FALSE;
			GNUTELLAPACKET* pG1 = (GNUTELLAPACKET*)( pPacket->m_pBuffer + pPacket->m_nPosition );
			if ( pG1->m_nTTL == 0 ) return FALSE;
			pG1->m_nTTL --;
			pG1->m_nHops ++;
			bWrapped = TRUE;
		}
	}

	// Protocol of the packet that is sent, for the statistics below
	PROTOCOLID nSent = pPacket->m_nProtocol;

	if ( pOrigin != NULL )
	{
		if ( pOrigin->m_nProtocol == pPacket->m_nProtocol )
		{
			pOrigin->Send( pPacket, FALSE, FALSE );	// Dont buffer
		}
		else if ( pOrigin->m_nProtocol == PROTOCOL_G1 && pPacket->m_nProtocol == PROTOCOL_G2 )
		{
			if ( ! bWrapped ) return FALSE;
			pPacket = CG1Packet::New( (GNUTELLAPACKET*)( pPacket->m_pBuffer + pPacket->m_nPosition ), nWrappedPayload );
			nSent = PROTOCOL_G1;
			pOrigin->Send( pPacket, TRUE, TRUE );
		}
		else if ( pOrigin->m_nProtocol == PROTOCOL_G2 && pPacket->m_nProtocol == PROTOCOL_G1 )
		{
			pPacket = CG2Packet::New( G2_PACKET_HIT_WRAP, (CG1Packet*)pPacket );
			nSent = PROTOCOL_G2;
			pOrigin->Send( pPacket, TRUE, FALSE );	// Dont buffer
		}
		else
		{
			// Should not happen either (logic flaw)
			return FALSE;
		}
	}
	else if ( pPacket->m_nProtocol == PROTOCOL_G2 )
	{
		if ( IsSelfIP( pEndpoint.sin_addr ) ) return FALSE;
		Datagrams.Send( &pEndpoint, pPacket, FALSE );
	}
	else
	{
		if ( IsSelfIP( pEndpoint.sin_addr ) ) return FALSE;
		pPacket = CG2Packet::New( G2_PACKET_HIT_WRAP, (CG1Packet*)pPacket );
		nSent = PROTOCOL_G2;
		Datagrams.Send( &pEndpoint, pPacket, TRUE );
	}

	if ( nSent == PROTOCOL_G1 )
		Statistics.Current.Gnutella1.Routed++;
	else if ( nSent == PROTOCOL_G2 )
		Statistics.Current.Gnutella2.Routed++;

	return TRUE;
}

//////////////////////////////////////////////////////////////////////
// CNetwork common handler functions

BOOL CNetwork::OnPush(const Hashes::Guid& oGUID, CConnection* pConnection)
{
	if ( Downloads.OnPush( oGUID, pConnection ) )
		return TRUE;

	if ( ChatCore.OnPush( oGUID, pConnection ) )
		return TRUE;

	CSingleLock oAppLock( &theApp.m_pSection );
	if ( ! oAppLock.Lock( 250 ) )
		return FALSE;

	if ( CMainWnd* pMainWnd = theApp.SafeMainWnd() )
	{
		CChildWnd* pChildWnd = NULL;
		while ( ( pChildWnd = pMainWnd->m_pWindows.Find( NULL, pChildWnd ) ) != NULL )
		{
			if ( pChildWnd->OnPush( oGUID, pConnection ) )
				return TRUE;
		}
	}

	return FALSE;
}

void CNetwork::OnQuerySearch(CLocalSearch* pSearch)
{
	bool bAdmitted;
	DWORD nQueued;
	{
		CQuickLock oLock( m_pJobSection );

		bAdmitted = m_oJobLimits.AdmitSearch();
		if ( bAdmitted )
			m_oJobs.AddTail( CJob( CJob::Search, pSearch ) );
		nQueued = m_oJobLimits.GetSearches();
	}

	if ( ! bAdmitted )
	{
		delete pSearch;

		static Diag::RateLimiter oDropLimiter;
		LogJobDrop( oDropLimiter, _T("search"), nQueued, _T("search jobs") );
	}
}

// Bytes a string holds, with its header and terminator; none when empty.
static uint64_t StringBytes(const CString& str)
{
	const int nLength = str.GetLength();
	return nLength ? sizeof( CStringData ) + sizeof( TCHAR ) * ( (uint64_t)nLength + 1 ) : 0;
}

// The data a list of hits holds, in units of 1 KiB and at least 1 per hit.
static DWORD EstimateHitsCost(const CQueryHit* pHits)
{
	uint64_t nUnits = 0;
	CList< const CXMLElement* > pPending;

	for ( ; pHits ; pHits = pHits->m_pNext )
	{
		uint64_t nBytes = sizeof( CQueryHit )
			+ StringBytes( pHits->m_sName ) + StringBytes( pHits->m_sPath ) + StringBytes( pHits->m_sURL )
			+ StringBytes( pHits->m_sCountry ) + StringBytes( pHits->m_sSpeed ) + StringBytes( pHits->m_sNick )
			+ StringBytes( pHits->m_sPreview ) + StringBytes( pHits->m_sComments );

		// Each element and attribute of m_pXML
		if ( pHits->m_pXML )
			pPending.AddTail( pHits->m_pXML );
		while ( ! pPending.IsEmpty() )
		{
			const CXMLElement* pElement = pPending.RemoveHead();

			nBytes += sizeof( CXMLElement ) + StringBytes( pElement->GetName() ) + StringBytes( pElement->GetValue() );

			for ( POSITION pos = pElement->GetAttributeIterator() ; pos ; )
			{
				const CXMLAttribute* pAttribute = pElement->GetNextAttribute( pos );
				nBytes += sizeof( CXMLAttribute ) + StringBytes( pAttribute->GetName() ) + StringBytes( pAttribute->GetValue() );
			}

			for ( POSITION pos = pElement->GetElementIterator() ; pos ; )
				pPending.AddTail( pElement->GetNextElement( pos ) );
		}

		nUnits += ( nBytes + 1023 ) / 1024;	// at least 1, as nBytes is never 0
	}

	return ( nUnits > 0xFFFFFFFFull ) ? 0xFFFFFFFF : (DWORD)nUnits;
}

void CNetwork::OnQueryHits(CQueryHit* pHits, bool bSolicited)
{
	// Estimated before the lock: it walks the whole list
	const DWORD nCost = Jobs::Limits::Charge( EstimateHitsCost( pHits ) );

	bool bAdmitted;
	DWORD nQueued;
	{
		CQuickLock oLock( m_pJobSection );

		bAdmitted = m_oJobLimits.AdmitHit( nCost, bSolicited );
		if ( bAdmitted )
			m_oJobs.AddTail( CJob( CJob::Hit, pHits, 0, nCost ) );
		nQueued = m_oJobLimits.GetCost();
	}

	if ( ! bAdmitted )
	{
		pHits->Delete();

		static Diag::RateLimiter oSolicitedLimiter, oUnsolicitedLimiter;
		if ( bSolicited )
			LogJobDrop( oSolicitedLimiter, _T("solicited hit"), nQueued, _T("KiB of hits") );
		else
			LogJobDrop( oUnsolicitedLimiter, _T("unsolicited hit"), nQueued, _T("KiB of hits") );
	}
}

void CNetwork::ReleaseJob(const CNetwork::CJob& oJob)
{
	switch ( oJob.GetType() )
	{
	case CJob::Hit:
		m_oJobLimits.ReleaseHit( oJob.GetCost() );
		break;

	case CJob::Search:
		m_oJobLimits.ReleaseSearch();
		break;

	default:
		;
	}
}

void CNetwork::LogJobDrop(Diag::RateLimiter& oLimiter, LPCTSTR pszKind, DWORD nQueued, LPCTSTR pszUnit)
{
	if ( theApp.IsLogDisabled( MSG_DEBUG ) )
		return;

	uint32_t nSuppressed = 0;
	if ( oLimiter.Allow( GetTickCount64(), nSuppressed ) )
		theApp.Message( MSG_DEBUG, _T("Network job queue full: dropped %u %s job(s) since the last report, %u %s queued"),
			nSuppressed + 1, pszKind, nQueued, pszUnit );
}

void CNetwork::LogJobPeaks()
{
	static DWORD nLoggedCost = 0, nLoggedSearches = 0;
	const DWORD nCost = m_oJobLimits.GetCostPeak();
	const DWORD nSearches = m_oJobLimits.GetSearchesPeak();
	if ( ( nCost == nLoggedCost && nSearches == nLoggedSearches ) || theApp.IsLogDisabled( MSG_DEBUG ) )
		return;

	static Diag::RateLimiter oPeakLimiter;
	uint32_t nSuppressed = 0;
	if ( oPeakLimiter.Allow( GetTickCount64(), nSuppressed ) )
	{
		nLoggedCost = nCost;
		nLoggedSearches = nSearches;
		theApp.Message( MSG_DEBUG, _T("Network job queue peak: %u KiB of hits, %u search jobs"), nCost, nSearches );
	}
}

void CNetwork::LogLockTimeout(Diag::RateLimiter& oLimiter, LPCTSTR pszSite)
{
	if ( theApp.IsLogDisabled( MSG_DEBUG ) )
		return;

	uint32_t nSuppressed = 0;
	if ( oLimiter.Allow( GetTickCount64(), nSuppressed ) )
		theApp.Message( MSG_DEBUG, _T("Lock timeout: network section at %s (%u more suppressed)"), pszSite, nSuppressed );
}

void CNetwork::RunJobs()
{
	// Spend here no more than 250 ms at once
	DWORD nStop = GetTickCount() + 250;

	CSingleLock oJobLock( &m_pJobSection, TRUE );

	LogJobPeaks();

	while ( ! m_oJobs.IsEmpty() && GetTickCount() < nStop )
	{
		CJob oJob = m_oJobs.RemoveHead();
		oJobLock.Unlock();

		bool bKeep = true;
		CSingleLock oNetworkLock( &m_pSection, FALSE );
		if ( oNetworkLock.Lock( 250 ) )
		{
			switch ( oJob.GetType() )
			{
			case CJob::Hit:
				bKeep = ProcessQueryHits( oJob );
				break;

			case CJob::Search:
				bKeep = ProcessQuerySearch( oJob );
				break;

			default:
				;
			}
			oNetworkLock.Unlock();
		}
		else
		{
			static Diag::RateLimiter oLockLimiter;
			LogLockTimeout( oLockLimiter, _T("CNetwork::RunJobs") );
		}

		oJobLock.Lock();
		if ( bKeep )
		{
			// Go to next iteration, still charged
			m_oJobs.AddTail( oJob );
		}
		else
		{
			ReleaseJob( oJob );
		}
	}
}

void CNetwork::ClearJobs()
{
	CQuickLock oLock( m_pJobSection );

	while ( ! m_oJobs.IsEmpty() )
	{
		CJob oJob = m_oJobs.RemoveHead();
		ReleaseJob( oJob );

		switch ( oJob.GetType() )
		{
		case CJob::Search:
			delete (CLocalSearch*)oJob.GetData();
			break;

		case CJob::Hit:
			((CQueryHit*)oJob.GetData())->Delete();
			break;

		default:
			ASSERT( FALSE );
		}
	}
}

bool CNetwork::ProcessQuerySearch(CNetwork::CJob& oJob)
{
	CLocalSearch* pSearch = (CLocalSearch*)oJob.GetData();

	switch( oJob.GetStage() )
	{
	case 0:
		// Send searches to monitor window
		{
			CSingleLock oAppLock( &theApp.m_pSection );
			if ( oAppLock.Lock( 250 ) )
			{
				if ( CMainWnd* pMainWnd = theApp.SafeMainWnd() )
				{
					CRuntimeClass* pClass = RUNTIME_CLASS(CSearchMonitorWnd);
					CChildWnd* pChildWnd = NULL;
					while ( ( pChildWnd = pMainWnd->m_pWindows.Find( pClass, pChildWnd ) ) != NULL )
					{
						pChildWnd->OnQuerySearch( pSearch->GetSearch() );
					}
				}

				oAppLock.Unlock();

				oJob.Next();
			}
		}
		break;

	case 1:
		// Downloads search
		if ( pSearch->Execute( -1, true, false ) )
		{
			oJob.Next();
		}
		break;

	case 2:
		// Library search
		if ( pSearch->Execute( -1, false, true ) )
		{
			oJob.Next();
		}
		break;
	}

	if ( oJob.GetStage() == 3 )
	{
		// Clean-up
		delete pSearch;

		return false;
	}

	return true;
}

bool CNetwork::ProcessQueryHits(CNetwork::CJob& oJob)
{
	CQueryHit* pHits = (CQueryHit*)oJob.GetData();

	switch( oJob.GetStage() )
	{
	case 0:
		// Update downloads
		if ( Downloads.OnQueryHits( pHits ) )
		{
			oJob.Next();
		}
		break;

	case 1:
		// Update library files alternate sources
		if ( Library.OnQueryHits( pHits ) )
		{
			oJob.Next();
		}
		break;

	case 2:
		// Send hits to search windows
		{
			CSingleLock oAppLock( &theApp.m_pSection );
			if ( oAppLock.Lock( 250 ) )
			{
				if ( CMainWnd* pMainWnd = theApp.SafeMainWnd() )
				{
					// Update search window(s)
					BOOL bHandled = FALSE;
					CChildWnd* pMonitorWnd = NULL;
					CChildWnd* pChildWnd = NULL;
					while ( ( pChildWnd = pMainWnd->m_pWindows.Find( NULL, pChildWnd ) ) != NULL )
					{
						if ( pChildWnd->IsKindOf( RUNTIME_CLASS( CSearchWnd ) ) )
						{
							if ( pChildWnd->OnQueryHits( pHits ) )
								bHandled = TRUE;
						}
						else if ( pChildWnd->IsKindOf( RUNTIME_CLASS( CHitMonitorWnd ) ) )
						{
							pMonitorWnd = pChildWnd;
						}
					}

					// Drop rest to hit window
					if ( ! bHandled && pMonitorWnd )
						pMonitorWnd->OnQueryHits( pHits );
				}
				oAppLock.Unlock();

				oJob.Next();
			}
		}
		break;
	}

	if ( oJob.GetStage() == 3 )
	{
		// Clean-up
		pHits->Delete();

		return false;
	}

	return true;
}

SOCKET CNetwork::AcceptSocket(SOCKET hSocket, SOCKADDR_IN* addr, LPCONDITIONPROC lpfnCondition, DWORD_PTR dwCallbackData)
{
	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		int len = sizeof( SOCKADDR_IN );
		return WSAAccept( hSocket, (SOCKADDR*)addr, &len, lpfnCondition, dwCallbackData );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		return INVALID_SOCKET;
	}
}

SOCKET CNetwork::AcceptSocket(SOCKET hSocket, SOCKADDR_IN6* addr, LPCONDITIONPROC lpfnCondition, DWORD_PTR dwCallbackData)
{
	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		int len = sizeof( SOCKADDR_IN6 );
		return WSAAccept( hSocket, (SOCKADDR*)addr, &len, lpfnCondition, dwCallbackData );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		return INVALID_SOCKET;
	}
}

void CNetwork::CloseSocket(SOCKET& hSocket, const bool bForce)
{
	if ( hSocket != INVALID_SOCKET )
	{
		__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
		{
			if ( bForce )
			{
				const LINGER ls = { 1, 0 };
				setsockopt( hSocket, SOL_SOCKET, SO_LINGER, (char*)&ls, sizeof( ls ) );
			}
			else
			{
				shutdown( hSocket, SD_BOTH );
			}
			closesocket( hSocket );
		}
		__except( EXCEPTION_EXECUTE_HANDLER )
		{
		}
		hSocket = INVALID_SOCKET;
	}
}

int CNetwork::Send(SOCKET s, const char* buf, int len)
{
	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		return send( s, buf, len, 0 );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		return -1;
	}
}

int CNetwork::SendTo(SOCKET s, const char* buf, int len, const SOCKADDR_IN* pTo, bool bContact)
{
	if ( bContact )
		Network.OnDatagramSent( pTo );

	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		return sendto( s, buf, len, 0, (const SOCKADDR*)pTo, sizeof( SOCKADDR_IN ) );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		return -1;
	}
}

int CNetwork::SendTo(SOCKET s, const char* buf, int len, const SOCKADDR_IN6* pTo, bool bContact)
{
	if ( bContact )
		Network.OnDatagramSent( pTo );

	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		return sendto( s, buf, len, 0, (const SOCKADDR*)pTo, sizeof( SOCKADDR_IN6 ) );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		return -1;
	}
}

int CNetwork::Recv(SOCKET s, char* buf, int len)
{
	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		return recv( s, buf, len, 0 );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		return -1;
	}
}

int CNetwork::RecvFrom(SOCKET s, char* buf, int len, SOCKADDR_IN* pFrom)
{
	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		int nFromLen = sizeof( SOCKADDR_IN );
		return recvfrom( s, buf, len, 0, (SOCKADDR*)pFrom, &nFromLen );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		return -1;
	}
}

int CNetwork::RecvFrom(SOCKET s, char* buf, int len, SOCKADDR_IN6* pFrom)
{
	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		int nFromLen = sizeof( SOCKADDR_IN6 );
		return recvfrom( s, buf, len, 0, (SOCKADDR*)pFrom, &nFromLen );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		return -1;
	}
}

HINTERNET CNetwork::InternetOpenUrl(HINTERNET hInternet, LPCWSTR lpszUrl, LPCWSTR lpszHeaders, DWORD dwHeadersLength, DWORD dwFlags, HINTERNET& hConnect)
{
	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		return WebRequest::Open( hInternet, lpszUrl, lpszHeaders, dwHeadersLength, dwFlags, hConnect );
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
		return NULL;
	}
}

void CNetwork::Cleanup()
{
	__try	// Fix against stupid firewalls like (iS3 Anti-Spyware or Norman Virus Control)
	{
		WSACleanup();
	}
	__except( EXCEPTION_EXECUTE_HANDLER )
	{
	}
}

void CNetwork::MapPorts()
{
	m_tUPnPMap = GetTickCount();

	if ( ! Settings.Connection.EnableUPnP )
		return;

	m_bUPnPPortsForwarded = TRI_UNKNOWN;

	// UPnP Device Host Service
	AreServiceHealthy( _T("upnphost") );

	// Simple Service Discovery Protocol Service
	AreServiceHealthy( _T("SSDPSRV") );

	if ( ! UPnPFinder )
	{
		if ( m_nUPnPTier > UPNP_MAX )
			m_nUPnPTier = 0;

		switch ( m_nUPnPTier )
		{
		case 0:
			UPnPFinder.Attach( new CMiniUPnP() );
			break;
		case 1:
			UPnPFinder.Attach( new CUPnPNAT() );
			break;
		case 2:
			UPnPFinder.Attach( new CUPnPFinder() );
			break;
		}
	}

	if ( UPnPFinder )
	{
		theApp.Message( MSG_INFO, _T("Trying to setup port mappings (tier %u)..."), m_nUPnPTier );
		UPnPFinder->StartDiscovery();
	}
}

void CNetwork::DeletePorts()
{
	if ( UPnPFinder )
		UPnPFinder->StopAsyncFind();

	if ( UPnPFinder && Settings.Connection.DeleteUPnPPorts )
		UPnPFinder->DeletePorts();

	m_bUPnPPortsForwarded = TRI_UNKNOWN;
	m_tUPnPMap = 0;
}

void CNetwork::OnMapSuccess()
{
	theApp.Message( MSG_INFO, _T("UPnP port mapping succeeded (tier %u)."), m_nUPnPTier );

	m_bUPnPPortsForwarded = TRI_TRUE;
	m_tUPnPMap = GetTickCount();
}

void CNetwork::OnMapFailed()
{
	theApp.Message( MSG_ERROR, _T("UPnP port mapping failed (tier %u)."), m_nUPnPTier );

	m_bUPnPPortsForwarded = TRI_FALSE;
	m_tUPnPMap = GetTickCount();
}
