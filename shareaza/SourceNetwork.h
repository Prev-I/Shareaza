//
// SourceNetwork.h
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

// The networks of an HTTP download source: which of them have to be on for CDownloadSource::CanInitiate
// to use it, and whether CDownloadWithSources::GetSourceURLs passes it on to Gnutella clients. Header-only
// and free of MFC, so tests/source-network/ can build it with any compiler.

#pragma once

namespace SourceNetwork
{

// Bits, as in CDownloadSource::m_nGnutella
const int	kNone	= 0;
const int	kG1		= 1;
const int	kG2		= 2;

// nAnswer: the networks the source's answers named. nHit: the networks whose search results gave the source.

// Whether the source may be used when only networks that are on may be used
inline bool IsAllowed(int nAnswer, int nHit, bool bNetwork, bool bG1, bool bG2)
{
	if ( nAnswer == kNone && nHit == kNone )
		return bNetwork;

	// Until an answer names a network, which of the two the source speaks is not known
	const int nNetworks = nAnswer == kNone ? ( kG1 | kG2 ) : ( nAnswer | nHit );

	return ( ( nNetworks & kG1 ) && bG1 ) || ( ( nNetworks & kG2 ) && bG2 );
}

// Whether the source is given to Gnutella clients as an alternate location
inline bool IsForGnutella(int nAnswer)
{
	return ( nAnswer & kG1 ) != 0;
}

} // namespace SourceNetwork
