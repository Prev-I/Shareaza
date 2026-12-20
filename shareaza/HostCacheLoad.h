//
// HostCacheLoad.h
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

// Which host cache list each saved record loads into. Header-only and free of MFC, so
// tests/host-cache-load/ can build it with any compiler.
//
// The host cache file holds one record per list, each tagged with its list's protocol, and more
// than one list may share a protocol. The n-th record of a protocol loads into the n-th list of
// that protocol; a record with no such list loads into none.

#pragma once

#include <cstddef>
#include <vector>

namespace HostCacheLoad
{

const size_t kNoList = static_cast< size_t >( -1 );

class ListRoute
{
public:
	// nListProtocols holds the protocol of each list, in list order.
	explicit ListRoute(const std::vector< int >& nListProtocols) :
		m_nProtocols( nListProtocols ),
		m_bLoaded( nListProtocols.size(), false )
	{
	}

	// The index of the list the next saved record of nProtocol loads into, or kNoList.
	size_t Next(int nProtocol)
	{
		for ( size_t i = 0 ; i < m_nProtocols.size() ; ++i )
		{
			if ( m_nProtocols[ i ] == nProtocol && ! m_bLoaded[ i ] )
			{
				m_bLoaded[ i ] = true;
				return i;
			}
		}
		return kNoList;
	}

private:
	std::vector< int >	m_nProtocols;
	std::vector< bool >	m_bLoaded;
};

} // namespace HostCacheLoad
