//
// CacheAddress.h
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

// The form of a web cache address: http:// or https://, a host, and its port if there is one.
//
// Header-only and free of MFC, so it can be tested with any compiler.

#pragma once

#include "ReservedAddresses.h"
#include "WebAddress.h"

#include <cstddef>
#include <cstdint>

namespace CacheAddress
{

namespace Detail
{

template< class C >
inline bool IsDigit(C c)
{
	return c >= C( '0' ) && c <= C( '9' );
}

template< class C >
inline bool IsNameChar(C c)
{
	return IsDigit( c ) || ( c >= C( 'a' ) && c <= C( 'z' ) ) || ( c >= C( 'A' ) && c <= C( 'Z' ) ) ||
		c == C( '-' ) || c == C( '_' );
}

// Whether the host is this name, or ends with it after a dot
template< class C >
inline bool IsUnder(const C* pHost, size_t nHost, const char* pszName)
{
	const size_t nName = WebAddress::Detail::Length( pszName );
	return nHost >= nName && WebAddress::Detail::StartsWith( pHost + nHost - nName, nName, pszName, nName ) &&
		( nHost == nName || pHost[ nHost - nName - 1 ] == C( '.' ) );
}

// Four decimal numbers from 0 to 255, with no leading zero
template< class C >
inline bool ParseV4(const C* pHost, size_t nHost, uint32_t& nAddress)
{
	nAddress = 0;
	size_t i = 0;
	for ( int nPart = 0 ; nPart < 4 ; ++nPart )
	{
		if ( nPart && ( i >= nHost || pHost[ i++ ] != C( '.' ) ) )
			return false;
		const size_t nStart = i;
		uint32_t nValue = 0;
		for ( ; i < nHost && i - nStart < 3 && IsDigit( pHost[ i ] ) ; ++i )
			nValue = nValue * 10 + (uint32_t)( pHost[ i ] - C( '0' ) );
		if ( i == nStart || nValue > 255 || ( i - nStart > 1 && pHost[ nStart ] == C( '0' ) ) )
			return false;
		nAddress = ( nAddress << 8 ) | nValue;
	}
	return i == nHost;
}

} // namespace Detail

template< class C >
inline bool IsValid(const C* pszAddress)
{
	const size_t nAddress = WebAddress::Detail::Length( pszAddress );
	const size_t nScheme = WebAddress::Scheme( pszAddress, nAddress );
	if ( ! nScheme )
		return false;

	// The host: labels of letters, digits, '-' and '_', with single dots between them
	const C* const pHost = pszAddress + nScheme;
	size_t nHost = 0, nLastLabel = 0;
	for ( ; nHost < nAddress - nScheme ; ++nHost )
	{
		if ( pHost[ nHost ] == C( '.' ) )
		{
			if ( nHost == nLastLabel )
				return false;
			nLastLabel = nHost + 1;
		}
		else if ( ! Detail::IsNameChar( pHost[ nHost ] ) )
			break;
	}
	if ( nLastLabel == 0 || nHost == nLastLabel )
		return false;

	// The port, then the path or the end
	size_t nEnd = nScheme + nHost;
	if ( pszAddress[ nEnd ] == C( ':' ) )
	{
		const size_t nPort = ++nEnd;
		unsigned long nValue = 0;
		for ( ; Detail::IsDigit( pszAddress[ nEnd ] ) && nEnd - nPort < 5 ; ++nEnd )
			nValue = nValue * 10 + (unsigned long)( pszAddress[ nEnd ] - C( '0' ) );
		if ( nValue == 0 || nValue > 65535 )
			return false;
	}
	if ( pszAddress[ nEnd ] && pszAddress[ nEnd ] != C( '/' ) )
		return false;

	// A last label that starts with a digit is a number, never the end of a name
	if ( Detail::IsDigit( pHost[ nLastLabel ] ) )
	{
		uint32_t nIP = 0;
		if ( ! Detail::ParseV4( pHost, nHost, nIP ) )
			return false;
		return ! Reserved::IsLocalV4( nIP ) && ! Reserved::IsReservedV4( nIP );
	}

	// Special-use names: RFC 6761, RFC 6762, RFC 8375, ".internal"
	return ! Detail::IsUnder( pHost, nHost, "localhost" ) && ! Detail::IsUnder( pHost, nHost, "local" ) &&
		! Detail::IsUnder( pHost, nHost, "home.arpa" ) && ! Detail::IsUnder( pHost, nHost, "internal" );
}

} // namespace CacheAddress
