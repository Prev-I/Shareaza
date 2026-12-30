//
// test_web_address.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// Interface under test: WebAddress. Rules, from issue #247:
//  1. A web address starts with http:// or https://, in any case.
//  2. A web cache at http:// and at https:// is one cache when the rest of the address is the same,
//     ignoring case. A port is a part of the address: none is assumed.
//  3. A blocked web address blocks the same address under the other scheme, and what continues it.
//     A blocked text with no scheme is not a matter for this rule.
//  4. Of the two in rule 2, the one listed first is enough when it serves every network asked for,
//     and only then.

#include "WebAddress.h"

#include <cstdio>

using namespace WebAddress;

static int g_nChecks = 0;
static int g_nFailed = 0;

static void Check(bool bCondition, const char* pszName)
{
	++g_nChecks;
	if ( ! bCondition )
	{
		++g_nFailed;
		std::printf( "FAIL %s\n", pszName );
	}
}

static void TestScheme()
{
	Check( IsWeb( "http://gwc.example.org/" ), "http" );
	Check( IsWeb( "https://gwc.example.org/" ), "https" );
	Check( IsWeb( "HTTPS://gwc.example.org/" ), "https in upper case" );
	Check( IsWeb( L"https://gwc.example.org/" ), "https in wide characters" );
	Check( ! IsWeb( "uhc:uhc.example.org:9999" ), "a UDP host cache" );
	Check( ! IsWeb( "ftp://gwc.example.org/" ), "ftp" );
	Check( ! IsWeb( "https:/gwc.example.org/" ), "one slash" );
	Check( ! IsWeb( "https" ), "a scheme cut short" );
	Check( ! IsWeb( "" ), "no text" );

	Check( IsSecure( "https://gwc.example.org/" ), "https is secure" );
	Check( IsSecure( "Https://gwc.example.org/" ), "https in mixed case is secure" );
	Check( ! IsSecure( "http://gwc.example.org/" ), "http is not secure" );
	Check( ! IsSecure( "uhc:uhc.example.org:9999" ), "a UDP host cache is not secure" );
}

static void TestTwin()
{
	Check( IsTwin( "http://gwc.example.org/a.php", "https://gwc.example.org/a.php" ), "http and https" );
	Check( IsTwin( "https://gwc.example.org/a.php", "http://gwc.example.org/a.php" ), "https and http" );
	Check( IsTwin( "http://GWC.example.org/a.php", "HTTPS://gwc.example.org/A.php" ), "in another case" );
	Check( IsTwin( L"http://gwc.example.org/", L"https://gwc.example.org/" ), "in wide characters" );
	Check( IsTwin( "http://gwc.example.org:8080/", "https://gwc.example.org:8080/" ), "with the same port" );
	Check( ! IsTwin( "http://gwc.example.org/", "http://gwc.example.org/" ), "the same scheme" );
	Check( ! IsTwin( "http://gwc.example.org/a.php", "https://gwc.example.org/b.php" ), "another path" );
	Check( ! IsTwin( "http://gwc.example.org/", "https://gwc.example.org/a.php" ), "a longer path" );
	Check( ! IsTwin( "http://gwc.example.org/a.php", "https://gwc.example.org/" ), "a shorter path" );
	Check( ! IsTwin( "http://gwc.example.org/", "https://gwc.example.org:443/" ), "a port in one" );
	Check( ! IsTwin( "http://a.example.org/", "https://b.example.org/" ), "another host" );
	Check( ! IsTwin( "gwc.example.org/", "https://gwc.example.org/" ), "one with no scheme" );
	Check( ! IsTwin( "uhc:a.example.org", "ukhl:a.example.org" ), "neither a web address" );
}

static void TestBlocked()
{
	Check( IsTwinBlocked( "https://gwc.example.org/a.php", "http://gwc.example.org/a.php" ), "http blocks https" );
	Check( IsTwinBlocked( "http://gwc.example.org/a.php", "https://gwc.example.org/a.php" ), "https blocks http" );
	Check( IsTwinBlocked( "https://gwc.example.org/a.php", "http://gwc.example.org/" ), "a blocked host blocks its paths" );
	Check( IsTwinBlocked( "HTTPS://GWC.example.org/", "http://gwc.EXAMPLE.org/" ), "a block in another case" );
	Check( IsTwinBlocked( L"https://gwc.example.org/", L"http://gwc.example.org/" ), "a block in wide characters" );
	Check( ! IsTwinBlocked( "https://a.gwc.example.org/", "http://gwc.example.org/" ), "a host that ends as the blocked one" );
	Check( ! IsTwinBlocked( "https://gwc.example.org/", "http://gwc.example.org/a.php" ), "a blocked path leaves the host" );
	Check( ! IsTwinBlocked( "https://gwc.example.org/", "gwc.example.org" ), "a blocked text with no scheme" );
	Check( ! IsTwinBlocked( "uhc:gwc.example.org:9999", "http://gwc.example.org" ), "an address that is not on the web" );
	Check( ! IsTwinBlocked( "https://gwc.example.org/", "http://" ), "a blocked scheme alone" );
}

static void TestCovers()
{
	Check( Covers( true, false, true, false ), "G1 listed, G1 asked" );
	Check( Covers( false, true, false, true ), "G2 listed, G2 asked" );
	Check( Covers( true, true, true, false ), "both listed, G1 asked" );
	Check( Covers( true, true, false, true ), "both listed, G2 asked" );
	Check( Covers( true, true, true, true ), "both listed, both asked" );
	Check( ! Covers( true, false, false, true ), "G1 listed, G2 asked" );
	Check( ! Covers( false, true, true, false ), "G2 listed, G1 asked" );
	Check( ! Covers( true, false, true, true ), "G1 listed, both asked" );
	Check( ! Covers( false, true, true, true ), "G2 listed, both asked" );
	Check( Covers( true, false, false, false ), "no network asked" );
}

int main()
{
	TestScheme();
	TestTwin();
	TestBlocked();
	TestCovers();

	std::printf( "%d checks, %d failed\n", g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
