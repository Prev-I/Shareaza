//
// ShareazaThread.h
//
// Copyright (c) Shareaza Development Team, 2008-2014.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2 of
// the License, or (at your option) any later version.
//
// Shareaza is distributed in the hope that it will be useful,
// but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
// GNU General Public License for more details.
//
// You should have received a copy of the GNU General Public License
// along with Shareaza; if not, write to the Free Software
// Foundation, Inc., 59 Temple Place, Suite 330, Boston, MA  02111-1307  USA
//

#pragma once


#ifdef _DEBUG
	#define MS_VC_EXCEPTION	0x406D1388
	#define ALMOST_INFINITE	INFINITE
#else
	#define ALMOST_INFINITE	20000
#endif


#include "ThreadSlot.h"

class CRazaThread : public CWinThread
{
	DECLARE_DYNAMIC(CRazaThread)

public:
	CRazaThread(AFX_THREADPROC pfnThreadProc = NULL, LPVOID pParam = NULL);
	virtual ~CRazaThread();

	// pSlot: the owner's record of this thread, set before the thread runs and released when it ends
	virtual HANDLE CreateThread(LPCSTR pszName, int nPriority, DWORD dwCreateFlags, UINT nStackSize, LPSECURITY_ATTRIBUTES lpSecurityAttrs, CThreadSlot* pSlot);
	virtual BOOL InitInstance();
	virtual int Run();

	static void Add(CRazaThread* pThread, LPCSTR pszName);
	static void Remove(DWORD nThreadID);
	static bool IsThreadAlive(DWORD nThreadID);
	static bool SetThreadPriority(DWORD nThreadID, int nPriority);
	static HANDLE GetHandle(DWORD nThreadID);
	static void DeleteThread(DWORD nThreadID);
	static void DetachThread(DWORD nThreadID);
	static HANDLE BeginThread(LPCSTR pszName, AFX_THREADPROC pfnThreadProc,
							  LPVOID pParam, int nPriority = THREAD_PRIORITY_NORMAL, UINT nStackSize = 0,
							  DWORD dwCreateFlags = 0, LPSECURITY_ATTRIBUTES lpSecurityAttrs = NULL, CThreadSlot* pSlot = NULL);
	static void CloseThread(DWORD nThreadID, DWORD dwTimeout = ALMOST_INFINITE);

protected:
	typedef struct
	{
		CRazaThread*	pThread;	// Thread object
		LPCSTR			pszName;	// Thread name
	} CThreadTag;

	typedef CMap< DWORD, DWORD, CThreadTag, const CThreadTag& > CThreadMap;

	static CCriticalSection	m_ThreadMapSection;	// Guarding of m_ThreadMap
	static CThreadMap		m_ThreadMap;		// Map of running threads
	AFX_THREADPROC			m_pfnThreadProcExt;
	CThreadSlot*			m_pOwnerSlot;		// The owner's record of this thread; guarded by m_ThreadMapSection

	void ReleaseOwnerSlot();					// At the end of Run: clears the owner's record of this thread

private:
	CRazaThread(const CRazaThread&);
	CRazaThread& operator=(const CRazaThread&);
};
