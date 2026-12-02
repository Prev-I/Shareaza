//
// G1Trace.h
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

// CG1Trace writes every Gnutella 1 message the client sends or receives, and what
// it did with each query hit, to Data\G1Trace.bin in the bench format (G1BenchFormat.h).
// Present only in builds made with SHAREAZA_G1_TRACE, and on only while
// Settings.Gnutella1.Trace is set.
//
// The network threads only encode a record and push it into a bounded queue; a writer
// thread of its own does all the file I/O, so a slow or failing disk never blocks a
// thread that holds Network.m_pSection.

#pragma once

#ifdef SHAREAZA_G1_TRACE

#include "G1BenchQueue.h"

#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

class CG1Packet;
class CQueryHit;

class CG1Trace
{
public:
	CG1Trace();
	~CG1Trace();

	// Called from CPacket::SmartDump on any thread, possibly under Network.m_pSection.
	void OnPacket(CG1Packet* pPacket, const SOCKADDR_IN* pHost, BOOL bUDP, BOOL bOutgoing);
	void OnPacket(CG1Packet* pPacket, const SOCKADDR_IN6* pHost, BOOL bUDP, BOOL bOutgoing);

	// pszDisposition is shown, bogus, filtered or dropped.
	void OnHit(const CQueryHit* pHit, LPCSTR pszDisposition, LPCSTR pszReason);

	// Records "dropped" for each G1 hit in the chain that belongs to a local search.
	// For hits discarded before they reach a search window.
	void OnHitsDropped(const CQueryHit* pHits, LPCSTR pszReason);

	// Writes what is queued, closes the trace and joins the writer. Called once, at exit.
	void Shutdown();

private:
	CG1Trace(const CG1Trace&) = delete;
	CG1Trace& operator=(const CG1Trace&) = delete;

	void Record(CG1Packet* pPacket, const uint8_t* pAddr, size_t nAddrLen, uint16_t nPort, BOOL bUDP, BOOL bOutgoing);
	void Push(std::vector<uint8_t>&& oRecord);
	void StartWriter();
	void Run();

	G1Bench::Queue			m_oQueue;
	std::atomic<bool>		m_bWriterStarted;	// Fast path: OnPacket takes m_oStartMutex only until it is set
	std::atomic<bool>		m_bShutdown;		// Set once, under m_oStartMutex
	std::mutex				m_oStartMutex;		// Guards starting m_oThread against Shutdown
	std::thread				m_oThread;
	std::mutex				m_oWakeMutex;
	std::condition_variable	m_oWake;
	bool					m_bStop;			// Under m_oWakeMutex
};

extern CG1Trace G1Trace;

#endif // SHAREAZA_G1_TRACE
