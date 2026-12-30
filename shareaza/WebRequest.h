//
// WebRequest.h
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


// The web requests of the client, on WinINet, all opened with the same options.
//
// Header-only and free of MFC. Include it after windows.h and wininet.h.

#pragma once

#include <cctype>
#include <cstdlib>
#include <cwchar>
#include <string>

namespace WebRequest
{

struct Address
{
	std::wstring	strHost;
	std::wstring	strObject;		// The path and what follows it
	INTERNET_PORT	nPort;
	bool			bSecure;
	std::wstring	strLogin;		// The user name and the password, as Basic authentication sends them
};

// A part of an address in UTF-8, its %xx sequences decoded
inline std::string Decode(LPCWSTR pszPart, DWORD nPart)
{
	const int nLength = WideCharToMultiByte( CP_UTF8, 0, pszPart, (int)nPart, NULL, 0, NULL, NULL );
	std::string strPart( nLength > 0 ? nLength : 0, 0 );
	if ( nLength > 0 )
		WideCharToMultiByte( CP_UTF8, 0, pszPart, (int)nPart, &strPart[ 0 ], nLength, NULL, NULL );

	std::string strResult;
	for ( size_t i = 0 ; i < strPart.size() ; ++i )
	{
		if ( strPart[ i ] == '%' && i + 2 < strPart.size() &&
			isxdigit( (unsigned char)strPart[ i + 1 ] ) && isxdigit( (unsigned char)strPart[ i + 2 ] ) )
		{
			strResult += (char)strtoul( strPart.substr( i + 1, 2 ).c_str(), NULL, 16 );
			i += 2;
		}
		else
			strResult += strPart[ i ];
	}
	return strResult;
}

inline std::wstring Base64(const std::string& strData)
{
	static const wchar_t szDigits[] = L"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	std::wstring strResult;
	for ( size_t i = 0 ; i < strData.size() ; i += 3 )
	{
		unsigned int nBits = 0;
		for ( size_t j = 0 ; j < 3 ; ++j )
			nBits = nBits << 8 | ( i + j < strData.size() ? (unsigned char)strData[ i + j ] : 0 );
		for ( size_t j = 0 ; j < 4 ; ++j )
			strResult += i + j <= strData.size() ? szDigits[ nBits >> ( 18 - 6 * j ) & 63 ] : L'=';
	}
	return strResult;
}

// Splits an http:// or https:// address
inline bool Split(LPCWSTR pszURL, Address& oAddress)
{
	URL_COMPONENTSW oParts = {};
	oParts.dwStructSize = sizeof( oParts );
	// A length and no buffer: the parts are returned as pointers into the address
	oParts.dwHostNameLength = oParts.dwUrlPathLength = oParts.dwExtraInfoLength = 1;
	oParts.dwUserNameLength = oParts.dwPasswordLength = 1;

	if ( ! InternetCrackUrlW( pszURL, 0, 0, &oParts ) || ! oParts.lpszHostName || ! oParts.dwHostNameLength ||
		( oParts.nScheme != INTERNET_SCHEME_HTTP && oParts.nScheme != INTERNET_SCHEME_HTTPS ) )
		return false;

	oAddress.strHost.assign( oParts.lpszHostName, oParts.dwHostNameLength );
	oAddress.strObject.clear();
	if ( oParts.lpszUrlPath )
		oAddress.strObject.assign( oParts.lpszUrlPath, oParts.dwUrlPathLength );
	if ( oAddress.strObject.empty() )
		oAddress.strObject = L"/";
	if ( oParts.lpszExtraInfo )
		oAddress.strObject.append( oParts.lpszExtraInfo, oParts.dwExtraInfoLength );
	oAddress.nPort = oParts.nPort;
	oAddress.bSecure = oParts.nScheme == INTERNET_SCHEME_HTTPS;
	oAddress.strLogin.clear();
	if ( oParts.lpszUserName && oParts.lpszPassword )
		oAddress.strLogin = Base64( Decode( oParts.lpszUserName, oParts.dwUserNameLength ) + ':' +
			Decode( oParts.lpszPassword, oParts.dwPasswordLength ) );
	return true;
}

// Opens a GET request with those options, not sent yet
inline HINTERNET Create(HINTERNET hConnect, LPCWSTR pszObject, DWORD nFlags)
{
	HINTERNET hRequest = HttpOpenRequestW( hConnect, L"GET", pszObject, NULL, NULL, NULL, nFlags, 0 );
	if ( ! hRequest )
		return NULL;

	DWORD nSuppress = TRUE;
	if ( InternetSetOptionW( hRequest, INTERNET_OPTION_SUPPRESS_SERVER_AUTH, &nSuppress, sizeof( nSuppress ) ) )
		return hRequest;

	// The option is not known here: use the flag
	InternetCloseHandle( hRequest );
	return HttpOpenRequestW( hConnect, L"GET", pszObject, NULL, NULL, NULL, nFlags | INTERNET_FLAG_NO_AUTH, 0 );
}

// Creates and sends a GET request
inline HINTERNET Send(HINTERNET hConnect, const Address& oAddress, const std::wstring& strHeaders, DWORD nFlags)
{
	HINTERNET hRequest = Create( hConnect, oAddress.strObject.c_str(), nFlags | ( oAddress.bSecure ? INTERNET_FLAG_SECURE : 0 ) );
	if ( hRequest && ! HttpSendRequestW( hRequest, strHeaders.empty() ? NULL : strHeaders.c_str(), (DWORD)strHeaders.size(), NULL, 0 ) )
	{
		InternetCloseHandle( hRequest );
		hRequest = NULL;
	}
	return hRequest;
}

// Whether Basic authentication applies
inline bool NeedsBasic(HINTERNET hRequest)
{
	DWORD nStatus = 0, nSize = sizeof( nStatus );
	if ( ! HttpQueryInfoW( hRequest, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &nStatus, &nSize, NULL ) ||
		nStatus != HTTP_STATUS_DENIED )
		return false;

	for ( DWORD nIndex = 0 ; ; )
	{
		wchar_t szScheme[ 1024 ] = {};
		nSize = sizeof( szScheme );
		if ( ! HttpQueryInfoW( hRequest, HTTP_QUERY_WWW_AUTHENTICATE, szScheme, &nSize, &nIndex ) )
			return false;
		if ( _wcsnicmp( szScheme, L"Basic", 5 ) == 0 )
			return true;
	}
}

// Sends a GET request and returns its handle, or NULL. The caller closes it, and then hConnect if set.
inline HINTERNET Open(HINTERNET hInternet, LPCWSTR pszURL, LPCWSTR pszHeaders, DWORD nHeaders, DWORD nFlags, HINTERNET& hConnect)
{
	hConnect = NULL;

	Address oAddress;
	if ( ! Split( pszURL, oAddress ) )
		return NULL;

	hConnect = InternetConnectW( hInternet, oAddress.strHost.c_str(), oAddress.nPort, NULL, NULL, INTERNET_SERVICE_HTTP, 0, 0 );
	if ( ! hConnect )
		return NULL;

	const std::wstring strHeaders( pszHeaders ? pszHeaders : L"", pszHeaders ? nHeaders : 0 );
	HINTERNET hRequest = Send( hConnect, oAddress, strHeaders, nFlags );
	if ( hRequest && ! oAddress.strLogin.empty() && NeedsBasic( hRequest ) )
	{
		InternetCloseHandle( hRequest );
		hRequest = Send( hConnect, oAddress, strHeaders + L"Authorization: Basic " + oAddress.strLogin + L"\r\n", nFlags );
	}
	return hRequest;
}

} // namespace WebRequest
