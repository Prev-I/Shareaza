//
// UpdateCheckRule.h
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

// Who is asked whether Shareaza may check for new versions, when a check is due, and how a
// copy that Scoop installed is recognized. Header-only and free of MFC, so tests/version-check/
// can build it with any compiler.

#pragma once

namespace UpdateCheckRule
{
	// Whether the question needs no answer any more: a new user has the check on, and so has
	// everyone who kept it on. If they turn it off later, that is their answer.
	inline bool IsAnswered(bool bFirstRun, bool bCheck, bool bAnswered)
	{
		return bAnswered || bFirstRun || bCheck;
	}

	inline bool ShouldAsk(bool bCheck, bool bAnswered, bool bScoop)
	{
		return ! bCheck && ! bAnswered && ! bScoop;
	}

	// Whether to check now. nNext is the time of the next check: 0 is now, 0xFFFFFFFF is never.
	// A check that the user asks for is always due. Scoop manages its copies, so they
	// make no check of their own.
	inline bool IsDue(bool bCheck, bool bUser, bool bScoop, unsigned long nNext, unsigned long nNow)
	{
		if ( bUser )
			return true;
		if ( ! bCheck || bScoop || nNext == 0xFFFFFFFFul )
			return false;
		return nNow >= nNext;
	}

	// Scoop keeps scoop-install.json beside the programs that it installs. Older versions of
	// Scoop wrote manifest.json and install.json.
	inline bool IsScoop(bool bScoopInstall, bool bManifest, bool bInstall)
	{
		return bScoopInstall || ( bManifest && bInstall );
	}
}
