//
// MD5.cpp
//
// Copyright (c) Shareaza Development Team, 2002-2008.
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

// other copyright notices: see end of file

#include "StdAfx.h"
#include "HashLib.h"


#ifdef HASHLIB_USE_ASM
extern "C" void __stdcall SHA1_Add_p5(CSHA::SHA1State*, const void* pData, std::size_t nLength);
#endif

const unsigned char hashPadding[ 64 ] = {
	0x80, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
	   0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};


CSHA::CSHA()
{
	Reset();
}

void CSHA::GetHash(__in_bcount(20) uchar* pHash) const
{
	std::transform( m_State.m_nState,
		m_State.m_nState + sizeof( m_State.m_nState ) / sizeof( m_State.m_nState[ 0 ] ),
		(uint32*)pHash, transformToBE< uint32 > );
}

void CSHA::Reset()
{
	m_State.m_nCount = 0;
	m_State.m_nState[ 0 ] = 0x67452301;
	m_State.m_nState[ 1 ] = 0xefcdab89;
	m_State.m_nState[ 2 ] = 0x98badcfe;
	m_State.m_nState[ 3 ] = 0x10325476;
	m_State.m_nState[ 4 ] = 0xc3d2e1f0;
}

void CSHA::Finish()
{
	// Save number of bits
	uint64 bits = transformToBE( m_State.m_nCount * 8 );
	// Pad out to 56 mod 64.
	uint32 index = static_cast< uint32 >( m_State.m_nCount % m_State.blockSize );
	Add( hashPadding, m_State.blockSize - sizeof( bits ) - index
		+ ( index < m_State.blockSize - sizeof( bits ) ? 0 : m_State.blockSize ) );
	Add( &bits, sizeof( bits ) );
}

#ifdef HASHLIB_USE_ASM

void CSHA::Add(const void* pData, std::size_t nLength)
{
	SHA1_Add_p5( &m_State, pData, nLength );
}

#else // HASHLIB_USE_ASM

namespace
{
	// Message schedule word t, kept in a rolling window of 16 words.
	template< uint32 t, bool load = ( t < 16 ) > struct Word
	{
		static __forceinline uint32 get(uint32* w, const uint32*)
		{
			return w[ t % 16 ] = rotateLeft( w[ ( t + 13 ) % 16 ] ^ w[ ( t + 8 ) % 16 ]
				^ w[ ( t + 2 ) % 16 ] ^ w[ t % 16 ], 1 );
		}
	};
	template< uint32 t > struct Word< t, true >
	{
		static __forceinline uint32 get(uint32* w, const uint32* data)
		{
			return w[ t ] = transformFromBE( data[ t ] );
		}
	};

	// ch transformation
	template< uint32 round >
	__forceinline void F(uint32* w, const uint32* data, uint32 a, uint32& b, uint32 c, uint32 d, uint32& e)
	{
		e += Word< round >::get( w, data ) + 0x5a827999;
		e += d ^ ( b & ( c ^ d ) );
		e += rotateLeft( a, 5 );
		b = rotateLeft( b, 30 );
	}
	// parity transformation
	template< uint32 round >
	__forceinline void G(uint32* w, const uint32* data, uint32 a, uint32& b, uint32 c, uint32 d, uint32& e)
	{
		e += Word< round + 20 >::get( w, data ) + 0x6ed9eba1;
		e += b ^ c ^ d;
		e += rotateLeft( a, 5 );
		b = rotateLeft( b, 30 );
	}
	// maj transformation
	template< uint32 round >
	__forceinline void H(uint32* w, const uint32* data, uint32 a, uint32& b, uint32 c, uint32 d, uint32& e)
	{
		e += Word< round + 40 >::get( w, data ) + 0x8f1bbcdc;
		e += ( b & c ) | ( d & ( b | c ) );
		e += rotateLeft( a, 5 );
		b = rotateLeft( b, 30 );
	}
	// parity transformation
	template< uint32 round >
	__forceinline void I(uint32* w, const uint32* data, uint32 a, uint32& b, uint32 c, uint32 d, uint32& e)
	{
		e += Word< round + 60 >::get( w, data ) + 0xca62c1d6;
		e += b ^ c ^ d;
		e += rotateLeft( a, 5 );
		b = rotateLeft( b, 30 );
	}

	// SHA1 compression function over nBlocks consecutive 64-byte blocks.
	void Compress(uint32* state, const uint32* data, std::size_t nBlocks)
	{
		uint32 a = state[ 0 ];
		uint32 b = state[ 1 ];
		uint32 c = state[ 2 ];
		uint32 d = state[ 3 ];
		uint32 e = state[ 4 ];

		for ( ; nBlocks; --nBlocks, data += 16 )
		{
			uint32 w[ 16 ] = {};

			F<  0 >( w, data, a, b, c, d, e );
			F<  1 >( w, data, e, a, b, c, d );
			F<  2 >( w, data, d, e, a, b, c );
			F<  3 >( w, data, c, d, e, a, b );
			F<  4 >( w, data, b, c, d, e, a );
			F<  5 >( w, data, a, b, c, d, e );
			F<  6 >( w, data, e, a, b, c, d );
			F<  7 >( w, data, d, e, a, b, c );
			F<  8 >( w, data, c, d, e, a, b );
			F<  9 >( w, data, b, c, d, e, a );
			F< 10 >( w, data, a, b, c, d, e );
			F< 11 >( w, data, e, a, b, c, d );
			F< 12 >( w, data, d, e, a, b, c );
			F< 13 >( w, data, c, d, e, a, b );
			F< 14 >( w, data, b, c, d, e, a );
			F< 15 >( w, data, a, b, c, d, e );
			F< 16 >( w, data, e, a, b, c, d );
			F< 17 >( w, data, d, e, a, b, c );
			F< 18 >( w, data, c, d, e, a, b );
			F< 19 >( w, data, b, c, d, e, a );

			G<  0 >( w, data, a, b, c, d, e );
			G<  1 >( w, data, e, a, b, c, d );
			G<  2 >( w, data, d, e, a, b, c );
			G<  3 >( w, data, c, d, e, a, b );
			G<  4 >( w, data, b, c, d, e, a );
			G<  5 >( w, data, a, b, c, d, e );
			G<  6 >( w, data, e, a, b, c, d );
			G<  7 >( w, data, d, e, a, b, c );
			G<  8 >( w, data, c, d, e, a, b );
			G<  9 >( w, data, b, c, d, e, a );
			G< 10 >( w, data, a, b, c, d, e );
			G< 11 >( w, data, e, a, b, c, d );
			G< 12 >( w, data, d, e, a, b, c );
			G< 13 >( w, data, c, d, e, a, b );
			G< 14 >( w, data, b, c, d, e, a );
			G< 15 >( w, data, a, b, c, d, e );
			G< 16 >( w, data, e, a, b, c, d );
			G< 17 >( w, data, d, e, a, b, c );
			G< 18 >( w, data, c, d, e, a, b );
			G< 19 >( w, data, b, c, d, e, a );

			H<  0 >( w, data, a, b, c, d, e );
			H<  1 >( w, data, e, a, b, c, d );
			H<  2 >( w, data, d, e, a, b, c );
			H<  3 >( w, data, c, d, e, a, b );
			H<  4 >( w, data, b, c, d, e, a );
			H<  5 >( w, data, a, b, c, d, e );
			H<  6 >( w, data, e, a, b, c, d );
			H<  7 >( w, data, d, e, a, b, c );
			H<  8 >( w, data, c, d, e, a, b );
			H<  9 >( w, data, b, c, d, e, a );
			H< 10 >( w, data, a, b, c, d, e );
			H< 11 >( w, data, e, a, b, c, d );
			H< 12 >( w, data, d, e, a, b, c );
			H< 13 >( w, data, c, d, e, a, b );
			H< 14 >( w, data, b, c, d, e, a );
			H< 15 >( w, data, a, b, c, d, e );
			H< 16 >( w, data, e, a, b, c, d );
			H< 17 >( w, data, d, e, a, b, c );
			H< 18 >( w, data, c, d, e, a, b );
			H< 19 >( w, data, b, c, d, e, a );

			I<  0 >( w, data, a, b, c, d, e );
			I<  1 >( w, data, e, a, b, c, d );
			I<  2 >( w, data, d, e, a, b, c );
			I<  3 >( w, data, c, d, e, a, b );
			I<  4 >( w, data, b, c, d, e, a );
			I<  5 >( w, data, a, b, c, d, e );
			I<  6 >( w, data, e, a, b, c, d );
			I<  7 >( w, data, d, e, a, b, c );
			I<  8 >( w, data, c, d, e, a, b );
			I<  9 >( w, data, b, c, d, e, a );
			I< 10 >( w, data, a, b, c, d, e );
			I< 11 >( w, data, e, a, b, c, d );
			I< 12 >( w, data, d, e, a, b, c );
			I< 13 >( w, data, c, d, e, a, b );
			I< 14 >( w, data, b, c, d, e, a );
			I< 15 >( w, data, a, b, c, d, e );
			I< 16 >( w, data, e, a, b, c, d );
			I< 17 >( w, data, d, e, a, b, c );
			I< 18 >( w, data, c, d, e, a, b );
			I< 19 >( w, data, b, c, d, e, a );

			a += state[ 0 ];
			b += state[ 1 ];
			c += state[ 2 ];
			d += state[ 3 ];
			e += state[ 4 ];
			state[ 0 ] = a;
			state[ 1 ] = b;
			state[ 2 ] = c;
			state[ 3 ] = d;
			state[ 4 ] = e;
		}
	}
} // namespace


void CSHA::Add(const void* pData, std::size_t nLength)
{
	// Update number of bytes
	const char* input = static_cast< const char* >( pData );
	{
		uint32 index = static_cast< uint32 >( m_State.m_nCount % m_State.blockSize );
		m_State.m_nCount += nLength;
		if ( index )
		{
			// buffer has some data already - lets fill it
			// before doing the rest of the transformation on the original data
			if ( index + nLength < m_State.blockSize )
			{
				std::memcpy( m_State.m_oBuffer + index, input, nLength );
				return;
			}
			std::memcpy( m_State.m_oBuffer + index, input, m_State.blockSize - index );
			nLength -= m_State.blockSize - index;
			input += m_State.blockSize - index;
			Compress( m_State.m_nState, reinterpret_cast< const uint32* >( m_State.m_oBuffer ), 1 );
		}
	}
	// Compress as many whole blocks as possible straight from the input
	Compress( m_State.m_nState, reinterpret_cast< const uint32* >( input ), nLength / m_State.blockSize );
	input += nLength - nLength % m_State.blockSize;
	nLength %= m_State.blockSize;
	// Buffer remaining input
	if ( nLength )
		std::memcpy( m_State.m_oBuffer, input, nLength );
}

#endif // HASHLIB_USE_ASM

// ---------------------------------------------------------------------------
// Copyright (c) 2002, Dr Brian Gladman <brg@gladman.me.uk>, Worcester, UK.
// All rights reserved.

// LICENSE TERMS

// The free distribution and use of this software in both source and binary 
// form is allowed (with or without changes) provided that:

//   1. distributions of this source code include the above copyright 
//      notice, this list of conditions and the following disclaimer;

//   2. distributions in binary form include the above copyright
//      notice, this list of conditions and the following disclaimer
//      in the documentation and/or other associated materials;

//   3. the copyright holder's name is not used to endorse products 
//      built using this software without specific written permission. 

// ALTERNATIVELY, provided that this notice is retained in full, this product
// may be distributed under the terms of the GNU General Public License (GPL),
// in which case the provisions of the GPL apply INSTEAD OF those given above.
//
// DISCLAIMER

// This software is provided 'as is' with no explicit or implied warranties
// in respect of its properties, including, but not limited to, correctness 
// and/or fitness for purpose.
// ---------------------------------------------------------------------------
// Issue Date: 30/11/2002

// This is a byte oriented version of SHA1 that operates on arrays of bytes
// stored in memory. It runs at 22 cycles per byte on a Pentium P4 processor
