//
// G1BenchQueue.h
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

// A bounded queue of encoded trace records, filled by the network threads
// and drained by the writer thread.
// Header-only and free of MFC, so tests/g1-trace/ can build it with any compiler.

#pragma once

#include <cstddef>
#include <cstdint>
#include <mutex>
#include <utility>
#include <vector>

namespace G1Bench
{

class Queue
{
public:
	explicit Queue(size_t nCapBytes)
		: m_nCapBytes( nCapBytes ), m_nBytes( 0 ), m_nDroppedRecords( 0 ), m_nDroppedBytes( 0 )
	{
	}

	// False, and the drop counted, when the bytes waiting would pass the cap.
	bool Push(std::vector<uint8_t>&& oRecord)
	{
		std::lock_guard<std::mutex> oLock( m_oMutex );
		const size_t nSize = oRecord.size();
		if ( nSize > m_nCapBytes || m_nBytes > m_nCapBytes - nSize )
		{
			++m_nDroppedRecords;
			m_nDroppedBytes += nSize;
			return false;
		}
		m_nBytes += nSize;
		m_oRecords.push_back( std::move( oRecord ) );
		return true;
	}

	// Moves every waiting record, in order, to the end of oOut.
	void TakeAll(std::vector<std::vector<uint8_t>>& oOut)
	{
		std::lock_guard<std::mutex> oLock( m_oMutex );
		for ( auto& oRecord : m_oRecords )
			oOut.push_back( std::move( oRecord ) );
		m_oRecords.clear();
		m_nBytes = 0;
	}

	uint64_t DroppedRecords() const
	{
		std::lock_guard<std::mutex> oLock( m_oMutex );
		return m_nDroppedRecords;
	}

	uint64_t DroppedBytes() const
	{
		std::lock_guard<std::mutex> oLock( m_oMutex );
		return m_nDroppedBytes;
	}

private:
	Queue(const Queue&) = delete;
	Queue& operator=(const Queue&) = delete;

	mutable std::mutex m_oMutex;
	const size_t m_nCapBytes;
	size_t m_nBytes;
	std::vector<std::vector<uint8_t>> m_oRecords;
	uint64_t m_nDroppedRecords;
	uint64_t m_nDroppedBytes;
};

} // namespace G1Bench
