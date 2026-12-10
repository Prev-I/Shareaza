//
// HashLibTest.cpp
//
// Copyright (c) Shareaza Development Team, 2026.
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

// Console test for HashLib.dll, the file hashing library: SHA1, MD4, MD5, the
// Tiger tree root (TTH) and ED2K. Every case in the table below is hashed
// under several chunk sizes, and each run must give the expected digest. The
// Win32 build of HashLib runs assembly (HASHLIB_USE_ASM) unless it is built
// with /p:HashLibUseAsm=false; the x64 build runs C++. The same table checks
// every variant.
//
// SHA1, MD4, MD5 and ED2K values come from gen_vectors.py; its output is the
// block between the GENERATED markers. TTH values are base32 (RFC 4648, no
// padding), the form THEX uses.
//
//   HashLibTest				run every case, print PASS / FAIL per run and a summary
//   HashLibTest --bench [MiB]	time each algorithm and the combined pass over MiB of
//							data (1 to 1024, default 256), one line per measurement
//
// Exits 0 if every run passes, 1 otherwise. --bench exits 0, or 1 if a digest
// differs between runs; 2 means a bad argument or not enough memory.

#ifndef HASHLIBTEST_ASM
#define HASHLIBTEST_ASM 0
#endif

#include <windows.h>

#include "../../HashLib/HashLib.h"

#include <algorithm>
#include <new>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

namespace
{

enum class Algo { SHA1, MD4, MD5, TTH, ED2K };

// Literal text, one byte repeated, or the pattern whose byte i is i % 251.
struct Input
{
	enum class Kind { Literal, Repeat, Pattern };

	Kind		kind;
	const char*	text;
	uint8		value;
	uint64		count;

	static Input Literal(const char* szText)
	{
		return Input{ Kind::Literal, szText, 0, strlen( szText ) };
	}
	static Input Repeat(uint8 nValue, uint64 nCount)
	{
		return Input{ Kind::Repeat, nullptr, nValue, nCount };
	}
	static Input Pattern(uint64 nCount)
	{
		return Input{ Kind::Pattern, nullptr, 0, nCount };
	}

	// Bytes [nOffset, nOffset + nLength) of the input.
	void Fill(uint8* pBuffer, uint64 nOffset, size_t nLength) const
	{
		for ( size_t i = 0 ; i < nLength ; ++i )
		{
			const uint64 n = nOffset + i;
			switch ( kind )
			{
			case Kind::Literal:	pBuffer[ i ] = (uint8)text[ n ]; break;
			case Kind::Repeat:	pBuffer[ i ] = value; break;
			case Kind::Pattern:	pBuffer[ i ] = (uint8)( n % 251 ); break;
			}
		}
	}
};

struct Case
{
	const char*	name;
	Algo		algo;
	Input		input;
	const char*	expected;	// lowercase hex; base32 for TTH
};

const uint64 kMiB = 1024 * 1024;
const uint32 kClientTigerHeight = 9;	// Settings.Library.TigerHeight
const uint32 kFullTigerHeight = 32;
const uint64 kTigerHeightCheckSize = 256 * 1024;

const Case kCases[] =
{
// BEGIN GENERATED (tests/hashlib/gen_vectors.py)
	{ "sha1-lit-0", Algo::SHA1, Input::Literal( "" ),
		"da39a3ee5e6b4b0d3255bfef95601890afd80709" },
	{ "sha1-lit-3", Algo::SHA1, Input::Literal( "abc" ),
		"a9993e364706816aba3e25717850c26c9cd0d89d" },
	{ "sha1-lit-56", Algo::SHA1, Input::Literal( "abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq" ),
		"84983e441c3bd26ebaae4aa1f95129e5e54670f1" },
	{ "sha1-rep-a-1000000", Algo::SHA1, Input::Repeat( 'a', 1000000 ),
		"34aa973cd4c4daa4f61eeb2bdbad27316534016f" },
	{ "sha1-pattern-55", Algo::SHA1, Input::Pattern( 55 ),
		"8ae2d46729cfe68ff927af5eec9c7d1b66d65ac2" },
	{ "sha1-pattern-56", Algo::SHA1, Input::Pattern( 56 ),
		"636e2ec698dac903498e648bd2f3af641d3c88cb" },
	{ "sha1-pattern-63", Algo::SHA1, Input::Pattern( 63 ),
		"6d942da0c4392b123528f2905c713a3ce28364bd" },
	{ "sha1-pattern-64", Algo::SHA1, Input::Pattern( 64 ),
		"c6138d514ffa2135bfce0ed0b8fac65669917ec7" },
	{ "sha1-pattern-65", Algo::SHA1, Input::Pattern( 65 ),
		"69bd728ad6e13cd76ff19751fde427b00e395746" },
	{ "sha1-pattern-1000", Algo::SHA1, Input::Pattern( 1000 ),
		"c9c960a0b925474fab83942cc27d504fc24ac37b" },
	{ "md5-lit-0", Algo::MD5, Input::Literal( "" ),
		"d41d8cd98f00b204e9800998ecf8427e" },
	{ "md5-lit-1", Algo::MD5, Input::Literal( "a" ),
		"0cc175b9c0f1b6a831c399e269772661" },
	{ "md5-lit-3", Algo::MD5, Input::Literal( "abc" ),
		"900150983cd24fb0d6963f7d28e17f72" },
	{ "md5-lit-14", Algo::MD5, Input::Literal( "message digest" ),
		"f96b697d7cb7938d525a2f31aaf161d0" },
	{ "md5-lit-26", Algo::MD5, Input::Literal( "abcdefghijklmnopqrstuvwxyz" ),
		"c3fcd3d76192e4007dfb496cca67e13b" },
	{ "md5-lit-62", Algo::MD5, Input::Literal( "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789" ),
		"d174ab98d277d9f5a5611c2c9f419d9f" },
	{ "md5-lit-80", Algo::MD5, Input::Literal( "12345678901234567890123456789012345678901234567890123456789012345678901234567890" ),
		"57edf4a22be3c955ac49da2e2107b67a" },
	{ "md5-pattern-55", Algo::MD5, Input::Pattern( 55 ),
		"6912ee65fff2d9f9ce2508cddf8bcda0" },
	{ "md5-pattern-56", Algo::MD5, Input::Pattern( 56 ),
		"51fdd1acda72405dfdfa03fcb85896d7" },
	{ "md5-pattern-63", Algo::MD5, Input::Pattern( 63 ),
		"48a6295221902e8e0938f773a7185e72" },
	{ "md5-pattern-64", Algo::MD5, Input::Pattern( 64 ),
		"b2d3f56bc197fd985d5965079b5e7148" },
	{ "md5-pattern-65", Algo::MD5, Input::Pattern( 65 ),
		"8bd7053801c768420faf816fadba971c" },
	{ "md5-pattern-1000", Algo::MD5, Input::Pattern( 1000 ),
		"a24f1e3ef66950e1327f210e3997ba2c" },
	{ "md4-lit-0", Algo::MD4, Input::Literal( "" ),
		"31d6cfe0d16ae931b73c59d7e0c089c0" },
	{ "md4-lit-1", Algo::MD4, Input::Literal( "a" ),
		"bde52cb31de33e46245e05fbdbd6fb24" },
	{ "md4-lit-3", Algo::MD4, Input::Literal( "abc" ),
		"a448017aaf21d8525fc10ae87aa6729d" },
	{ "md4-lit-14", Algo::MD4, Input::Literal( "message digest" ),
		"d9130a8164549fe818874806e1c7014b" },
	{ "md4-lit-26", Algo::MD4, Input::Literal( "abcdefghijklmnopqrstuvwxyz" ),
		"d79e1c308aa5bbcdeea8ed63df412da9" },
	{ "md4-lit-62", Algo::MD4, Input::Literal( "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789" ),
		"043f8582f241db351ce627e153e7f0e4" },
	{ "md4-lit-80", Algo::MD4, Input::Literal( "12345678901234567890123456789012345678901234567890123456789012345678901234567890" ),
		"e33b4ddc9c38f2199c3e7b164fcc0536" },
	{ "md4-pattern-55", Algo::MD4, Input::Pattern( 55 ),
		"cc8a7f2bd608e3eeecb7f121d13bea55" },
	{ "md4-pattern-56", Algo::MD4, Input::Pattern( 56 ),
		"b8e94b6408bbfa6ec9805bf21bc05cbd" },
	{ "md4-pattern-63", Algo::MD4, Input::Pattern( 63 ),
		"54ba4472fcd03e99cf28f90eed9f2ae0" },
	{ "md4-pattern-64", Algo::MD4, Input::Pattern( 64 ),
		"2de6578f0e7898fa17acd84b79685d3a" },
	{ "md4-pattern-65", Algo::MD4, Input::Pattern( 65 ),
		"3a4f2ca37eebdf6dc99a6155517b74fc" },
	{ "md4-pattern-1000", Algo::MD4, Input::Pattern( 1000 ),
		"9146d274cb46d791aefb861959aa5e98" },
	{ "ed2k-pattern-0", Algo::ED2K, Input::Pattern( 0 ),
		"31d6cfe0d16ae931b73c59d7e0c089c0" },
	{ "ed2k-pattern-1", Algo::ED2K, Input::Pattern( 1 ),
		"47c61a0fa8738ba77308a8a600f88e4b" },
	{ "ed2k-pattern-9727999", Algo::ED2K, Input::Pattern( 9727999 ),
		"8bc46f92ea3ad078998cc7baf97c31c3" },
	{ "ed2k-pattern-9728000", Algo::ED2K, Input::Pattern( 9728000 ),
		"22155255a2ed92712ccd01ad0eb9e8cb" },
	{ "ed2k-pattern-9728001", Algo::ED2K, Input::Pattern( 9728001 ),
		"07149b89efa248c03d7e2c5e734d2d88" },
	{ "ed2k-pattern-19456000", Algo::ED2K, Input::Pattern( 19456000 ),
		"b22937d7a5bb74050fb54037fe573649" },
// END GENERATED
	// TTH: the THEX draft's vectors.
	{ "tth-lit-0", Algo::TTH, Input::Literal( "" ),
		"LWPNACQDBZRYXW3VHJVCJ64QBZNGHOHHHZWCLNQ" },
	{ "tth-rep-00-1", Algo::TTH, Input::Repeat( 0x00, 1 ),
		"VK54ZIEEVTWNAUI5D5RDFIL37LX2IQNSTAXFKSA" },
	{ "tth-rep-A-1024", Algo::TTH, Input::Repeat( 'A', 1024 ),
		"L66Q4YVNAFWVS23X2HJIRA5ZJ7WXR3F26RSASFA" },
	{ "tth-rep-A-1025", Algo::TTH, Input::Repeat( 'A', 1025 ),
		"PZMRYHGY6LTBEH63ZWAHDORHSYTLO4LEFUIKHWY" },
	// TTH: pins HashLib's result; Win32 (assembly) and x64 (C++) builds must agree.
	{ "tth-pattern-2048", Algo::TTH, Input::Pattern( 2048 ),
		"GGBYIH5B3CLZHRIKZLCKVUM4XY2HM3IB75UWF2A" },
	{ "tth-pattern-3073", Algo::TTH, Input::Pattern( 3073 ),
		"7FBR3YEQGH4WKHDGQPUEE65JM5NXOVWHIG2HCYY" },
	{ "tth-pattern-262144", Algo::TTH, Input::Pattern( 262144 ),
		"X57J5VEYTAVQZE5WEPPTRKRXC65D2B76QZKJ7MI" },
	{ "tth-pattern-262145", Algo::TTH, Input::Pattern( 262145 ),
		"LKARE4PTZGZKNE5BJUYYUHG46BZVZYPEMIPITYQ" },
	{ "tth-pattern-1048576", Algo::TTH, Input::Pattern( 1048576 ),
		"BQX7BO35WMIIYYHB45BDI2JAL4IOVY3RXXZ23CQ" },
};

std::string ToHex(const uint8* pHash, size_t nLength)
{
	static const char kDigits[] = "0123456789abcdef";
	std::string s;
	for ( size_t i = 0 ; i < nLength ; ++i )
	{
		s += kDigits[ pHash[ i ] >> 4 ];
		s += kDigits[ pHash[ i ] & 15 ];
	}
	return s;
}

std::string ToBase32(const uint8* pHash, size_t nLength)
{
	static const char kDigits[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ234567";
	std::string s;
	uint32 nBuffer = 0;
	int nBits = 0;
	for ( size_t i = 0 ; i < nLength ; ++i )
	{
		nBuffer = ( nBuffer << 8 ) | pHash[ i ];
		nBits += 8;
		while ( nBits >= 5 )
		{
			s += kDigits[ ( nBuffer >> ( nBits - 5 ) ) & 31 ];
			nBits -= 5;
		}
	}
	if ( nBits > 0 )
		s += kDigits[ ( nBuffer << ( 5 - nBits ) ) & 31 ];
	return s;
}

// Calls fnAdd( pData, nLength ) over the input, nChunk bytes at a time. The
// bytes are made per chunk, so a large input needs no buffer of its own.
template<class Add>
void Feed(const Input& oInput, uint64 nChunk, Add fnAdd)
{
	// The data starts one byte into the buffer, at an odd address, as a caller's may.
	std::vector<uint8> oBuffer( (size_t)( nChunk < oInput.count ? nChunk : oInput.count ) + 1 );
	uint8* const pData = oBuffer.data() + 1;
	for ( uint64 nOffset = 0 ; nOffset < oInput.count ; )
	{
		const uint64 nRest = oInput.count - nOffset;
		const size_t nLength = (size_t)( nRest < nChunk ? nRest : nChunk );
		oInput.Fill( pData, nOffset, nLength );
		fnAdd( pData, (uint32)nLength );
		nOffset += nLength;
	}
}

template<class Hasher, size_t HashSize>
std::string DigestClassic(const Input& oInput, uint64 nChunk, uint32)
{
	Hasher oHash;
	oHash.Reset();
	Feed( oInput, nChunk, [&oHash](const uint8* pData, uint32 nLength) { oHash.Add( pData, nLength ); } );
	oHash.Finish();
	uint8 pHash[ HashSize ] = {};
	oHash.GetHash( pHash );
	return ToHex( pHash, HashSize );
}

std::string DigestTTH(const Input& oInput, uint64 nChunk, uint32 nHeight)
{
	CTigerTree oTree;
	oTree.BeginFile( nHeight, oInput.count );
	Feed( oInput, nChunk, [&oTree](const uint8* pData, uint32 nLength) { oTree.AddToFile( pData, nLength ); } );
	uint8 pHash[ 24 ] = {};
	if ( ! oTree.FinishFile() || ! oTree.GetRoot( pHash ) )
		return "(FinishFile or GetRoot failed)";
	return ToBase32( pHash, sizeof( pHash ) );
}

std::string DigestED2K(const Input& oInput, uint64 nChunk, uint32)
{
	CED2K oHash;
	oHash.BeginFile( oInput.count );
	Feed( oInput, nChunk, [&oHash](const uint8* pData, uint32 nLength) { oHash.AddToFile( pData, nLength ); } );
	if ( ! oHash.FinishFile() )
		return "(FinishFile failed)";
	uint8 pHash[ 16 ] = {};
	oHash.GetRoot( pHash );
	return ToHex( pHash, sizeof( pHash ) );
}

typedef std::string (*DigestFn)(const Input&, uint64, uint32);

// Indexed by Algo.
const DigestFn kDigest[] =
{
	DigestClassic<CSHA, 20>,
	DigestClassic<CMD4, 16>,
	DigestClassic<CMD5, 16>,
	DigestTTH,
	DigestED2K,
};

struct Chunking
{
	std::string	label;
	uint64		size;
};

// The sizes each case is fed in: the whole input, then smaller pieces. Inputs
// over 1 MiB get large pieces only, to keep the run short.
std::vector<Chunking> ChunkingsFor(Algo nAlgo, uint64 nLength)
{
	std::vector<Chunking> v;
	if ( nLength > kMiB )
	{
		v.push_back( Chunking{ "1MiB", kMiB } );
		v.push_back( Chunking{ "3MiB", 3 * kMiB } );
		return v;
	}
	v.push_back( Chunking{ "whole", nLength ? nLength : 1 } );
	v.push_back( Chunking{ "1024", 1024 } );
	v.push_back( Chunking{ "3072", 3072 } );
	if ( nAlgo != Algo::TTH )
	{
		if ( nLength <= 4096 )
			v.push_back( Chunking{ "1", 1 } );
		v.push_back( Chunking{ "7", 7 } );
		v.push_back( Chunking{ "64", 64 } );
		v.push_back( Chunking{ "1000", 1000 } );
	}
	return v;
}

int g_nPassed = 0;
int g_nFailed = 0;

void Report(const char* szName, const std::string& sLabel, const std::string& sExpected, const std::string& sGot)
{
	if ( sGot == sExpected )
	{
		++g_nPassed;
		printf( "PASS %s [%s]\n", szName, sLabel.c_str() );
	}
	else
	{
		++g_nFailed;
		printf( "FAIL %s [%s] expected %s got %s\n", szName, sLabel.c_str(), sExpected.c_str(), sGot.c_str() );
	}
	fflush( stdout );
}

void RunCase(const Case& oCase)
{
	const DigestFn fnDigest = kDigest[ (int)oCase.algo ];
	const uint32 nHeight = kClientTigerHeight;

	for ( const Chunking& oChunking : ChunkingsFor( oCase.algo, oCase.input.count ) )
		Report( oCase.name, oChunking.label, oCase.expected, fnDigest( oCase.input, oChunking.size, nHeight ) );

	// The root must not depend on how many levels the tree keeps.
	if ( oCase.algo == Algo::TTH && oCase.input.count > kTigerHeightCheckSize )
		Report( oCase.name, "height 32", oCase.expected,
			fnDigest( oCase.input, ChunkingsFor( oCase.algo, oCase.input.count ).front().size, kFullTigerHeight ) );
}

// Bench piece size.
const size_t kBenchChunk = 256 * 1024;
const int kBenchRuns = 7;
const uint32 kBenchDefaultMiB = 256;

int g_nBenchMismatches = 0;

double Seconds()
{
	LARGE_INTEGER nCount, nFrequency;
	QueryPerformanceCounter( &nCount );
	QueryPerformanceFrequency( &nFrequency );
	return (double)nCount.QuadPart / (double)nFrequency.QuadPart;
}

// Calls fnAdd( pData, nLength ) over the whole buffer, kBenchChunk bytes at a time.
template<class Add>
void FeedBench(const std::vector<uint8>& oData, Add fnAdd)
{
	for ( size_t nOffset = 0 ; nOffset < oData.size() ; nOffset += kBenchChunk )
	{
		const size_t nRest = oData.size() - nOffset;
		fnAdd( oData.data() + nOffset, (uint32)( nRest < kBenchChunk ? nRest : kBenchChunk ) );
	}
}

template<class Hasher, size_t HashSize>
uint8 BenchClassic(const std::vector<uint8>& oData)
{
	Hasher oHash;
	oHash.Reset();
	FeedBench( oData, [&oHash](const uint8* pData, uint32 nLength) { oHash.Add( pData, nLength ); } );
	oHash.Finish();
	uint8 pHash[ HashSize ] = {};
	oHash.GetHash( pHash );
	return pHash[ 0 ];
}

uint8 BenchTTH(const std::vector<uint8>& oData)
{
	CTigerTree oTree;
	oTree.BeginFile( kClientTigerHeight, oData.size() );
	FeedBench( oData, [&oTree](const uint8* pData, uint32 nLength) { oTree.AddToFile( pData, nLength ); } );
	uint8 pHash[ 24 ] = {};
	oTree.FinishFile();
	oTree.GetRoot( pHash );
	return pHash[ 0 ];
}

uint8 BenchED2K(const std::vector<uint8>& oData)
{
	CED2K oHash;
	oHash.BeginFile( oData.size() );
	FeedBench( oData, [&oHash](const uint8* pData, uint32 nLength) { oHash.AddToFile( pData, nLength ); } );
	oHash.FinishFile();
	uint8 pHash[ 16 ] = {};
	oHash.GetRoot( pHash );
	return pHash[ 0 ];
}

// SHA1, MD5, the Tiger tree and ED2K fed from one buffer.
uint8 BenchCombined(const std::vector<uint8>& oData)
{
	CSHA oSHA;
	CMD5 oMD5;
	CTigerTree oTree;
	CED2K oED2K;
	oSHA.Reset();
	oMD5.Reset();
	oTree.BeginFile( kClientTigerHeight, oData.size() );
	oED2K.BeginFile( oData.size() );
	FeedBench( oData, [&](const uint8* pData, uint32 nLength)
	{
		oSHA.Add( pData, nLength );
		oMD5.Add( pData, nLength );
		oTree.AddToFile( pData, nLength );
		oED2K.AddToFile( pData, nLength );
	} );
	oSHA.Finish();
	oMD5.Finish();
	oTree.FinishFile();
	oED2K.FinishFile();
	uint8 pSHA[ 20 ] = {}, pMD5[ 16 ] = {}, pTree[ 24 ] = {}, pED2K[ 16 ] = {};
	oSHA.GetHash( pSHA );
	oMD5.GetHash( pMD5 );
	oTree.GetRoot( pTree );
	oED2K.GetRoot( pED2K );
	return (uint8)( pSHA[ 0 ] ^ pMD5[ 0 ] ^ pTree[ 0 ] ^ pED2K[ 0 ] );
}

typedef uint8 (*BenchFn)(const std::vector<uint8>&);

// One warm-up run, then kBenchRuns timed runs; prints the median, min and max in MiB/s.
// Every timed run must give the warm-up's digest.
void Measure(const char* szName, BenchFn fnRun, const std::vector<uint8>& oData)
{
	const uint8 nReference = fnRun( oData );

	std::vector<double> oRates;
	for ( int i = 0 ; i < kBenchRuns ; ++i )
	{
		const double nStart = Seconds();
		const uint8 nDigest = fnRun( oData );
		const double nElapsed = Seconds() - nStart;
		if ( nDigest != nReference )
			++g_nBenchMismatches;
		oRates.push_back( (double)oData.size() / (double)kMiB / nElapsed );
	}
	std::sort( oRates.begin(), oRates.end() );
	printf( "%-10s median %8.1f MiB/s   min %8.1f   max %8.1f\n",
		szName, oRates[ oRates.size() / 2 ], oRates.front(), oRates.back() );
	fflush( stdout );
}

int RunBench(uint32 nMiB)
{
#ifdef _WIN64
	const char* szPlatform = "x64";
	const bool bAsm = false;	// x64 builds never use the assembly
#else
	const char* szPlatform = "Win32";
	const bool bAsm = HASHLIBTEST_ASM != 0;
#endif
	printf( "HashLibTest bench: platform %s, assembly %s, %u MiB, %d runs\n",
		szPlatform, bAsm ? "yes" : "no", nMiB, kBenchRuns );

	std::vector<uint8> oData;
	try
	{
		oData.resize( (size_t)nMiB * kMiB );
	}
	catch ( const std::bad_alloc& )
	{
		printf( "not enough memory for %u MiB\n", nMiB );
		return 2;
	}
	for ( size_t i = 0 ; i < oData.size() ; ++i )
		oData[ i ] = (uint8)( i % 251 );

	Measure( "SHA1", BenchClassic<CSHA, 20>, oData );
	Measure( "MD5", BenchClassic<CMD5, 16>, oData );
	Measure( "MD4", BenchClassic<CMD4, 16>, oData );
	Measure( "TigerTree", BenchTTH, oData );
	Measure( "ED2K", BenchED2K, oData );
	Measure( "Combined", BenchCombined, oData );

	if ( g_nBenchMismatches )
	{
		printf( "FAIL %d timed runs gave a different digest\n", g_nBenchMismatches );
		return 1;
	}
	return 0;
}

}

int main(int argc, char** argv)
{
	if ( argc > 1 && strcmp( argv[ 1 ], "--bench" ) == 0 )
	{
		long nMiB = (long)kBenchDefaultMiB;
		char* szEnd = NULL;
		if ( argc > 2 )
			nMiB = strtol( argv[ 2 ], &szEnd, 10 );
		if ( ( szEnd && ( szEnd == argv[ 2 ] || *szEnd ) ) || nMiB < 1 || nMiB > 1024 )
		{
			printf( "usage: HashLibTest [--bench [MiB, 1 to 1024]]\n" );
			return 2;
		}
		return RunBench( (uint32)nMiB );
	}

	for ( const Case& oCase : kCases )
		RunCase( oCase );

	printf( "%d passed, %d failed\n", g_nPassed, g_nFailed );
	return g_nFailed ? 1 : 0;
}
