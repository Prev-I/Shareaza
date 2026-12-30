//
// DiscoveryCount.h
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

// Whether the discovery service list holds enough services, or the default list must be added,
// and whether a default G1 service that keeps failing stays listed.
// Header-only and free of MFC, so tests/discovery-count/ can build it with any compiler.

#pragma once

#include "WebAddress.h"

#include <cstddef>
#include <vector>

namespace DiscoveryCount
{

// Services in the list, by type and by protocol.
struct Counts
{
	int nWebCache;		// Web caches, any protocol
	int nServerMet;		// eDonkey server.met files
	int nDCHubList;		// DC++ hub lists
	int nG1;			// Web caches marked for G1, and G1 UDP host caches
	int nG2;			// Web caches marked for G2, and G2 UDP known hub lists
};

// G1 services the list wants when G1 is on. The default list may hold fewer.
const int G1_WANTED = 3;

// G1 services the list must hold: none with G1 off, and never more than the default list
// holds, or the defaults would be added again at every check.
inline int G1Required(bool bG1Enabled, int nDefaultG1)
{
	if ( ! bG1Enabled )
		return 0;
	return nDefaultG1 < G1_WANTED ? nDefaultG1 : G1_WANTED;
}

inline bool Enough(const Counts& oCounts, int nG1Required)
{
	return oCounts.nWebCache  >= 1 &&
		   oCounts.nG2        >= 5 &&
		   oCounts.nG1        >= nG1Required &&
		   oCounts.nServerMet >= 2 &&
		   oCounts.nDCHubList >= 1;
}

namespace Detail
{

inline bool IsBlank(char c)
{
	return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

inline char Lower(char c)
{
	return ( c >= 'A' && c <= 'Z' ) ? static_cast< char >( c - 'A' + 'a' ) : c;
}

inline bool EqualNoCase(const char* pA, const char* pB, size_t nLength)
{
	for ( size_t i = 0 ; i < nLength ; ++i )
	{
		if ( Lower( pA[ i ] ) != Lower( pB[ i ] ) )
			return false;
	}
	return true;
}

struct Range
{
	const char* pText;
	size_t nLength;
};

} // namespace Detail

namespace Detail
{

// Calls oVisit( cCode, oAddress ) for each line with a code and an address, read as
// CBuffer::ReadLine() reads them: a last line with no newline is not read.
// CDiscoveryServices::AddDefaults() takes the address from the third character on,
// and CDiscoveryServices::Add() trims it.
template< class Visit >
inline void ForEachLine(const char* pText, size_t nLength, Visit oVisit)
{
	size_t nLine = 0;
	for ( size_t nEnd = 0 ; nEnd < nLength ; ++nEnd )
	{
		if ( pText[ nEnd ] != '\n' )
			continue;

		size_t nFirst = nLine, nLast = nEnd;
		nLine = nEnd + 1;
		while ( nFirst < nLast && IsBlank( pText[ nFirst ] ) ) ++nFirst;
		while ( nLast > nFirst && IsBlank( pText[ nLast - 1 ] ) ) --nLast;
		if ( nLast - nFirst < 3 )
			// Blank, or a code with no address
			continue;

		size_t nAddress = nFirst + 2;
		while ( nAddress < nLast && IsBlank( pText[ nAddress ] ) ) ++nAddress;
		const Range oAddress = { pText + nAddress, nLast - nAddress };
		if ( oAddress.nLength != 0 )
			oVisit( pText[ nFirst ], oAddress );
	}
}

// Whether a blocked address, ignoring case, is part of the address, or blocks it under the other
// scheme, as CDiscoveryServices::CheckWebCacheValid() tests it
inline bool IsBlocked(const Range& oAddress, const std::vector< const char* >& oBlocked)
{
	for ( const char* pszBlocked : oBlocked )
	{
		size_t nBlocked = 0;
		while ( pszBlocked[ nBlocked ] ) ++nBlocked;
		if ( WebAddress::IsTwinBlocked( oAddress.pText, oAddress.nLength, pszBlocked, nBlocked ) )
			return true;
		for ( size_t nAt = 0 ; nAt + nBlocked <= oAddress.nLength ; ++nAt )
		{
			if ( EqualNoCase( oAddress.pText + nAt, pszBlocked, nBlocked ) )
				return true;
		}
	}
	return false;
}

// Whether a default list line is a G1 service: a "1" or "M" web cache, or a "U" line that
// names a uhc: host cache
inline bool IsG1ServiceLine(char cCode, const Range& oAddress)
{
	if ( cCode == '1' || cCode == 'M' )
		return true;
	return cCode == 'U' && oAddress.nLength >= 4 && EqualNoCase( oAddress.pText, "uhc:", 4 );
}

} // namespace Detail

// G1 services that CDiscoveryServices::AddDefaults() adds from the default list: "1" and "M"
// web caches, and "U" lines that name a uhc: host cache. An address is counted once, and so is a
// web cache at both http:// and https://. A service
// that a blocked address is part of is not counted, since Add() refuses it.
inline int CountDefaultG1(const char* pText, size_t nLength, const std::vector< const char* >& oBlocked)
{
	std::vector< Detail::Range > oSeen;

	Detail::ForEachLine( pText, nLength, [&]( char cCode, const Detail::Range& oAddress )
	{
		if ( ! Detail::IsG1ServiceLine( cCode, oAddress ) || Detail::IsBlocked( oAddress, oBlocked ) )
			return;

		bool bListed = false;
		for ( size_t i = 0 ; i < oSeen.size() && ! bListed ; ++i )
			bListed = ( oSeen[ i ].nLength == oAddress.nLength &&
				Detail::EqualNoCase( oSeen[ i ].pText, oAddress.pText, oAddress.nLength ) ) ||
				WebAddress::IsTwin( oSeen[ i ].pText, oSeen[ i ].nLength, oAddress.pText, oAddress.nLength );
		if ( ! bListed )
			oSeen.push_back( oAddress );
	} );

	return static_cast< int >( oSeen.size() );
}

// The same, with no address blocked
inline int CountDefaultG1(const char* pText, size_t nLength)
{
	return CountDefaultG1( pText, nLength, std::vector< const char* >() );
}

// Whether an address is a G1 service of the default list, as CountDefaultG1() reads it, ignoring
// case. Lines are compared with their blanks trimmed only: a line that CDiscoveryServices::Add()
// would trim further, such as one ending in "." or "//", is listed under another address and
// not found.
inline bool IsDefaultG1Service(const char* pText, size_t nLength, const char* pszAddress)
{
	size_t nAddress = 0;
	while ( pszAddress[ nAddress ] ) ++nAddress;

	bool bFound = false;
	Detail::ForEachLine( pText, nLength, [&]( char cCode, const Detail::Range& oAddress )
	{
		if ( Detail::IsG1ServiceLine( cCode, oAddress ) && oAddress.nLength == nAddress &&
			 Detail::EqualNoCase( oAddress.pText, pszAddress, nAddress ) )
			bFound = true;
	} );
	return bFound;
}

// Whether a service that reached the failure limit stays listed. A default G1 service does
// while removing it would leave fewer G1 services than the list needs, since the defaults
// would then be added again.
inline bool KeepFailing(bool bDefaultG1Service, int nG1Listed, int nG1Required)
{
	return bDefaultG1Service && nG1Listed - 1 < nG1Required;
}

// Calls oVisit( cCode, pszAddress, nAddress ) for each G1 service of the default list, as
// CountDefaultG1() reads it, with no address blocked. An address may come more than once.
template< class Visit >
inline void ForEachDefaultG1(const char* pText, size_t nLength, Visit oVisit)
{
	Detail::ForEachLine( pText, nLength, [&]( char cCode, const Detail::Range& oAddress )
	{
		if ( Detail::IsG1ServiceLine( cCode, oAddress ) )
			oVisit( cCode, oAddress.pText, oAddress.nLength );
	} );
}

// When to add the default G1 services again while a kept one fails: when the list holds fewer
// G1 services than it needs, unless the last refill left the same shortage.
class G1Refill
{
public:
	G1Refill() : m_nListed( 0 ), m_nRequired( 0 ) {}

	bool Due(int nG1Listed, int nG1Required)
	{
		if ( nG1Listed >= nG1Required )
			// No shortage: the next one is a new one
			m_nListed = m_nRequired = 0;

		return nG1Listed < nG1Required &&
			( nG1Listed != m_nListed || nG1Required != m_nRequired );
	}

	// Records what the list holds and needs after a refill
	void Done(int nG1Listed, int nG1Required)
	{
		m_nListed = nG1Listed;
		m_nRequired = nG1Required;
	}

private:
	int m_nListed;		// The numbers the last refill left
	int m_nRequired;
};

} // namespace DiscoveryCount
