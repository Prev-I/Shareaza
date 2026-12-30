//
// WebAddress.h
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

// Web addresses, http:// or https://, of discovery services. One web cache can be listed under either.
// Header-only and free of MFC, so tests/web-address/ can build it with any compiler.

#pragma once

#include <cstddef>

namespace WebAddress
{

namespace Detail
{

template< class C >
inline C Lower(C c)
{
	return ( c >= 'A' && c <= 'Z' ) ? static_cast< C >( c - 'A' + 'a' ) : c;
}

// Whether the text of nText characters starts with the other one, ignoring the case of A to Z
template< class C, class P >
inline bool StartsWith(const C* pText, size_t nText, const P* pStart, size_t nStart)
{
	if ( nText < nStart )
		return false;
	for ( size_t i = 0 ; i < nStart ; ++i )
	{
		if ( Lower( pText[ i ] ) != static_cast< C >( Lower( pStart[ i ] ) ) )
			return false;
	}
	return true;
}

template< class C >
inline size_t Length(const C* pszText)
{
	size_t nLength = 0;
	while ( pszText[ nLength ] ) ++nLength;
	return nLength;
}

} // namespace Detail

// The length of the http:// or https:// that the address starts with, or 0
template< class C >
inline size_t Scheme(const C* pAddress, size_t nAddress)
{
	if ( Detail::StartsWith( pAddress, nAddress, "http://", 7 ) )
		return 7;
	if ( Detail::StartsWith( pAddress, nAddress, "https://", 8 ) )
		return 8;
	return 0;
}

template< class C >
inline bool IsWeb(const C* pszAddress)
{
	return Scheme( pszAddress, Detail::Length( pszAddress ) ) != 0;
}

template< class C >
inline bool IsSecure(const C* pszAddress)
{
	return Scheme( pszAddress, Detail::Length( pszAddress ) ) == 8;
}

// Whether one address is http:// and the other https://, and the rest is the same
template< class C >
inline bool IsTwin(const C* pA, size_t nA, const C* pB, size_t nB)
{
	const size_t nSchemeA = Scheme( pA, nA ), nSchemeB = Scheme( pB, nB );
	return nSchemeA && nSchemeB && nSchemeA != nSchemeB && nA - nSchemeA == nB - nSchemeB &&
		Detail::StartsWith( pA + nSchemeA, nA - nSchemeA, pB + nSchemeB, nB - nSchemeB );
}

template< class C >
inline bool IsTwin(const C* pszA, const C* pszB)
{
	return IsTwin( pszA, Detail::Length( pszA ), pszB, Detail::Length( pszB ) );
}

// Whether a blocked web address blocks this one under the other scheme too: the address goes on
// after its scheme as the blocked one does
template< class C >
inline bool IsTwinBlocked(const C* pAddress, size_t nAddress, const C* pBlocked, size_t nBlocked)
{
	const size_t nScheme = Scheme( pAddress, nAddress ), nBlockedScheme = Scheme( pBlocked, nBlocked );
	return nScheme && nBlockedScheme && nScheme != nBlockedScheme && nBlocked > nBlockedScheme &&
		Detail::StartsWith( pAddress + nScheme, nAddress - nScheme, pBlocked + nBlockedScheme, nBlocked - nBlockedScheme );
}

template< class C >
inline bool IsTwinBlocked(const C* pszAddress, const C* pszBlocked)
{
	return IsTwinBlocked( pszAddress, Detail::Length( pszAddress ), pszBlocked, Detail::Length( pszBlocked ) );
}

// Whether a listed web cache serves each network asked for, so the same cache under the other
// scheme adds nothing. A cache asked for one network more is another service.
inline bool Covers(bool bListedG1, bool bListedG2, bool bG1, bool bG2)
{
	return ( bListedG1 || ! bG1 ) && ( bListedG2 || ! bG2 );
}

} // namespace WebAddress
