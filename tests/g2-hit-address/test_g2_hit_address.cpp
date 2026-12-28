//
// test_g2_hit_address.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

// Interface under test: G2HitAddress::Length and G2HitAddress::Port. Rules:
//  1. The node address of a query hit is an IPv4 address and a port, 6 bytes. A client without an
//     IPv6 address or without an IPv6 port sends that form.
//  2. A client with both adds the 18 bytes of IPv6 address and port: 24 bytes.
//  3. In a hit with both parts, the port belongs to the address used to reach the host: the
//     IPv4 one when there is one, otherwise the IPv6 one.

#include "G2HitAddress.h"

#include <cstdio>

using namespace G2HitAddress;

static int g_nChecks = 0;
static int g_nFailed = 0;
static int g_nCases = 0;
static const char* g_pszCase = "";

static void Case(const char* pszName)
{
	g_pszCase = pszName;
	++g_nCases;
}

static void Check(bool bCondition, const char* pszName)
{
	++g_nChecks;
	if ( ! bCondition )
	{
		++g_nFailed;
		std::printf( "FAIL [%s] %s\n", g_pszCase, pszName );
	}
}

int main()
{
	Case( "a client without IPv6 sends the 6-byte node address" );
	Check( Length( false, 0 ) == 6, "no address, no port" );
	Check( Length( false, 6346 ) == 6, "port without an address" );
	Check( Length( true, 0 ) == 6, "address without a port" );

	Case( "a client with IPv6 sends the 24-byte node address" );
	Check( Length( true, 6346 ) == 24, "address and port" );

	Case( "a hit with an IPv4 address keeps the IPv4 port" );
	Check( Port( true, 6346, 0 ) == 6346, "no IPv6 port" );
	Check( Port( true, 6346, 6347 ) == 6346, "another IPv6 port" );
	Check( Port( true, 0, 6347 ) == 0, "no IPv4 port: the IPv6 port does not replace it" );

	Case( "a hit without an IPv4 address keeps the IPv6 port" );
	Check( Port( false, 0, 6347 ) == 6347, "IPv6 only" );
	Check( Port( false, 6346, 6347 ) == 6347, "a port but no IPv4 address" );

	std::printf( "%d cases, %d checks, %d failed\n", g_nCases, g_nChecks, g_nFailed );
	return g_nFailed ? 1 : 0;
}
