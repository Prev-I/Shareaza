//
// test_g1_trace.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
// This file is part of SHAREAZA (shareaza.sourceforge.net)
//
// Shareaza is free software; you can redistribute it
// and/or modify it under the terms of the GNU General Public License
// as published by the Free Software Foundation; either version 2
// of the License, or (at your option) any later version.
//

#include "G1BenchFormat.h"
#include "G1BenchQueue.h"

#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

static int g_nFailed = 0;

static void Check( bool bCondition, const char* pszName )
{
	if ( ! bCondition )
	{
		std::printf( "FAIL: %s\n", pszName );
		++g_nFailed;
	}
}

static bool Same( const std::vector<uint8_t>& v, size_t nPos, const uint8_t* p, size_t n )
{
	return v.size() >= nPos + n && std::memcmp( &v[ nPos ], p, n ) == 0;
}

int main()
{
	{
		std::vector<uint8_t> v;
		G1Bench::AppendMagic( v );
		const uint8_t e[8] = { 0x47, 0x31, 0x42, 0x45, 0x4E, 0x43, 0x48, 0x01 };
		Check( v.size() == 8 && Same( v, 0, e, 8 ), "magic" );
	}

	uint8_t msg[23];
	for ( size_t i = 0; i < sizeof msg; ++i ) msg[i] = (uint8_t)( 0xA0 + i );

	{
		std::vector<uint8_t> v;
		const uint8_t a[4] = { 192, 0, 2, 10 };
		G1Bench::AppendMessage( v, 0x0102030405060708ULL, true, true, a, 4, 6346, msg, sizeof msg );
		const uint8_t t[8] = { 8, 7, 6, 5, 4, 3, 2, 1 };
		const uint8_t addr[16] = { 0xC0, 0x00, 0x02, 0x0A };
		const uint8_t port[2] = { 0x18, 0xCA };
		Check( v.size() == 8 + 1 + 19 + 23, "ipv4 size" );
		Check( Same( v, 0, t, 8 ), "ipv4 time" );
		Check( v.size() > 8 && v[8] == 0x00, "ipv4 kind" );
		Check( v.size() > 9 && v[9] == 0x15, "ipv4 flags" );
		Check( Same( v, 10, addr, 16 ), "ipv4 address" );
		Check( Same( v, 26, port, 2 ), "ipv4 port" );
		Check( Same( v, 28, msg, 23 ), "ipv4 message" );
	}

	{
		std::vector<uint8_t> v;
		const uint8_t a[16] = { 0x20, 0x01, 0x0d, 0xb8, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };
		G1Bench::AppendMessage( v, 1, false, false, a, 16, 6346, msg, sizeof msg );
		Check( v.size() == 8 + 1 + 19 + 23, "ipv6 size" );
		Check( v.size() > 8 && v[8] == 0x00, "ipv6 kind" );
		Check( v.size() > 9 && v[9] == 0x0A, "ipv6 flags" );
		Check( Same( v, 10, a, 16 ), "ipv6 address" );
	}

	{
		std::vector<uint8_t> v;
		G1Bench::AppendAnnotation( v, 2, "start\tShareaza\t2.7" );
		Check( v.size() == 8 + 1 + 2 + 18, "annotation size" );
		Check( v.size() > 10 && v[8] == 0x01 && v[9] == 18 && v[10] == 0, "annotation header" );
		Check( Same( v, 11, (const uint8_t*)"start\tShareaza\t2.7", 18 ), "annotation text" );
	}

	{
		std::string s;
		for ( int i = 0; i < 35000; ++i ) s += "\xC3\xA9";
		std::vector<uint8_t> v;
		G1Bench::AppendAnnotation( v, 3, s );
		size_t n = v.size() >= 11 ? (size_t)v[9] | ( (size_t)v[10] << 8 ) : 0;
		Check( n <= 65535 && n % 2 == 0 && n > 65000 && v.size() == 11 + n, "annotation cut" );
	}

	{
		G1Bench::Queue q( 100 );
		Check( q.Push( std::vector<uint8_t>( 60 ) ), "queue accepts 60" );
		Check( ! q.Push( std::vector<uint8_t>( 50 ) ), "queue refuses 50" );
		Check( q.DroppedRecords() == 1 && q.DroppedBytes() == 50, "queue drop counters" );
		std::vector<std::vector<uint8_t>> out;
		q.TakeAll( out );
		Check( out.size() == 1 && out[0].size() == 60, "queue take" );
		Check( q.Push( std::vector<uint8_t>( 50 ) ), "queue accepts after take" );
	}

	if ( g_nFailed == 0 )
		std::printf( "g1 trace: all tests passed\n" );
	return g_nFailed == 0 ? 0 : 1;
}
