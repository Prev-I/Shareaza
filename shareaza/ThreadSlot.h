//
// ThreadSlot.h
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

// The record a worker's owner keeps of its thread, and the rule for starting one. CThreadImpl
// keeps a CThreadSlot; CRazaThread sets it when the thread is created and releases it when the
// thread ends. Header-only and free of MFC, so tests/thread-slot/ can build it with any compiler.

#pragma once

#include <atomic>

// The id of the owner's worker thread; 0 when there is none
class CThreadSlot
{
public:
	CThreadSlot() : m_nID( 0 ) {}

	unsigned long Get() const
	{
		return m_nID.load();
	}

	// The starter records the new thread, before the thread runs
	void Set(unsigned long nID)
	{
		m_nID.store( nID );
	}

	// The closer, or the ending thread, clears the slot if it still holds nID. Never clears another
	// thread's id. Returns whether it cleared.
	bool Release(unsigned long nID)
	{
		return nID != 0 && m_nID.compare_exchange_strong( nID, 0ul );
	}

private:
	std::atomic< unsigned long > m_nID;

	CThreadSlot(const CThreadSlot&);
	CThreadSlot& operator=(const CThreadSlot&);
};

enum ThreadBegin
{
	threadBeginRunning,		// a thread runs already
	threadBeginRefused,		// a close of this owner is in progress
	threadBeginStart		// start a thread
};

// What BeginThread does, given whether the slot's thread is alive and whether a close of the same
// owner is in progress
inline ThreadBegin DecideThreadBegin(bool bAlive, bool bClosing)
{
	if ( bAlive )
		return threadBeginRunning;
	return bClosing ? threadBeginRefused : threadBeginStart;
}
