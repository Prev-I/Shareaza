//
// G1Trace.cpp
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

#include "StdAfx.h"

// Without SHAREAZA_G1_TRACE this file compiles to nothing.
#ifdef SHAREAZA_G1_TRACE

#include "Shareaza.h"
#include "Settings.h"
#include "Buffer.h"
#include "G1Packet.h"
#include "QueryHit.h"
#include "SearchManager.h"
#include "G1Trace.h"
#include "G1BenchFormat.h"

#include <chrono>
#include <exception>
#include <string>
#include <utility>
#include <vector>

#ifdef _DEBUG
#undef THIS_FILE
static char THIS_FILE[]=__FILE__;
#define new DEBUG_NEW
#endif

CG1Trace G1Trace;

namespace
{

// Bytes of records waiting for the writer before new ones are dropped.
const size_t kQueueCapBytes = 8 * 1024 * 1024;

// How often the writer wakes.
const DWORD kWakeMs = 250;

uint64_t UnixTimeMs()
{
	FILETIME ft;
	GetSystemTimeAsFileTime( &ft );
	ULARGE_INTEGER nTime;
	nTime.LowPart = ft.dwLowDateTime;
	nTime.HighPart = ft.dwHighDateTime;
	// FILETIME counts 100 ns intervals from 1601-01-01.
	return ( nTime.QuadPart - 116444736000000000ull ) / 10000;
}

// One annotation field: UTF-8, with tabs and line breaks turned into spaces.
std::string Field(const CString& sText)
{
	const CStringA sUtf8 = UTF8Encode( sText );
	std::string sField( (LPCSTR)sUtf8, (size_t)sUtf8.GetLength() );
	for ( auto& c : sField )
	{
		if ( c == '\t' || c == '\r' || c == '\n' )
			c = ' ';
	}
	return sField;
}

std::string Field(LPCSTR pszText)
{
	std::string sField( pszText ? pszText : "" );
	for ( auto& c : sField )
	{
		if ( c == '\t' || c == '\r' || c == '\n' )
			c = ' ';
	}
	return sField;
}

typedef std::vector< std::vector< uint8_t > > CRecordList;

// The time stamp of an encoded record: its first 8 bytes, little-endian.
uint64_t RecordTime(const std::vector< uint8_t >& oRecord)
{
	uint64_t nTime = 0;
	for ( size_t i = 0; i < 8 && i < oRecord.size(); ++i )
		nTime |= uint64_t( oRecord[ i ] ) << ( 8 * i );
	return nTime;
}

// Everything the writer thread owns. Only CG1Trace::Run touches it.
class CTraceWriter
{
public:
	explicit CTraceWriter(G1Bench::Queue& oQueue)
		: m_oQueue( oQueue )
		, m_bSession( false )
		, m_bFailed( false )
		, m_hFile( INVALID_HANDLE_VALUE )
		, m_nSize( 0 )
		, m_nBaseRecords( 0 )
		, m_nBaseBytes( 0 )
		, m_nLostRecords( 0 )
		, m_nLostBytes( 0 )
	{
	}

	~CTraceWriter()
	{
		CloseFile();
	}

	// One wake. bOn is Settings.Gnutella1.Trace; bFinal is set at shutdown.
	void Step(bool bOn, bool bFinal)
	{
		CRecordList oRecords;
		m_oQueue.TakeAll( oRecords );

		// Records [0, nWritten) are in the file. An exception (out of memory)
		// fails the trace like a write error, so the handle is closed and the
		// records taken but not written are counted.
		size_t nWritten = 0;
		try
		{
			Write( oRecords, bOn, bFinal, nWritten );
		}
		catch ( CException* pException )
		{
			pException->Delete();
			Fail( oRecords, nWritten, ERROR_NOT_ENOUGH_MEMORY );
		}
		catch ( const std::exception& )
		{
			Fail( oRecords, nWritten, ERROR_NOT_ENOUGH_MEMORY );
		}

		// At shutdown no stop line follows a failed trace, so what it lost, and
		// anything else not yet reported, goes to the log here.
		if ( bFinal )
			LogUnwritten( m_oQueue.DroppedRecords() + m_nLostRecords - m_nBaseRecords,
				m_oQueue.DroppedBytes() + m_nLostBytes - m_nBaseBytes );
	}

private:
	CTraceWriter(const CTraceWriter&) = delete;
	CTraceWriter& operator=(const CTraceWriter&) = delete;

	void Write(const CRecordList& oRecords, bool bOn, bool bFinal, size_t& nWritten)
	{
		if ( m_bFailed )
		{
			// Stopped after an error: discard, until the setting is turned off.
			Lose( oRecords, 0 );
			nWritten = oRecords.size();	// Counted: not to be counted again
			if ( ! bOn )
				m_bFailed = false;
			return;
		}

		// The trace closes when the setting goes off and at shutdown.
		const bool bClose = ! bOn || bFinal;
		if ( oRecords.empty() && ! ( m_bSession && bClose ) )
			return;

		if ( ! m_bSession )
		{
			m_sPath = Settings.General.UserPath + _T("\\Data\\G1Trace.bin");
			m_sOldPath = Settings.General.UserPath + _T("\\Data\\G1Trace.old.bin");
		}

		if ( ! OpenFile() )
		{
			Fail( oRecords, 0, GetLastError() );
			return;
		}

		// A start line carries the time of the record after it at the latest, so
		// time stamps do not go back after it.
		const uint64_t nNow = UnixTimeMs();
		std::vector< uint8_t > oOut;
		if ( m_nSize == 0 || ! m_bSession )	// A new trace, or a file that is new or was removed
			AppendStart( oOut, oRecords.empty() ? nNow : (std::min)( nNow, RecordTime( oRecords.front() ) ) );
		m_bSession = true;

		// Rotation happens between whole records only, so no record is split
		// between the two files, and only once the file holds a record, so a
		// record larger than the limit cannot rotate an empty trace away.
		bool bHasRecord = ( m_nSize > 0 );
		for ( size_t i = 0; i < oRecords.size(); ++i )
		{
			const std::vector< uint8_t >& oRecord = oRecords[ i ];
			const uint64_t nMax = Settings.Gnutella1.TraceMaxSize;
			if ( bHasRecord && m_nSize + oOut.size() + oRecord.size() > nMax )
			{
				if ( ! Flush( oOut ) )
				{
					Fail( oRecords, nWritten, GetLastError() );
					return;
				}
				nWritten = i;
				if ( ! Rotate() )
				{
					Fail( oRecords, nWritten, GetLastError() );
					return;
				}
				AppendStart( oOut, (std::min)( nNow, RecordTime( oRecord ) ) );
			}
			oOut.insert( oOut.end(), oRecord.begin(), oRecord.end() );
			bHasRecord = true;
		}

		// The stop line reports every drop and discard since the last stop line
		// that reached the file, so what a failed trace lost is reported by the
		// next one.
		const uint64_t nDroppedRecords = m_oQueue.DroppedRecords() + m_nLostRecords;
		const uint64_t nDroppedBytes = m_oQueue.DroppedBytes() + m_nLostBytes;
		if ( bClose )
		{
			G1Bench::AppendAnnotation( oOut, nNow,
				"stop\t" + std::to_string( nDroppedRecords - m_nBaseRecords )
				+ "\t" + std::to_string( nDroppedBytes - m_nBaseBytes ) );
		}

		if ( ! Flush( oOut ) )
		{
			Fail( oRecords, nWritten, GetLastError() );
			return;
		}
		nWritten = oRecords.size();

		if ( bClose )
		{
			// The stop line is in the file; the log says the same.
			LogUnwritten( nDroppedRecords - m_nBaseRecords, nDroppedBytes - m_nBaseBytes );
			m_nBaseRecords = nDroppedRecords;
			m_nBaseBytes = nDroppedBytes;
		}

		CloseFile();
		if ( bClose )
			m_bSession = false;
	}

	// The magic if the file is empty, then the start line.
	void AppendStart(std::vector< uint8_t >& oOut, uint64_t nTimeMs) const
	{
		if ( m_nSize == 0 && oOut.empty() )
			G1Bench::AppendMagic( oOut );
		G1Bench::AppendAnnotation( oOut, nTimeMs,
			"start\tShareaza\t" + Field( theApp.m_sVersion ) );
	}

	// Opened for each wake and closed after it, so the file is never held
	// between wakes and a reader can open it.
	bool OpenFile()
	{
		m_hFile = CreateFile( m_sPath, GENERIC_WRITE, FILE_SHARE_READ, NULL,
			OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL );
		if ( m_hFile == INVALID_HANDLE_VALUE )
			return false;

		LARGE_INTEGER nSize = {};
		LARGE_INTEGER nZero = {};
		if ( ! GetFileSizeEx( m_hFile, &nSize ) ||
			 ! SetFilePointerEx( m_hFile, nZero, NULL, FILE_END ) )
		{
			const DWORD nError = GetLastError();
			CloseFile();
			SetLastError( nError );
			return false;
		}
		m_nSize = (uint64_t)nSize.QuadPart;
		return true;
	}

	void CloseFile()
	{
		if ( m_hFile != INVALID_HANDLE_VALUE )
		{
			CloseHandle( m_hFile );
			m_hFile = INVALID_HANDLE_VALUE;
		}
	}

	// Writes oOut whole and empties it. On a short write, cuts the file back
	// to where it was, so no record is left half written.
	bool Flush(std::vector< uint8_t >& oOut)
	{
		size_t nDone = 0;
		while ( nDone < oOut.size() )
		{
			const DWORD nChunk = (DWORD)( (std::min)( oOut.size() - nDone, (size_t)( 1024 * 1024 ) ) );
			DWORD nWrote = 0;
			const BOOL bWrote = WriteFile( m_hFile, &oOut[ nDone ], nChunk, &nWrote, NULL );
			if ( ! bWrote || nWrote != nChunk )
			{
				const DWORD nError = bWrote ? (DWORD)ERROR_WRITE_FAULT : GetLastError();
				LARGE_INTEGER nPos;
				nPos.QuadPart = (LONGLONG)m_nSize;
				if ( SetFilePointerEx( m_hFile, nPos, NULL, FILE_BEGIN ) )
					SetEndOfFile( m_hFile );
				SetLastError( nError );
				return false;
			}
			nDone += nWrote;
		}
		m_nSize += oOut.size();
		oOut.clear();
		return true;
	}

	// Moves the full trace to G1Trace.old.bin and opens a new, empty one.
	bool Rotate()
	{
		CloseFile();
		if ( ! MoveFileEx( m_sPath, m_sOldPath, MOVEFILE_REPLACE_EXISTING ) )
			return false;
		return OpenFile();
	}

	// Tells the log that a measurement is incomplete. Nothing if nothing is lost.
	void LogUnwritten(uint64_t nRecords, uint64_t nBytes) const
	{
		if ( nRecords == 0 && nBytes == 0 )
			return;
		theApp.Message( MSG_ERROR,
			_T("G1 trace: %I64u records (%I64u bytes) were not written"),
			(unsigned __int64)nRecords, (unsigned __int64)nBytes );
	}

	// Counts records [nFrom, end) as lost.
	void Lose(const CRecordList& oRecords, size_t nFrom)
	{
		for ( size_t i = nFrom; i < oRecords.size(); ++i )
		{
			++m_nLostRecords;
			m_nLostBytes += oRecords[ i ].size();
		}
	}

	// One error message, then nothing more until the setting is turned off and on.
	void Fail(const CRecordList& oRecords, size_t nFrom, DWORD nError)
	{
		CloseFile();
		Lose( oRecords, nFrom );
		m_bFailed = true;
		m_bSession = false;
		theApp.Message( MSG_ERROR,
			_T("G1 trace: cannot write %s (error %lu). Tracing has stopped; to resume, turn Gnutella1.Trace off, wait a second, and turn it on again."),
			(LPCTSTR)m_sPath, nError );
	}

	G1Bench::Queue&	m_oQueue;
	bool			m_bSession;		// A start line is written and its stop is not
	bool			m_bFailed;		// Stopped after an error
	HANDLE			m_hFile;
	uint64_t		m_nSize;		// Size of the open file
	CString			m_sPath;
	CString			m_sOldPath;
	uint64_t		m_nBaseRecords;	// Drops and discards reported by the last stop line written
	uint64_t		m_nBaseBytes;
	uint64_t		m_nLostRecords;	// Records discarded after an error
	uint64_t		m_nLostBytes;
};

} // namespace

//////////////////////////////////////////////////////////////////////
// CG1Trace construction

CG1Trace::CG1Trace()
	: m_oQueue( kQueueCapBytes )
	, m_bWriterStarted( false )
	, m_bShutdown( false )
	, m_bStop( false )
{
}

CG1Trace::~CG1Trace()
{
	// A joinable std::thread must not be destroyed. ExitInstance has normally
	// called Shutdown already, which makes this a no-op.
	Shutdown();
}

//////////////////////////////////////////////////////////////////////
// CG1Trace records, on the network threads

void CG1Trace::OnPacket(CG1Packet* pPacket, const SOCKADDR_IN* pHost, BOOL bUDP, BOOL bOutgoing)
{
	if ( ! Settings.Gnutella1.Trace || m_bShutdown.load() || ! pPacket || ! pHost )
		return;

	Record( pPacket, reinterpret_cast< const uint8_t* >( &pHost->sin_addr ), 4,
		ntohs( pHost->sin_port ), bUDP, bOutgoing );
}

void CG1Trace::OnPacket(CG1Packet* pPacket, const SOCKADDR_IN6* pHost, BOOL bUDP, BOOL bOutgoing)
{
	if ( ! Settings.Gnutella1.Trace || m_bShutdown.load() || ! pPacket || ! pHost )
		return;

	Record( pPacket, reinterpret_cast< const uint8_t* >( &pHost->sin6_addr ), 16,
		ntohs( pHost->sin6_port ), bUDP, bOutgoing );
}

void CG1Trace::Record(CG1Packet* pPacket, const uint8_t* pAddr, size_t nAddrLen, uint16_t nPort, BOOL bUDP, BOOL bOutgoing)
{
	try
	{
		CBuffer oBuffer;
		pPacket->ToBuffer( &oBuffer );
		if ( oBuffer.m_nLength == 0 )
			return;

		std::vector< uint8_t > oRecord;
		G1Bench::AppendMessage( oRecord, UnixTimeMs(), bUDP != FALSE, bOutgoing != FALSE,
			pAddr, nAddrLen, nPort, oBuffer.m_pBuffer, oBuffer.m_nLength );
		Push( std::move( oRecord ) );
	}
	catch ( CException* pException )
	{
		// Out of memory: the trace loses this record, the network carries on.
		pException->Delete();
	}
	catch ( const std::exception& )
	{
	}
}

void CG1Trace::OnHit(const CQueryHit* pHit, LPCSTR pszDisposition, LPCSTR pszReason)
{
	if ( ! Settings.Gnutella1.Trace || m_bShutdown.load() || ! pHit )
		return;

	try
	{
		CString sMuid = pHit->m_oSearchID.toString< Hashes::base16Encoding >();
		if ( sMuid.IsEmpty() )
			sMuid = _T("00000000000000000000000000000000");
		sMuid.MakeLower();

		CString sHost;
		// From public members only (CQueryHit::GetIPForURL is protected); IPv6 as [addr].
		const CString sAddress = pHit->IsIPv6Hit()
			? IPv6ToString( &pHit->m_pAddressIPv6, true )
			: CString( inet_ntoa( pHit->m_pAddress ) );
		sHost.Format( _T("%s:%u"), (LPCTSTR)sAddress, (unsigned)pHit->m_nPort );

		CString sSHA1 = pHit->m_oSHA1.toString();
		if ( sSHA1.IsEmpty() )
			sSHA1 = _T("-");

		const std::string sLine = "hit\t" + Field( sMuid ) + "\t" + Field( sHost ) + "\t" + Field( sSHA1 )
			+ "\t" + Field( pszDisposition ) + "\t" + Field( pszReason ) + "\t" + Field( pHit->m_sName );

		std::vector< uint8_t > oRecord;
		G1Bench::AppendAnnotation( oRecord, UnixTimeMs(), sLine );
		Push( std::move( oRecord ) );
	}
	catch ( CException* pException )
	{
		pException->Delete();
	}
	catch ( const std::exception& )
	{
	}
}

void CG1Trace::OnHitsDropped(const CQueryHit* pHits, LPCSTR pszReason)
{
	if ( ! Settings.Gnutella1.Trace || m_bShutdown.load() || ! pHits )
		return;

	// All hits of a chain answer the same query, so the search manager is asked once.
	if ( pHits->m_nProtocol != PROTOCOL_G1 || ! SearchManager.IsLocalSearch( pHits->m_oSearchID ) )
		return;

	for ( const CQueryHit* pHit = pHits ; pHit ; pHit = pHit->m_pNext )
		OnHit( pHit, "dropped", pszReason );
}

void CG1Trace::Push(std::vector< uint8_t >&& oRecord)
{
	m_oQueue.Push( std::move( oRecord ) );
	if ( ! m_bWriterStarted.load( std::memory_order_acquire ) )
		StartWriter();
}

//////////////////////////////////////////////////////////////////////
// CG1Trace writer thread

void CG1Trace::StartWriter()
{
	// Taken once per run, by the first record; holds no I/O.
	std::lock_guard< std::mutex > oLock( m_oStartMutex );
	if ( m_bShutdown.load() || m_oThread.joinable() )
		return;
	m_oThread = std::thread( &CG1Trace::Run, this );
	m_bWriterStarted.store( true, std::memory_order_release );
}

void CG1Trace::Run()
{
	CTraceWriter oWriter( m_oQueue );
	for ( ;; )
	{
		bool bStop;
		{
			std::unique_lock< std::mutex > oLock( m_oWakeMutex );
			m_oWake.wait_for( oLock, std::chrono::milliseconds( kWakeMs ), [this]{ return m_bStop; } );
			bStop = m_bStop;
		}

		try
		{
			oWriter.Step( Settings.Gnutella1.Trace, bStop );
		}
		catch ( CException* pException )
		{
			pException->Delete();
		}
		catch ( const std::exception& )
		{
		}

		if ( bStop )
			break;
	}
}

void CG1Trace::Shutdown()
{
	{
		std::lock_guard< std::mutex > oLock( m_oStartMutex );
		m_bShutdown.store( true );
	}
	{
		std::lock_guard< std::mutex > oLock( m_oWakeMutex );
		m_bStop = true;
	}
	m_oWake.notify_all();

	// No thread starts once m_bShutdown is set, so m_oThread no longer changes.
	if ( m_oThread.joinable() )
		m_oThread.join();
}

#endif // SHAREAZA_G1_TRACE
