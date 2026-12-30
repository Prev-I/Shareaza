//
// SourceTime.h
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

// When a download source may be tried again (CDownloadSource::m_tAttempt): milliseconds on a
// 64-bit clock that does not wrap, GetTickCount64, with 0 for no time set. Header-only and free
// of MFC, so tests/source-time/ can build it with any compiler.

#pragma once

#include <cstdint>

namespace SourceTime
{

const uint32_t kActive = 15 * 60 * 1000;	// A source due within this time counts as active

// The time nDelay after tNow; never 0.
inline uint64_t After(uint64_t tNow, uint32_t nDelay)
{
	const uint64_t tAfter = tNow + nDelay;
	return tAfter ? tAfter : 1;
}

// Whether a time is set and has come.
inline bool Due(uint64_t tAttempt, uint64_t tNow)
{
	return tAttempt != 0 && tAttempt <= tNow;
}

// Whether a source counts as active: no time set, due, or due soon.
inline bool Active(uint64_t tAttempt, uint64_t tNow)
{
	return tAttempt <= tNow || tAttempt - tNow <= kActive;
}

} // namespace SourceTime
