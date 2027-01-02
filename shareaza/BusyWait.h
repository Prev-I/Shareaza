//
// BusyWait.h
//
// Copyright (c) Shareaza Development Team, 2027.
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

// The wait after a busy answer (503) that states a time in Retry-After. Header-only and free of
// MFC, so tests/busy-wait/ can build it with any compiler.

#pragma once

#include <cstdint>

namespace BusyWait
{

const uint32_t kHour = 60 * 60;
const uint32_t kDay = 24 * kHour;

// The wait in seconds for the stated time nStated, at the caller's step nStep.
// 0 when no time is stated: this client's own retry time applies.
inline uint32_t Seconds(uint32_t nStated, uint32_t nStep)
{
	const uint32_t nMax = nStep < 20 ? kHour : kDay;
	if ( nStated >= nMax )
		return nStated;
	const uint64_t nWait = uint64_t( nStated ) << ( nStep < 20 ? nStep : 20 );
	return nWait < nMax ? uint32_t( nWait ) : nMax;
}

} // namespace BusyWait
