//
// test_thread_slot.cpp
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

// Tests shareaza/ThreadSlot.h: the slot rules, the start rule, and every interleaving of a model of
// one close. The model has three actors, written from CThreadImpl::CloseThread, CRazaThread::Run
// and CThreadImpl::BeginThread:
// - the closer marks the close in progress and reads the slot; once the thread it read has left
//   the thread map (or there was none), it releases that id; then it ends the close;
// - the worker A releases its own id at the end of Run, then leaves the thread map;
// - a starter asks to start thread B, deciding and setting in one step, as a call made from the
//   closer's own message loop does. CRazaThread::CreateThread puts B in the thread map before it
//   sets the slot, so B is alive as soon as the slot names it.
// The closer marks the close and reads the slot in one step: on the closer's own thread no message
// is handled between the two. Two more runs cover a starter on another thread, which may decide
// before the close is marked (modelled as a starter that does not see the close), and a worker
// ended by TerminateThread, which never releases its own id.

#include "ThreadSlot.h"

#include <cstdio>

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bOK, const char* pszWhat)
{
	++g_nChecks;
	if ( ! bOK )
	{
		++g_nFailed;
		std::printf( "FAIL: %s\n", pszWhat );
	}
}

static const unsigned long kA = 0x1A;	// the worker being closed
static const unsigned long kB = 0x2B;	// a thread a starter would start

static void TestSlot()
{
	CThreadSlot oSlot;
	Check( oSlot.Get() == 0, "a new slot holds no thread" );
	oSlot.Set( kA );
	Check( oSlot.Get() == kA, "Set records the thread" );
	Check( oSlot.Release( kA ) && oSlot.Get() == 0, "the thread's own release clears it" );
	Check( ! oSlot.Release( kA ), "a second release clears nothing" );
	Check( ! oSlot.Release( 0 ) && oSlot.Get() == 0, "releasing no thread does nothing" );

	oSlot.Set( kB );
	Check( ! oSlot.Release( kA ), "a late release by an ended thread..." );
	Check( oSlot.Get() == kB, "...keeps the newer thread" );
	Check( ! oSlot.Release( 0 ) && oSlot.Get() == kB, "releasing no thread keeps it too" );
}

static void TestDecide()
{
	Check( DecideThreadBegin( true, false ) == threadBeginRunning, "a live thread: nothing to start" );
	Check( DecideThreadBegin( true, true ) == threadBeginRunning, "a live thread during a close: as before" );
	Check( DecideThreadBegin( false, true ) == threadBeginRefused, "no live thread during a close: refused" );
	Check( DecideThreadBegin( false, false ) == threadBeginStart, "no live thread, no close: start" );
}

// One state of the model. The slot is kept as a value so states can be copied.
struct Model
{
	unsigned long	nSlot;
	bool			bClosing;
	unsigned long	nCaptured;
	bool			bAInMap;
	bool			bBStarted;
	int				nCloser;	// steps done: 0 none, 1 read, 2 released, 3 ended
	int				nWorker;	// steps done: 0 none, 1 released, 2 left the map
	bool			bStarterDone;
};

static bool Alive(const Model& m)
{
	return ( m.nSlot == kA && m.bAInMap ) || ( m.nSlot == kB && m.bBStarted );
}

// Applies a slot operation to a model through the header
static unsigned long SlotGet(const Model& m)
{
	CThreadSlot oSlot;
	if ( m.nSlot ) oSlot.Set( m.nSlot );
	return oSlot.Get();
}

static unsigned long SlotRelease(const Model& m, unsigned long nID)
{
	CThreadSlot oSlot;
	if ( m.nSlot ) oSlot.Set( m.nSlot );
	oSlot.Release( nID );
	return oSlot.Get();
}

static bool g_bStarterSeesClose = true;
static bool g_bWorkerTerminated = false;

static void StarterStep(Model& m)
{
	m.bStarterDone = true;
	if ( DecideThreadBegin( Alive( m ), g_bStarterSeesClose && m.bClosing ) == threadBeginStart )
	{
		CThreadSlot oSlot;
		oSlot.Set( kB );
		m.nSlot = oSlot.Get();
		m.bBStarted = true;
	}
}

static int g_nEnds = 0;
static bool g_bStartedInWindow = false;
static bool g_bLost = false;
static bool g_bWrongEnd = false;

// Every interleaving of the closer, the worker and, while the close is in progress, the starter
static void Explore(const Model& m, bool bWithStarter)
{
	bool bAny = false;

	if ( m.nCloser == 0 )
	{
		Model n = m;
		n.bClosing = true;
		n.nCaptured = SlotGet( m );
		n.nCloser = 1;
		bAny = true;
		Explore( n, bWithStarter );
	}
	else if ( m.nCloser == 1 && ( m.nCaptured == 0 || ( m.nCaptured == kA && ! m.bAInMap ) ) )
	{
		Model n = m;
		n.nSlot = SlotRelease( m, m.nCaptured );
		n.nCloser = 2;
		bAny = true;
		Explore( n, bWithStarter );
	}
	else if ( m.nCloser == 2 )
	{
		Model n = m;
		n.bClosing = false;
		n.nCloser = 3;
		bAny = true;
		Explore( n, bWithStarter );
	}

	if ( m.nWorker == 0 )
	{
		Model n = m;
		if ( ! g_bWorkerTerminated )
			n.nSlot = SlotRelease( m, kA );
		n.nWorker = 1;
		bAny = true;
		Explore( n, bWithStarter );
	}
	else if ( m.nWorker == 1 )
	{
		Model n = m;
		n.bAInMap = false;
		n.nWorker = 2;
		bAny = true;
		Explore( n, bWithStarter );
	}

	if ( bWithStarter && ! m.bStarterDone && m.nCloser >= 1 && m.nCloser <= 2 )
	{
		Model n = m;
		StarterStep( n );
		bAny = true;
		Explore( n, bWithStarter );
	}

	if ( ! bAny )
	{
		++g_nEnds;
		if ( m.bBStarted )
			g_bStartedInWindow = true;
		if ( m.bBStarted && m.nSlot != kB )
			g_bLost = true;
		if ( ! m.bBStarted && m.nSlot != 0 )
			g_bWrongEnd = true;
	}
}

static Model Start()
{
	Model m = {};
	CThreadSlot oSlot;
	oSlot.Set( kA );
	m.nSlot = oSlot.Get();
	m.bAInMap = true;
	return m;
}

static void Run(bool bWithStarter, bool bSeesClose, bool bTerminated)
{
	g_nEnds = 0; g_bStartedInWindow = g_bLost = g_bWrongEnd = false;
	g_bStarterSeesClose = bSeesClose;
	g_bWorkerTerminated = bTerminated;
	Explore( Start(), bWithStarter );
	g_bStarterSeesClose = true;
	g_bWorkerTerminated = false;
}

static void TestInterleavings()
{
	Run( false, true, false );
	Check( g_nEnds > 0, "a close alone: the model reaches its end" );
	Check( ! g_bWrongEnd, "a close alone: the slot always ends empty" );

	Run( false, true, true );
	Check( g_nEnds > 0, "a close of a terminated worker: the model reaches its end" );
	Check( ! g_bWrongEnd, "a close of a terminated worker: the closer empties the slot" );

	Run( true, true, false );
	Check( g_nEnds > 0, "a start asked during a close: the model reaches its end" );
	Check( ! g_bStartedInWindow, "a start asked during a close never starts a thread" );
	Check( ! g_bLost, "no started thread is ever lost from the slot" );
	Check( ! g_bWrongEnd, "the slot always ends empty" );

	Run( true, false, false );
	Check( g_bStartedInWindow, "a start from another thread: some order starts B during the close" );
	Check( ! g_bLost, "a start from another thread: B is never lost from the slot" );
	Check( ! g_bWrongEnd, "a start from another thread: the slot is empty whenever B did not start" );

	Run( true, false, true );
	Check( g_bStartedInWindow, "a start from another thread, worker terminated: B starts in some order" );
	Check( ! g_bLost, "a start from another thread, worker terminated: B is never lost" );
}

static void TestAroundTheClose()
{
	// Before the close, while the worker runs: nothing to start
	Model m = Start();
	StarterStep( m );
	Check( ! m.bBStarted && m.nSlot == kA, "a start asked while the worker runs keeps the worker" );

	// After the close has ended: a new thread starts and is recorded
	Model n = Start();
	n.nSlot = SlotRelease( n, kA );
	n.bAInMap = false;
	StarterStep( n );
	Check( n.bBStarted && n.nSlot == kB, "a start asked after the close starts and records it" );
}

int main()
{
	TestSlot();
	TestDecide();
	TestInterleavings();
	TestAroundTheClose();
	if ( g_nFailed )
	{
		std::printf( "thread slot: %d of %d checks failed\n", g_nFailed, g_nChecks );
		return 1;
	}
	std::printf( "thread slot: all %d checks passed\n", g_nChecks );
	return 0;
}
