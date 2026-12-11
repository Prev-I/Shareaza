//
// Buffer.h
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

#pragma once


// A buffer of memory that takes care of allocating and freeing itself
class CBuffer
{
public:
	CBuffer();
	~CBuffer();

	BYTE*		m_pBuffer;	// The block of allocated memory
	DWORD		m_nLength;	// The #bytes written into the block

private:
	DWORD		m_nBuffer;	// The size of the allocated block

	CBuffer(const CBuffer&);
	CBuffer& operator=(const CBuffer&);

// Operations
public:
	void	Add(const void* __restrict pData, const size_t nLength) throw();		// Add data to the end of the buffer
	bool	EnsureBuffer(const size_t nLength) throw();								// Tell the buffer to prepare to receive this number of additional bytes

	// Add ASCII text to the buffer
	void	Print(const LPCSTR pszText, const size_t nLength) { Add( (void*)pszText, nLength ); }
};
