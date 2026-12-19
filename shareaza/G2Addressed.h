//
// G2Addressed.h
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

#pragma once

#include <cstddef>
#include <cstdint>

namespace G2Addressed
{

// The 16 address bytes of a /TO first child, or null when the first child is not one. It reads
// the one encoding that names an address: control byte 0x48, length 0x10, name "TO", then the
// 16 bytes. Whether the bytes form a valid GUID is the caller's question.
inline const uint8_t* To(const uint8_t* pPayload, size_t nRemaining, bool bCompound)
{
	if ( ! bCompound || nRemaining < 4 + 16 )
		return nullptr;
	if ( pPayload[ 0 ] != 0x48 || pPayload[ 1 ] != 0x10 || pPayload[ 2 ] != 'T' || pPayload[ 3 ] != 'O' )
		return nullptr;
	return pPayload + 4;
}

enum class Verdict { Local, Forward, Drop };

// What CNetwork::RoutePacket does with a G2 packet. bHasTo: To found an address. bPush: the
// packet is a /PUSH. bForOther: the address is a valid GUID other than this node's. Only a /PUSH
// is routed by address.
inline Verdict Classify(bool bHasTo, bool bPush, bool bForOther)
{
	if ( ! bHasTo )
		return Verdict::Local;
	if ( ! bPush )
		return Verdict::Drop;
	return bForOther ? Verdict::Forward : Verdict::Local;
}

} // namespace G2Addressed
