//
// WebRequestTest.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2 of
// the License, or (at your option) any later version.
//

// Interface under test: WebRequest::Split. Rules, from RFC 9110 and RFC 3986:
//  1. The host is what the connection goes to, without the port and without the user information.
//  2. The port is 80 for http:// and 443 for https:// when the address gives none.
//  3. The object is the path and what follows it, not decoded; it is never empty and starts with '/'.
//  4. No other scheme is taken, nor an address without a host.
//  5. The login is the user name, ':' and the password, decoded and encoded as RFC 7617 says; without a
//     password there is none.

#include <windows.h>
#include <wininet.h>
#include "../../shareaza/WebRequest.h"

#include <cstdio>
#include <cwchar>

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Fail(LPCWSTR pszURL)
{
	++g_nFailed;
	std::printf( "FAIL %ls\n", pszURL );
}

static void CheckSplit(LPCWSTR pszURL, LPCWSTR pszHost, INTERNET_PORT nPort, bool bSecure, LPCWSTR pszObject)
{
	++g_nChecks;
	WebRequest::Address oAddress = {};
	if ( ! WebRequest::Split( pszURL, oAddress ) || oAddress.strHost != pszHost || oAddress.nPort != nPort ||
		oAddress.bSecure != bSecure || oAddress.strObject != pszObject )
		Fail( pszURL );
}

static void CheckRefused(LPCWSTR pszURL)
{
	++g_nChecks;
	WebRequest::Address oAddress = {};
	if ( WebRequest::Split( pszURL, oAddress ) )
		Fail( pszURL );
}

static void CheckLogin(LPCWSTR pszURL, LPCWSTR pszLogin)
{
	++g_nChecks;
	WebRequest::Address oAddress = {};
	if ( ! WebRequest::Split( pszURL, oAddress ) || oAddress.strLogin != pszLogin )
		Fail( pszURL );
}

int main()
{
	CheckSplit( L"http://example.org/", L"example.org", 80, false, L"/" );
	CheckSplit( L"https://example.org/", L"example.org", 443, true, L"/" );
	CheckSplit( L"http://example.org:8080/a/b.php", L"example.org", 8080, false, L"/a/b.php" );
	CheckSplit( L"https://example.org:8443/a", L"example.org", 8443, true, L"/a" );
	CheckSplit( L"http://example.org", L"example.org", 80, false, L"/" );
	CheckSplit( L"http://example.org?a=1", L"example.org", 80, false, L"/?a=1" );
	CheckSplit( L"http://example.org/a?x=%01%ff%20z&y=1", L"example.org", 80, false, L"/a?x=%01%ff%20z&y=1" );
	CheckSplit( L"http://name:word@example.org/a", L"example.org", 80, false, L"/a" );
	CheckSplit( L"http://192.0.2.1:8080/a", L"192.0.2.1", 8080, false, L"/a" );
	CheckSplit( L"http://[2001:db8::1]:8080/a", L"[2001:db8::1]", 8080, false, L"/a" );
	// The two logins of RFC 7617, sections 2 and 2.1
	CheckLogin( L"http://Aladdin:open%20sesame@example.org/", L"QWxhZGRpbjpvcGVuIHNlc2FtZQ==" );
	CheckLogin( L"http://test:123%C2%A3@example.org/", L"dGVzdDoxMjPCow==" );
	CheckLogin( L"http://test:123\x00A3@example.org/", L"dGVzdDoxMjPCow==" );
	CheckLogin( L"http://name:word@example.org/", L"bmFtZTp3b3Jk" );
	CheckLogin( L"http://n%61me:@example.org/", L"bmFtZTo=" );
	CheckLogin( L"http://name:100%@example.org/", L"bmFtZToxMDAl" );
	CheckLogin( L"http://name@example.org/", L"" );
	CheckLogin( L"http://example.org/", L"" );
	CheckRefused( L"ftp://example.org/" );
	CheckRefused( L"file:///c:/a.txt" );
	CheckRefused( L"example.org/" );
	CheckRefused( L"http://" );
	CheckRefused( L"" );

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
