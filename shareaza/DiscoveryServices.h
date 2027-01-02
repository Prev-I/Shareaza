//
// DiscoveryServices.h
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

#include "DiscoveryCount.h"
#include "DiscoveryPace.h"
#include "HttpRequest.h"
#include "G2UdpIntake.h"


#define DSGnutellaTCP		"gnutella1:host:"
#define DSGnutella2TCP		"gnutella2:host:"
#define DSGnutellaUDPHC		"uhc:"
#define DSGnutella2UDPKHL	"ukhl:"

// TODO: Remove Network locks
// TODO: Add support for concurrent webcache requests


class CDiscoveryService
{
public:
	enum Type
	{
		dsNull,
		dsGnutella,			// 'U' - Bootstrap and UDP Discovery Service
		dsWebCache,			// '1'/'2'/'M' - G1 service/G2 service/Multi-network service
		dsServerMet,		// 'D' - eDonkey service
		dsBlocked,			// 'X' - Blocked service
		dsDCHubList			// 'C' - DC++ service
	};

	enum SubType
	{
		dsOldBootStrap,
		dsGnutellaTCP,		// "gnutella1:host:" - DSGnutellaTCP
		dsGnutella2TCP,		// "gnutella2:host:" - DSGnutella2TCP
		dsGnutellaUDPHC,	// "uhc:"			 - DSGnutellaUDPHC
		dsGnutella2UDPKHL	// "ukhl:"			 - DSGnutella2UDPKHL
	};

	CDiscoveryService(Type nType = dsNull, LPCTSTR pszAddress = NULL);
	virtual ~CDiscoveryService();

	Type		m_nType;
	CString		m_sAddress;
	BOOL		m_bGnutella2;			// Webcache supports Gnutella 2
	BOOL		m_bGnutella1;			// Webcache supports Gnutella
	DWORD		m_tCreated;
	DWORD		m_tAccessed;
	DWORD		m_nAccesses;
	DWORD		m_tUpdated;
	DWORD		m_nUpdates;
	DWORD		m_nHosts;
	DWORD		m_nTotalHosts;
	DWORD		m_nURLs;
	DWORD		m_nTotalURLs;
	DWORD		m_nFailures;
	DWORD		m_nAccessPeriod;
	DWORD		m_nUpdatePeriod;
	SubType		m_nSubType;
	IN_ADDR		m_pAddress;
	WORD		m_nPort;
	Hashes::Guid	m_oPingGUID;		// GUID of the last ping sent to this G1 UDP host cache
	bool		m_bPingSent;			// m_oPingGUID is still awaited
	DWORD		m_tRequested;			// When the last hub-list request to this service was sent, 0 if none
	DWORD		m_tAnswered;			// m_tRequested of the last request a hub list was taken for, 0 if none
	CString		m_sPong;

	void		Remove(BOOL bCheck = TRUE);
	void		OnSuccess();
	void		OnFailure();
	void		OnCopyGiven();			//Used in Datagrams.cpp

private:
	void		OnAccess();
	void		OnGivenHosts();
	void		OnHostAdd(int nCount = 1);
	void		OnURLAdd(int nCount = 1);
	void		Serialize(CArchive& ar, int nVersion);
	BOOL		ResolveGnutella(BOOL bForced);

	friend class CDiscoveryServices;	
};

class CDiscoveryServices : public CThreadImpl
{
public:
	CDiscoveryServices();
	virtual ~CDiscoveryServices();
	
	enum Mode
	{
		wcmHosts,			// Query G1 service/G2 service/Multi-network service for hosts
		wcmCaches,			// Query G1 service/G2 service/Multi-network service for caches
		wcmUpdate,			// Update web cache (also includes advertising of a random web cache)
		wcmSubmit,			// Advertise web cache to a random web cache
		wcmServerMet,		// Query eDonkey service
		wcmDCHubList		// Query DC++ service
	};

protected:
	CList< CDiscoveryService* > m_pList;
	CHttpRequest		m_pRequest;
	CDiscoveryService*	m_pWebCache;
	Mode				m_nWebCache;
	CDiscoveryService*	m_pSubmit;
	PROTOCOLID			m_nLastQueryProtocol;		// Protocol that was queried most recently
	DWORD				m_tUpdated;					// Time a webcache was last updated
	PROTOCOLID			m_nLastUpdateProtocol;		// Protocol that had a service update most recently
	BOOL				m_bFirstTime;
	DWORD				m_tExecute;					// Time the Execute() function was last run
	DWORD				m_tQueried;					// Time a webcache/MET was last queried
	DiscoveryPace::Pace	m_oPaceG1;					// Web cache queries for G1 hosts; needs Network.m_pSection
	DiscoveryPace::Pace	m_oPaceG2;					// Web cache queries for G2 hosts; needs Network.m_pSection
	BOOL				m_bBeyondCap;				// AddDefaults() in progress: Add() skips the CacheCount cap
	CStringA			m_sDefaults;				// DefaultServices.dat, read once per run
	BOOL				m_bDefaultsRead;			// m_sDefaults holds the file
	DiscoveryCount::G1Refill m_oG1Refill;			// Refills while a kept service fails

public:
	DWORD				m_tBroadcast;				// Time of the last broadcast discovery, 0 if none; needs Network.m_pSection
	G2UdpIntake::BroadcastAnswers m_oBroadcastAnswers;	// Hosts whose answer to m_tBroadcast was taken; needs Network.m_pSection
	G2UdpIntake::AnswerLimit m_oRequestLimit;		// Answers to hub-list requests; needs Network.m_pSection
	G2UdpIntake::AnswerLimit m_oDiscoveryLimit;		// Answers to discovery requests; needs Network.m_pSection

public:
	POSITION			GetIterator() const;
	CDiscoveryService*	GetNext(POSITION& pos) const;
	BOOL				Check(const CDiscoveryService* pService, CDiscoveryService::Type nType = CDiscoveryService::dsNull) const;
	BOOL				Add(CDiscoveryService* pService);
	BOOL				Add(LPCTSTR pszAddress, CDiscoveryService::Type nType, PROTOCOLID nProtocol = PROTOCOL_NULL);
	BOOL				CheckMinimumServices();
//	DWORD				MetQueried() const;
	DWORD				LastExecute() const;
	static bool			HasQueryOrFragment(LPCTSTR pszAddress);
	static bool			IsCacheAddress(LPCTSTR pszAddress);	// Checks the form of a web cache address
	static bool			CanSubmit(LPCTSTR pszAddress);		// An address to pass on to another web cache
	CDiscoveryService*	GetByAddress(LPCTSTR pszAddress) const;
	CDiscoveryService*	GetTwin(LPCTSTR pszAddress, CDiscoveryService::Type nType, BOOL bGnutella1 = FALSE, BOOL bGnutella2 = FALSE) const;	// A service of this type that serves these networks, listed at the same address under the other scheme
	CDiscoveryService*	GetByAddress(const IN_ADDR* pAddress, WORD nPort, CDiscoveryService::SubType nSubType );
	BOOL				Load();
	BOOL				Save();
	BOOL				Update();
	BOOL				Execute(PROTOCOLID nProtocol = PROTOCOL_NULL, USHORT nForceDiscovery = FALSE);
	void				ExecuteBootstraps(PROTOCOLID nProtocol = PROTOCOL_NULL);
	void				Stop();
	void				Clear();
	BOOL				Query(CDiscoveryService* pService, Mode nMode);
	void				OnResolve(PROTOCOLID nProtocol, LPCTSTR szAddress, const IN_ADDR* pAddress = NULL, WORD nPort = 0);

protected:
	void				Remove(CDiscoveryService* pService, BOOL bCheck = TRUE);
	DWORD				GetCount(CDiscoveryService::Type nType = CDiscoveryService::dsNull, PROTOCOLID nProtocol = PROTOCOL_NULL) const;
	BOOL				CheckWebCacheValid(LPCTSTR pszAddress);
	int					ExecuteBootstraps(int nCount, BOOL bUDP = FALSE, PROTOCOLID nProtocol = PROTOCOL_NULL);
	void				Serialize(CArchive& ar);
	BOOL				RequestRandomService(PROTOCOLID nProtocol);	
	DiscoveryPace::Pace*	GetPace(PROTOCOLID nProtocol);
	CDiscoveryService*  GetRandomService(PROTOCOLID nProtocol);
	CDiscoveryService*	GetRandomWebCache(PROTOCOLID nProtocol, BOOL bWorkingOnly, CDiscoveryService* pExclude = NULL, BOOL bForUpdate = FALSE, BOOL bToSubmit = FALSE);
	BOOL				RequestWebCache(BOOL bForced, CDiscoveryService* pService, Mode nMode, PROTOCOLID nProtocol = PROTOCOL_NULL);
	void				OnRun();
	BOOL				RunWebCacheGet(BOOL bCache);
	BOOL				RunWebCacheUpdate();
	BOOL				RunWebCacheFile();
	BOOL				SendWebCacheRequest(const CString& strURL, bool bRedirect = false);
	BOOL				EnoughServices();
	const CStringA&		DefaultList();
	int					G1Required();
	BOOL				KeepFailingDefault(const CDiscoveryService* pService);
	void				RefillG1();
	BOOL				AddDefaults(BOOL bBeyondCap = FALSE);
	BOOL				MergeNewDefaults();
	void				MergeURLs();

	friend class CDiscoveryService;

private:
	CDiscoveryServices(const CDiscoveryServices&);
	CDiscoveryServices& operator=(const CDiscoveryServices&);
};

extern CDiscoveryServices DiscoveryServices;
