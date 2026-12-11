//
// Buffer.cpp
//
// Copyright (c) Shareaza Development Team, 2002-2014.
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

// CBuffer holds some memory, and takes care of allocating and freeing it itself
// http://shareazasecurity.be/wiki/index.php?title=Developers.Code.CBuffer

#include "StdAfx.h"
#include "Buffer.h"

#ifdef _DEBUG
#undef THIS_FILE
static char THIS_FILE[]=__FILE__;
#define new DEBUG_NEW
#endif

#define BLOCK_SIZE  1024       // Change the allocated size of the buffer in 1 KB sized blocks
#define BLOCK_MASK  0xFFFFFC00 // Aids in rounding to the next biggest KB of size

///////////////////////////////////////////////////////////////////////////////
// CBuffer construction

CBuffer::CBuffer() :
	m_pBuffer	( NULL )	// No memory block has been allocated for this object yet
,	m_nBuffer	( 0 )		// The size of the memory block is 0
,	m_nLength	( 0 )		// No bytes have been written here yet
{
}

CBuffer::~CBuffer()
{
	// If the member variable points to some memory, free it
	if ( m_pBuffer ) free( m_pBuffer );
}

///////////////////////////////////////////////////////////////////////////////
// CBuffer add

// Add data to the buffer
void CBuffer::Add(const void* __restrict pData, const size_t nLength) throw()
{
	// If the text is blank, don't do anything
	if ( pData == NULL ) return;

	if ( ! EnsureBuffer( nLength ) ) return;

	// Copy the given memory into the end of the memory block
	CopyMemory( m_pBuffer + m_nLength, pData, nLength );

	// Add the length of the new memory to the total length in the buffer
	m_nLength += static_cast< DWORD >( nLength );
}

// Takes a number of new bytes we're about to add to this buffer
// Makes sure the buffer will be big enough to hold them, allocating more memory if necessary
bool CBuffer::EnsureBuffer(const size_t nLength) throw()
{
	// Limit buffer size to a signed int. This is the most that can be sent/received from a socket in one call.
	if ( nLength > 0xffffffff - m_nBuffer ) return false;

	// If the size of the buffer minus the size filled is bigger than or big enough for the given length, do nothing
	if ( m_nBuffer - m_nLength >= nLength )
	{
		// There is enough room to write nLength bytes without allocating anything

		// If the buffer is larger than 512 KB, but what it needs to hold is less than 256 KB
		if ( m_nBuffer > 0x80000 && m_nLength + nLength < 0x40000 )
		{
			// Reallocate it to make it half as big
			const DWORD nBuffer = 0x40000;
			BYTE* pBuffer = (BYTE*)realloc( m_pBuffer, nBuffer ); // This may move the block, returning a different pointer
			if ( ! pBuffer )
				// Out of memory - original block is left unchanged. It's ok.
				return true;
			m_nBuffer = nBuffer;
			m_pBuffer = pBuffer;
		}
		return true;
	}

	// Make m_nBuffer the size of what's written plus what's requested
	DWORD nBuffer = m_nLength + static_cast< DWORD >( nLength );

	// Round that up to the nearest multiple of 1024, or 1 KB
	nBuffer = ( nBuffer + BLOCK_SIZE - 1 ) & BLOCK_MASK;

	// Reallocate the memory block to this size
	BYTE* pBuffer = (BYTE*)realloc( m_pBuffer, nBuffer ); // May return a different pointer
	if ( ! pBuffer ) 
		// Out of memory - original block is left unchanged. Error.
		return false;
	m_nBuffer = nBuffer;
	m_pBuffer = pBuffer;
	return true;
}
