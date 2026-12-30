//
// Network.h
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

#pragma once

#include "ThreadImpl.h"
#include "Settings.h"
#include "HangDetector.h"
#include "G1UdpIntake.h"
#include "ConnectBack.h"
#include "ExternalAddress.h"
#include "Reachability.h"
#include "JobQueueLimits.h"

#pragma comment(lib, "ws2_32.lib")

class CBuffer;
class CConnection;
class CG2Packet;
class CLocalSearch;
class CNeighbour;
class CPacket;
class CQueryHit;
class CQueryKeys;
class CQuerySearch;
class CRouteCache;
class CUPnP;


enum // AsyncResolver command
{
	RESOLVE_ONLY,				// Resolve and update host cache
	RESOLVE_CONNECT_ULTRAPEER,	// Resolve, update host cache and connect as ultrapeer
	RESOLVE_CONNECT,			// Resolve, update host cache and connect
	RESOLVE_DISCOVERY			// Resolve and update discovery services
};

class CNetwork : public CThreadImpl
{
public:
	CNetwork();
	~CNetwork();

// Attributes
public:
	CAutoPtr< CRouteCache >	NodeRoute;
	CAutoPtr< CRouteCache >	QueryRoute;
	CAutoPtr< CQueryKeys >	QueryKeys;
	CAutoPtr< CUPnP >		UPnPFinder;			// UPnP

	CMutexTracked	m_pSection;
	volatile LONG	m_nHeartbeat;				// Incremented by every pass of the network loop (read by the watchdog)
	volatile LONG	m_nRunningThreadId;			// Network thread ID while inside its loop, else 0
	SOCKADDR_IN		m_pHost;					// Structure (Windows Sockets) which holds address of the local machine
	SOCKADDR_IN6	m_pHostIPv6;				// Structure (Windows Sockets) which holds address of the local machine
	
	BOOL			m_bAutoConnect;
	volatile bool	m_bConnected;				// Network has finished initializing and is connected
	DWORD			m_tStartedConnecting;		// The time Shareaza started trying to connect
	TRISTATE		m_bUPnPPortsForwarded;		// UPnP values are assigned when the discovery is complete

protected:
	CStringA		m_sHostName;
	mutable CCriticalSection	m_pHASection;
	ExternalAddress::Tracker	m_oExternal;	// The learnt external address and the own addresses; needs m_pHASection

	DWORD			m_nUPnPTier;				// UPnP tier number (0..UPNP_MAX)
	DWORD			m_tUPnPMap;					// Time of last UPnP port mapping
	BOOL			m_bHomeNetworkNAT;				// Home network NAT> LAN NAT> Internet
	G1UdpIntake::OwnAddress	m_pOwnAddresses[ 32 ];	// This client's IPv4 addresses and masks, host byte order
	size_t			m_nOwnAddresses;
	DWORD			m_tOwnAddresses;				// When m_pOwnAddresses was read (ticks); 0 before the first read
	bool			m_bOwnAddressesRead;			// Whether the last read of the address table succeeded

	// Reachability from outside (Reachability.h). m_pReachSection is taken last and alone.
	mutable CCriticalSection		m_pReachSection;
	Reachability::Proof				m_oProofTCP;
	Reachability::Proof				m_oProofTCP6;
	Reachability::Proof				m_oProofUDP;
	Reachability::Proof				m_oProofUDP6;
	Reachability::PingSent			m_oRelayPing;		// The last relayed ping sent, IPv4
	Reachability::PingSent			m_oRelayPing6;		// The last relayed ping sent, IPv6
	Reachability::ContactedTable	m_oContacted;		// Hosts this client sent datagrams to
	IN_ADDR							m_pIncoming[ 8 ];	// IPv4 hosts that connected, to check on the network thread
	size_t							m_nIncoming;
	ConnectBack::Pending			m_oConnectBack;		// Gnutella UDP connect-back requests sent, IPv4
	ConnectBack::UdpAnswers			m_oConnectBackAnswers;	// Gnutella UDP connect-back answers sent
	static uint32_t	ReachabilityNow();				// Seconds for Reachability.h, from GetTickCount64
	void			RefreshOwnAddresses();			// Reads m_pOwnAddresses again when 30 s old; needs m_pSection

	typedef struct
	{
		CString		m_sAddress;
		PROTOCOLID	m_nProtocol;
		WORD		m_nPort;
		BYTE		m_nCommand;
		union
		{
			char	m_pBuffer[ MAXGETHOSTSTRUCT ];
			HOSTENT	m_pHost;
		};
	} ResolveStruct;

	typedef CMap< HANDLE, HANDLE, ResolveStruct*, ResolveStruct* > CResolveMap;

	CResolveMap					m_pLookups;
	mutable CCriticalSection	m_pLookupsSection;

	class CJob
	{
	public:
		enum JobType { Null, Hit, Search };

		CJob(JobType nType = Null, void* pData = NULL, int nStage = 0, DWORD nCost = 0)
			: m_nType( nType )
			, m_pData( pData )
			, m_nStage( nStage )
			, m_nCost( nCost )
		{
		}

		CJob(const CJob& oJob)
			: m_nType( oJob.m_nType )
			, m_pData( oJob.m_pData )
			, m_nStage( oJob.m_nStage )
			, m_nCost( oJob.m_nCost )
		{
		}

		CJob& operator=(const CJob& oJob)
		{
			m_nType = oJob.m_nType;
			m_pData = oJob.m_pData;
			m_nStage = oJob.m_nStage;
			m_nCost = oJob.m_nCost;
			return *this;
		}

		void Next()
		{
			++ m_nStage;
		}

		JobType GetType() const
		{
			return m_nType;
		}

		void* GetData() const
		{
			return m_pData;
		}

		int GetStage() const
		{
			return m_nStage;
		}

		// What the job was charged in m_oJobLimits when it was queued
		DWORD GetCost() const
		{
			return m_nCost;
		}

	protected:
		JobType	m_nType;
		void*	m_pData;
		int		m_nStage;
		DWORD	m_nCost;
	};
	CCriticalSection	m_pJobSection;	// m_oJobs and m_oJobLimits synchronization
	CList< CJob >		m_oJobs;
	Jobs::Limits		m_oJobLimits;	// Admission of new jobs: the cost of the jobs in m_oJobs and the one RunJobs holds

	// Process asynchronous jobs (hits, searches, etc.)
	void		RunJobs();
	void		ClearJobs();

	// Give back the capacity of a job that is gone for good; call with m_pJobSection held
	void		ReleaseJob(const CJob& oJob);
	void		LogJobPeaks();	// Debug line when the queue reaches a new high-water mark, at most once a minute; call with m_pJobSection held

	// Handle and destroy query searches
	bool		ProcessQuerySearch(CNetwork::CJob& oJob);

	// Handle and destroy query hits
	bool		ProcessQueryHits(CNetwork::CJob& oJob);

	// Get asynchronously resolved host
	ResolveStruct* GetResolve(HANDLE hAsync);

	// Clear asynchronous resolver queue
	void		ClearResolve();

	// Restore WinINet connection to Internet
	bool		InternetConnect();

	bool		PreRun();
	void		OnRun();
	void		PostRun();

private:
	WORD		m_nFirewallCheckedPort;		// Listening port the firewall was last checked for (0 = not yet)
	void		CheckFirewall(WORD nPort);	// Windows Firewall: does it allow the listening port? (network thread)

// Operations
public:
	// Initialize network: Windows Sockets.
	BOOL		Init();
	// Shutdown network
	void		Clear();
	BOOL		IsSelfIP(const IN_ADDR& nAddress) const;
	BOOL		IsSelfIP(const IN6_ADDR& nAddress) const;
	bool		IsAvailable() const;
	bool		IsConnected() const;
	DWORD		GetRunningThreadId() const { return (DWORD)m_nRunningThreadId; }	// Network thread ID while inside its loop, else 0 (lock-free)
	bool		IsListening() const;
	bool		IsListeningIPv6() const;
	bool		IsWellConnected() const;
	bool		IsStable() const;
	BOOL		IsFirewalled(int nCheck = CHECK_UDP) const;
	DWORD		GetStableTime() const;
	BOOL		IsConnectedTo(const IN_ADDR* pAddress) const;
	BOOL		IsConnectedTo(const IN6_ADDR* pAddress) const;
	BOOL		ReadyToTransfer(DWORD tNow) const;		// Are we ready to start downloading?

	BOOL		Connect(BOOL bAutoConnect = FALSE);
	void		Disconnect();
	BOOL		ConnectTo(LPCTSTR pszAddress, int nPort = 0, PROTOCOLID nProtocol = PROTOCOL_NULL, BOOL bNoUltraPeer = FALSE);
	// The external address the client has learnt: ExternalAddress.h. nSource says where the address comes from.
	BOOL		AcquireLocalAddress(AddressSource nSource, SOCKET hSocket, bool bPort = false, const IN_ADDR* pFromAddress = NULL, const IN6_ADDR* pFromIPv6Address = NULL);
	BOOL		AcquireLocalAddress(AddressSource nSource, LPCTSTR pszHeader, WORD nPort = 0, const IN_ADDR* pFromAddress = NULL, const IN6_ADDR* pFromIPv6Address = NULL);
	BOOL		AcquireLocalAddress(AddressSource nSource, const IN_ADDR& pAddress, WORD nPort = 0, const IN_ADDR* pFromAddress = NULL);
	BOOL		AcquireLocalAddress(AddressSource nSource, const IN6_ADDR& pAddress, WORD nPort = 0, const IN6_ADDR* pFromAddress = NULL);
	// Debug-level, rate-limited note that a timed lock on m_pSection was given up (one limiter per site)
	static void	LogLockTimeout(Diag::RateLimiter& oLimiter, LPCTSTR pszSite);
	static void	LogJobDrop(Diag::RateLimiter& oLimiter, LPCTSTR pszKind, DWORD nQueued, LPCTSTR pszUnit);
	static BOOL	Resolve(LPCTSTR pszHost, int nPort, SOCKADDR_IN* pHost, BOOL bNames = TRUE);
	BOOL		AsyncResolve(LPCTSTR pszAddress, WORD nPort, PROTOCOLID nProtocol, BYTE nCommand);
	// Pending network name resolves queue size
	UINT		GetResolveCount() const;
	BOOL		IsReserved(const IN_ADDR* pAddress) const;
	BOOL		IsReserved(const IN6_ADDR* pAddress) const;
	WORD		RandomPort() const;
	void		CreateID(Hashes::Guid& oID);
	BOOL		IsFirewalledAddress(const IN_ADDR* pAddress, BOOL bIncludeSelf = FALSE, BOOL bIgnoreLocalIP = Settings.Connection.IgnoreLocalIP) const;
	BOOL		IsFirewalledAddress(const IN6_ADDR* pAddress, BOOL bIncludeSelf = FALSE, BOOL bIgnoreLocalIP = Settings.Connection.IgnoreLocalIP) const;
	BOOL		IsValidAddressFor(const IN_ADDR* pForAddress, const IN_ADDR* pAddress) const;
	BOOL		IsValidAddressFor(const IN6_ADDR* pForAddress, const IN6_ADDR* pAddress) const;
	BOOL		IsHomeNetwork(const IN_ADDR* pAddress) const;
	BOOL		IsLocalAreaNetwork(const IN_ADDR* pAddress) const;
	bool		IsOwnSubnet(const IN_ADDR* pAddress);	// G1UdpIntake::FromOwnSubnet; needs m_pSection
	bool		IsOutside(const IN_ADDR* pAddress);		// Reachability::IsOutsideV4; needs m_pSection
	bool		IsOutside(const IN6_ADDR* pAddress) const;	// Reachability::IsOutsideV6
	// Reachability from outside: docs/design/2026-12-19-reachability-proof-design.md
	void		OnDatagramSent(const SOCKADDR_IN* pHost);
	void		OnDatagramSent(const SOCKADDR_IN6* pHost);
	void		OnDatagramReceived(const SOCKADDR_IN* pHost);
	void		OnDatagramReceived(const SOCKADDR_IN6* pHost);
	void		OnRelayedPong(const SOCKADDR_IN* pHost);	// needs m_pSection
	void		OnRelayedPong(const SOCKADDR_IN6* pHost);
	bool		TakeRelayPing(Reachability::RelayRound& oRound, bool bIPv6);
	void		OnRelayPingSent(bool bIPv6);
	void		OnIncomingConnection(const SOCKADDR_IN* pHost);
	void		OnIncomingConnection(const SOCKADDR_IN6* pHost);
	void		CheckIncomingConnections();				// needs m_pSection
	void		ClearUdpReachability();
	void		ClearTcpReachability();
	// Gnutella connect-back: docs/design/2026-12-19-g1-connect-back-design.md. IPv4 only.
	bool		TakeConnectBack(Reachability::RelayRound& oRound, bool bTcp);
	bool		IsContacted(const IN_ADDR* pAddress);
	void		OnConnectBackAsked(uint64_t nConnection, const Hashes::Guid& oGUID);
	void		OnConnectBackNotSent(uint64_t nConnection);
	bool		OnConnectBackPing(const SOCKADDR_IN* pHost, const Hashes::Guid& oGUID);	// needs m_pSection
	bool		AdmitConnectBackAnswer();
	void		ClearReachability(bool bIPv6);			// Both protocols, one address family
	int			GetNetworkLevel(const IN_ADDR* pAddress) const;
	int			GetNetworkLevel(const IN6_ADDR* pAddress) const;
	IN_ADDR		GetMyAddressFor(const IN_ADDR* pAddress) const;
	IN6_ADDR	GetMyAddressFor(const IN6_ADDR* pAddress) const;
	WORD		GetPort() const;

	BOOL		GetNodeRoute(const Hashes::Guid& oGUID, CNeighbour** ppNeighbour, SOCKADDR_IN* pEndpoint);
	BOOL		RoutePacket(CG2Packet* pPacket);
	BOOL		SendPush(const Hashes::Guid& oGUID, DWORD nIndex = 0);
	BOOL		RouteHits(CQueryHit* pHits, CPacket* pPacket);
	void		OnWinsock(WPARAM wParam, LPARAM lParam);

	// Handle push for downloads, chats and browsers
	BOOL		OnPush(const Hashes::Guid& oGUID, CConnection* pConnection);

	// Add query search to queue
	void		OnQuerySearch(CLocalSearch* pSearch);

	// Add query hit to queue
	// Both take ownership of their argument: a job that is not admitted is deleted here.
	// bSolicited: the hits answer a search of this client or a host browse.
	void		OnQueryHits(CQueryHit* pHits, bool bSolicited = false);

	// Safe way to accept socket
	static SOCKET AcceptSocket(SOCKET hSocket, SOCKADDR_IN* addr, LPCONDITIONPROC lpfnCondition, DWORD_PTR dwCallbackData = 0);
	static SOCKET AcceptSocket(SOCKET hSocket, SOCKADDR_IN6* addr, LPCONDITIONPROC lpfnCondition, DWORD_PTR dwCallbackData = 0);

	// Safe way to close socket
	static void	CloseSocket(SOCKET& hSocket, const bool bForce);
	// Safe way to send TCP data
	static int Send(SOCKET s, const char* buf, int len);
	// Safe way to send UDP data
	// bContact: whether the destination goes into Reachability::ContactedTable. Only an
	// acknowledgement, which answers a datagram that has already arrived, passes false.
	static int SendTo(SOCKET s, const char* buf, int len, const SOCKADDR_IN* pTo, bool bContact = true);
	static int SendTo(SOCKET s, const char* buf, int len, const SOCKADDR_IN6* pTo, bool bContact = true);
	// Safe way to receive TCP data
	static int Recv(SOCKET s, char* buf, int len);
	// Safe way to receive UDP data
	static int RecvFrom(SOCKET s, char* buf, int len, SOCKADDR_IN* pFrom);
	static int RecvFrom(SOCKET s, char* buf, int len, SOCKADDR_IN6* pFrom);
	// Safe way to call InternetOpen
	static HINTERNET InternetOpen();
	// Safe way to call WebRequest::Open
	static HINTERNET InternetOpenUrl(HINTERNET hInternet, LPCWSTR lpszUrl, LPCWSTR lpszHeaders, DWORD dwHeadersLength, DWORD dwFlags, HINTERNET& hConnect);
	// Safe way to call WSACleanup
	static void Cleanup();

	// Create TCP and UDP port mappings
	void MapPorts();
	// Remove TCP and UDP port mappings
	void DeletePorts();
	// UPnP success (called by UPnP-services)
	void OnMapSuccess();
	// UPnP error (called by UPnP-services)
	void OnMapFailed();

	friend class CHandshakes;
	friend class CNeighbours;
};

extern CNetwork Network;