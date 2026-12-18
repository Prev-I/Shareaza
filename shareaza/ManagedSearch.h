//
// ManagedSearch.h
//
// Copyright (c) Shareaza Development Team, 2002-2012.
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

#include "QuerySearch.h"
#include "G1Guess.h"

class CPacket;
class CNeighbour;
class CManagedSearch;
class CSearchManager;


typedef CComObjectPtr< CManagedSearch > CSearchPtr;


// A GUID as the GUESS core holds it, 16 opaque bytes, and back.
inline G1Guess::Correlator GuessCorrelator(const Hashes::Guid& oGUID)
{
	G1Guess::Correlator oOut = {};
	CopyMemory( oOut.bytes, &oGUID[ 0 ], sizeof( oOut.bytes ) );
	return oOut;
}

inline Hashes::Guid GuessGuid(const G1Guess::Correlator& oIn)
{
	Hashes::Guid oOut;
	CopyMemory( &oOut[ 0 ], oIn.bytes, sizeof( oIn.bytes ) );
	oOut.validate();
	return oOut;
}


class CManagedSearch : public CComObject
{
	DECLARE_DYNAMIC(CManagedSearch)

public:
	CManagedSearch(CQuerySearch* pSearch = NULL, int nPriority = 0);

	typedef CMap< DWORD, DWORD, DWORD, DWORD > CDwordDwordMap;
	
	enum { spHighest, spMedium, spLowest, spMax };

	inline CQuerySearchPtr GetSearch() const
	{
		return m_pSearch;
	}

	inline bool IsEqualGUID(const Hashes::Guid& oGUID) const
	{
		return ( m_pSearch && validAndEqual( m_pSearch->m_oGUID, oGUID ) ) || IsGuessGUID( oGUID );
	}

	inline bool IsGuessGUID(const Hashes::Guid& oGUID) const
	{
		return validAndEqual( m_oGuessGUID, oGUID );
	}

	inline CSchemaPtr GetSchema() const
	{
		return m_pSearch ? m_pSearch->m_pSchema : NULL;
	}

	inline bool IsActive() const
	{
		return ( m_bActive != FALSE );
	}

	inline void SetActive(BOOL bActive)
	{
		InterlockedExchange( (LONG*)&m_bActive, bActive );
	}

	inline void SetPriority(int nPriority)
	{
		InterlockedExchange( (LONG*)&m_nPriority, nPriority );
	}

	inline int GetPriority()
	{
		return m_nPriority;
	}

	inline static DWORD Compress(const IN6_ADDR nAddress)
	{
		const DWORD* n = (DWORD*) &nAddress;
		return n[0] ^ n[1] ^ n[2] ^ n[3];
	}

	void	Serialize(CArchive& ar);
	void	Start();
	void	Stop();
	BOOL	Execute(int nPriorityClass);		// Run search of specified priority class
	void	OnHostAcknowledge(DWORD nAddress);
	BOOL	IsLastSearch();						// Check GUID of latest text search on ED2K and DC++ networks
	void	CreateGUID();
	void	EndGuess();							// "Search More": the GUESS phase ends and does not resume

	BOOL			m_bAllowG1;					// Gnutella search enabled
	BOOL			m_bAllowG2;					// Gnutella2 search enabled
	BOOL			m_bAllowED2K;				// eDonkey2000 search enabled
	BOOL			m_bAllowDC;					// DC++ search enabled
	BOOL			m_bAllowGuess;				// Gnutella GUESS query of ultrapeers enabled
	BOOL			m_bReceive;
	DWORD			m_nHits;					// Total hits
	DWORD			m_nHubs;					// Number of G2 hubs searched
	DWORD			m_nLeaves;					// Number of G2 leaves searched
	DWORD			m_nQueryCount;				// Total Gnutella2 queries sent
	DWORD			m_nG1Ultrapeers;			// Number of G1 ultrapeers queried, over TCP or GUESS
	DWORD			m_tLastED2K;				// Time an ed2k server was last searched
	DWORD			m_tMoreResults;				// Time more results were requested from an ed2k server

protected:
	virtual ~CManagedSearch();

	int				m_nPriority;
	BOOL			m_bActive;
	DWORD			m_tLastG2;					// Time a G2 hub was last searched
	CQuerySearchPtr m_pSearch;					// Search handler	
	CDwordDwordMap	m_pNodes;					// Pair of IPv4 or Compress( IPv6 ) and query time (s)
	DWORD			m_tExecute;					// Search execute time (ticks)

	// G1: the ultrapeer step, the multicast and GUESS
	CDwordDwordMap	m_pG1Nodes;					// Pair of IP and last sent packet TTL
	CDwordDwordMap	m_pG1Queried;				// IPs of the G1 ultrapeers sent a query, over TCP or GUESS
	DWORD			m_tLastG1;					// Time a G1 multicast search was sent
	Hashes::Guid	m_oGuessGUID;				// GUID of the GUESS queries, set once in the constructor
	G1Guess::Phase	m_oGuess;					// Guarded by SearchManager.m_pSection

	BOOL	ExecuteNeighbours(const DWORD tTicks, const DWORD tSecs);
	bool	ExecuteG1Neighbour(const CNeighbour* pNeighbour, const DWORD nAddress, const DWORD tSecs, CPacket*& pPacket);
	void	OnG1Queried(const DWORD nAddress);
	BOOL	ExecuteSources(const DWORD tTicks, const DWORD tSecs);
	BOOL	ExecuteG1Mesh(const DWORD tTicks, const DWORD tSecs);
	BOOL	ExecuteG2Mesh(const DWORD tTicks, const DWORD tSecs);
	BOOL	ExecuteDonkeyMesh(const DWORD tTicks, const DWORD tSecs);
	void	ExecuteG1Guess();

	friend class CSearchManager;				// m_oGuess, m_oGuessGUID

private:
	CManagedSearch(const CManagedSearch&);
	CManagedSearch& operator=(const CManagedSearch&);
};
