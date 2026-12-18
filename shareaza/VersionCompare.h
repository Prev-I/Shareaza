//
// VersionCompare.h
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

// How the update check reads a release name into a four-part version number, and the order of
// two version numbers, which decides whether the version it found is newer than the running
// one. Header-only and free of MFC, so tests/version-check/ can build it with any compiler.

#pragma once

namespace VersionCompare
{
	// The release name from its first ASCII digit on, or null if it has none.
	template< class Ch >
	inline const Ch* FromFirstDigit(const Ch* pszName)
	{
		for ( ; *pszName ; ++pszName )
		{
			if ( *pszName >= '0' && *pszName <= '9' )
				return pszName;
		}
		return nullptr;
	}

	// Reads the version at the start of pszVersion into nVersion, the most significant part
	// first: four runs of ASCII digits joined by '.', each at most 65535. Text after the
	// fourth part is not read. False if pszVersion does not start with such a version.
	template< class Ch, class T >
	inline bool ReadVersion(const Ch* pszVersion, T (&nVersion)[4])
	{
		T nRead[ 4 ];
		for ( int i = 0 ; i < 4 ; ++i )
		{
			if ( i > 0 && *pszVersion++ != '.' )
				return false;
			if ( *pszVersion < '0' || *pszVersion > '9' )
				return false;
			unsigned long nPart = 0;
			for ( ; *pszVersion >= '0' && *pszVersion <= '9' ; ++pszVersion )
			{
				nPart = nPart * 10 + static_cast< unsigned long >( *pszVersion - '0' );
				if ( nPart > 65535 )
					return false;
			}
			nRead[ i ] = static_cast< T >( nPart );
		}
		for ( int i = 0 ; i < 4 ; ++i )
			nVersion[ i ] = nRead[ i ];
		return true;
	}

	// True if offered is newer than current. Both hold four parts, the most significant first.
	template< class T >
	inline bool IsNewer(const T (&current)[4], const T (&offered)[4])
	{
		for ( int i = 0 ; i < 4 ; ++i )
		{
			if ( current[ i ] != offered[ i ] )
				return current[ i ] < offered[ i ];
		}
		return false;
	}
}
