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

// The order of two four-part version numbers, as the update check uses it to decide whether
// the version it found is newer than the running one. Header-only and free of MFC, so
// tests/version-check/ can build it with any compiler.

#pragma once

namespace VersionCompare
{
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
