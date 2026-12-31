//
// VersionChecker.cpp
//
// Copyright (c) Shareaza Development Team, 2002-2011.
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

#include "StdAfx.h"
#include "Shareaza.h"
#include "Settings.h"
#include "DiscoveryServices.h"
#include "GProfile.h"
#include "Library.h"
#include "Network.h"
#include "SharedFile.h"
#include "Transfer.h"
#include "VersionChecker.h"
#include "ReleaseNotes.h"
#include "UpdateCheckRule.h"
#include "UpgradeAsset.h"
#include "VersionCompare.h"
// Boost.JSON is compiled here, from the headers, in this one translation unit:
// the project defines BOOST_ALL_NO_LIB, so no prebuilt Boost library is linked.
#include <boost/json/src.hpp>


#ifdef _DEBUG
#undef THIS_FILE
static char THIS_FILE[]=__FILE__;
#define new DEBUG_NEW
#endif

CVersionChecker VersionChecker;

#define VERSIONCHECKER_FREQUENCY	7


//////////////////////////////////////////////////////////////////////
// CVersionChecker construction

CVersionChecker::CVersionChecker() :
	m_bVerbose( false ),
	m_bPending( false )
{
}

CVersionChecker::~CVersionChecker()
{
	Stop();
}

void CVersionChecker::ForceCheck()
{
	Start( true );
}

bool CVersionChecker::IsScoop()
{
	static const bool bScoop = []
	{
		const CString strFolder = theApp.m_strBinaryPath.Left( theApp.m_strBinaryPath.ReverseFind( _T('\\') ) + 1 );
		return UpdateCheckRule::IsScoop( PathFileExists( strFolder + _T("scoop-install.json") ) != FALSE,
			PathFileExists( strFolder + _T("manifest.json") ) != FALSE,
			PathFileExists( strFolder + _T("install.json") ) != FALSE );
	}();
	return bScoop;
}

bool CVersionChecker::ShouldAsk()
{
	return UpdateCheckRule::ShouldAsk( Settings.VersionCheck.UpdateCheck,
		Settings.VersionCheck.UpdateCheckAnswered, IsScoop() );
}

void CVersionChecker::Answer(bool bCheck)
{
	Settings.VersionCheck.UpdateCheck = bCheck;
	Settings.VersionCheck.UpdateCheckAnswered = true;
	Settings.Save();

	if ( bCheck )
		Start();
}

void CVersionChecker::ClearVersionCheck()
{
	CQuickLock oLock( m_pSection );

	Settings.VersionCheck.UpgradePrompt.Empty();
	Settings.VersionCheck.UpgradeFile.Empty();
	Settings.VersionCheck.UpgradeSHA1.Empty();
	Settings.VersionCheck.UpgradeTiger.Empty();
	Settings.VersionCheck.UpgradeSize.Empty();
	Settings.VersionCheck.UpgradeSources.Empty();
	Settings.VersionCheck.UpgradeVersion.Empty();
	Settings.VersionCheck.UpgradeNotesURL.Empty();
}

BOOL CVersionChecker::IsVersionNewer()
{
	WORD nVersion[ 4 ];
	return VersionCompare::ReadVersion( (LPCTSTR)Settings.VersionCheck.UpgradeVersion, nVersion ) &&
		VersionCompare::IsNewer( theApp.m_nVersion, nVersion );
}

//////////////////////////////////////////////////////////////////////
// CVersionChecker time check

BOOL CVersionChecker::NeedToCheck()
{
	if ( ! IsVersionNewer() ) // user manually upgraded
	{
		ClearVersionCheck();
	}

	return UpdateCheckRule::IsDue( Settings.VersionCheck.UpdateCheck, m_bVerbose, IsScoop(),
		Settings.VersionCheck.NextCheck, (DWORD)CTime::GetCurrentTime().GetTime() );
}

//////////////////////////////////////////////////////////////////////
// CVersionChecker start

BOOL CVersionChecker::Start(bool bUser)
{
	if ( m_bPending || IsThreadAlive() )
	{
		// The user sees the result of the check that is running
		if ( bUser )
			m_bVerbose = true;
		return TRUE;
	}

	m_bVerbose = bUser;

	if ( ! NeedToCheck() )
		return FALSE;

	m_pRequest.Clear();
	m_sURL = Settings.VersionCheck.UpdateCheckURL;

	m_bPending = BeginThread( "VersionChecker" );
	return m_bPending;
}

//////////////////////////////////////////////////////////////////////
// CVersionChecker stop

void CVersionChecker::Stop()
{
	if ( IsThreadAlive() )
	{
		m_pRequest.Cancel();
		CloseThread();
	}
}

//////////////////////////////////////////////////////////////////////
// CVersionChecker thread run

void CVersionChecker::OnRun()
{
	CAutoPtr< CStringIMap > pResponse( new CStringIMap );
	if ( ! ExecuteRequest( *pResponse ) )
		pResponse.Free();

	// The main window takes the response, and calls OnResponse()
	if ( IsThreadEnabled() && PostMainWndMessage( WM_VERSIONCHECK, VC_RESPONSE, (LPARAM)pResponse.m_p ) )
		pResponse.Detach();
}

void CVersionChecker::OnResponse(CStringIMap* pResponse)
{
	CAutoPtr< CStringIMap > pOwned( pResponse );
	m_bPending = false;
	if ( theApp.m_bClosing )
		return;
	if ( pOwned )
		ProcessResponse( *pOwned );
	else
		SetNextCheck( VERSIONCHECKER_FREQUENCY );
}

// boost::json keeps UTF-8; decode it as UTF-8, not with the ANSI code page
static CString Utf8ToCString( const char* pszText, size_t nLength )
{
	if ( nLength == 0 ) return CString();
	int nWide = MultiByteToWideChar( CP_UTF8, 0, pszText, static_cast< int >( nLength ), NULL, 0 );
	CString str;
	if ( nWide > 0 )
	{
		MultiByteToWideChar( CP_UTF8, 0, pszText, static_cast< int >( nLength ), str.GetBuffer( nWide ), nWide );
		str.ReleaseBuffer( nWide );
	}
	return str;
}

void JsonToCStringIMap(const boost::json::value& jVal, CStringIMap& map, const CString& prefix = _T("")) {
	if (jVal.is_object()) {
		for (const auto& kv : jVal.as_object()) {
			const auto& key = kv.key();
			const auto& value = kv.value();

			CString keyStr = Utf8ToCString(key.data(), key.size());
			JsonToCStringIMap(value, map, prefix + keyStr + _T("."));
		}
	}
	else if (jVal.is_array()) {
		const auto& arr = jVal.as_array();
		for (std::size_t i = 0; i < arr.size(); ++i) {
			CString indexStr;
			indexStr.Format(_T("%zu"), i);
			JsonToCStringIMap(arr[i], map, prefix + indexStr + _T("."));
		}
	}
	else if (jVal.is_string()) {
		CString valueStr = Utf8ToCString(jVal.as_string().data(), jVal.as_string().size());
		CString finalKey = prefix;
		finalKey.TrimRight(_T("."));
		map[finalKey] = valueStr;
	}
	else {
		std::string narrowStr = boost::json::serialize(jVal);
		CString valueStr = Utf8ToCString(narrowStr.data(), narrowStr.size());
		CString finalKey = prefix;
		finalKey.TrimRight(_T("."));
		map[finalKey] = valueStr;
	}
}




//////////////////////////////////////////////////////////////////////
// CVersionChecker undertake request

BOOL CVersionChecker::ExecuteRequest(CStringIMap& oResponse)
{
	if ( ! m_pRequest.SetURL( m_sURL ) )
		return FALSE;
	
	theApp.Message( MSG_DEBUG | MSG_FACILITY_OUTGOING, _T("[VersionChecker] Request: %s"), (LPCTSTR)m_sURL );

	if ( ! m_pRequest.Execute( false ) )
		return FALSE;

	int nStatusCode = m_pRequest.GetStatusCode();
	if ( nStatusCode < 200 || nStatusCode > 299 )
		return FALSE;

	CString strOutput = m_pRequest.GetResponseString();

	theApp.Message( MSG_DEBUG | MSG_FACILITY_INCOMING, _T("[VersionChecker] Response: %s"), (LPCTSTR)strOutput );

	// Parse the JSON. A response that is not a JSON object carries no update
	// information: report the request as failed, as for a network error.
	try
	{
		// UTF-8, as the response came: the ANSI code page turned characters it lacks into '?'
		CT2CA pszUtf8( strOutput, CP_UTF8 );
		std::string jsonResponse( pszUtf8 );

		boost::system::error_code ec;
		boost::json::value jv = boost::json::parse( jsonResponse, ec );
		if ( ec )
		{
			theApp.Message( MSG_DEBUG | MSG_FACILITY_INCOMING, _T("[VersionChecker] Malformed response: %hs"), ec.message().c_str() );
			return FALSE;
		}
		if ( ! jv.is_object() )
		{
			theApp.Message( MSG_DEBUG | MSG_FACILITY_INCOMING, _T("[VersionChecker] Unexpected response: not a JSON object") );
			return FALSE;
		}
		JsonToCStringIMap( jv, oResponse );
	}
	catch ( const std::exception& e )
	{
		theApp.Message( MSG_DEBUG | MSG_FACILITY_INCOMING, _T("[VersionChecker] Response not processed: %hs"), e.what() );
		return FALSE;
	}
	catch ( CException* pEx )
	{
		pEx->Delete();
		theApp.Message( MSG_DEBUG | MSG_FACILITY_INCOMING, _T("[VersionChecker] Response not processed") );
		return FALSE;
	}

	return TRUE;
}

// Find URI Asset
CString FindAssetURI(const CStringIMap& map, const CString platform, const CString buildtype, CString& assetKey) {
	POSITION pos = map.GetStartPosition();
	while (pos != NULL) {
		CString key, value;
		map.GetNextAssoc(pos, key, value);

		// Only an .exe can be the update: never a symbols zip or any other asset
		if ( UpgradeAsset::IsInstaller( (LPCTSTR)key, (LPCTSTR)value, (LPCTSTR)platform, (LPCTSTR)buildtype ) ) {
			assetKey = key;
			return value;
		}
	}
	return _T("");  // Return an empty string if no matching value is found
}

// Extract File Name from URI
CString ExtractFileNameFromURI(const CString& URI) {
	int pos = URI.ReverseFind(_T('/'));
	if (pos != -1) {
		return URI.Mid(pos + 1);
	}
	return _T("");  // Return an empty string if no slash is found
}


//////////////////////////////////////////////////////////////////////
// CVersionChecker process response

void CVersionChecker::ProcessResponse(const CStringIMap& oResponse)
{
	int nDays = VERSIONCHECKER_FREQUENCY;
	CString strValue;
	
	if ( oResponse.Lookup( _T("Message"), strValue ) ||
		 oResponse.Lookup( _T("MessageBox"), strValue ) )
	{
		m_sMessage = strValue;
	}
	
	if ( oResponse.Lookup( _T("Quote"), strValue ) )
	{
		Settings.VersionCheck.Quote = strValue;
	}
	
	// The release notes are Markdown: keep a plain summary of their first paragraph, and log it.
	// The text is the release's, never a format string.
	CString strSummary;
	if ( oResponse.Lookup( _T("body"), strValue ) )
	{
		strSummary = ReleaseNotes::Summary( (LPCTSTR)strValue ).c_str();
		if ( strSummary.GetLength() ) theApp.Message( MSG_NOTICE, _T("%s"), (LPCTSTR)strSummary );
	}
	
	CSingleLock oLock( &m_pSection, TRUE );

	//UpgradePrompt
	if ( oResponse.Lookup( _T("name"), strValue ) )
	{
		const TCHAR* pszVersion = VersionCompare::FromFirstDigit( (LPCTSTR)strValue );
		CString versionString = pszVersion ? pszVersion : _T("");
//		versionString = strValue;

		// One paragraph, no line breaks, at most 400 characters:
		// "Version 2.7.11.2-previ.7, released 2026-11-10. <summary>"
		CString strPublished, strBody;
		oResponse.Lookup( _T("published_at"), strPublished );
		oResponse.Lookup( _T("body"), strBody );
		Settings.VersionCheck.UpgradePrompt = ReleaseNotes::UpgradePrompt(
			(LPCTSTR)versionString, (LPCTSTR)strPublished, (LPCTSTR)strBody ).c_str();

		// The release's page, for the Home page's link: https only, as GitHub serves it
		Settings.VersionCheck.UpgradeNotesURL.Empty();
		if ( oResponse.Lookup( _T("html_url"), strValue ) && _tcsnicmp( strValue, _T("https://"), 8 ) == 0 )
			Settings.VersionCheck.UpgradeNotesURL = strValue;


		CString s_platform =
#ifdef _WIN64
			_T("x64");
#else
			_T("Win32");
#endif

		CString s_buildType =
#ifdef DEBUG
			_T("Debug");
#else
			_T("Release");
#endif 


		CString s_AssetKey;
		CString s_UriAsset = FindAssetURI(oResponse, s_platform, s_buildType, s_AssetKey);

		Settings.VersionCheck.UpgradeFile = ExtractFileNameFromURI(s_UriAsset);
//		oResponse.Lookup( _T("UpgradeFile"), Settings.VersionCheck.UpgradeFile );
		oResponse.Lookup( _T("UpgradeSHA1"), Settings.VersionCheck.UpgradeSHA1 );
		oResponse.Lookup( _T("UpgradeTiger"), Settings.VersionCheck.UpgradeTiger );
		// The size the release lists for the installer, not one an earlier check found
		Settings.VersionCheck.UpgradeSize.Empty();
		oResponse.Lookup( _T("UpgradeSize"), Settings.VersionCheck.UpgradeSize );
		if ( ! Settings.VersionCheck.UpgradeSize.GetLength() && s_AssetKey.GetLength() )
			oResponse.Lookup( UpgradeAsset::SizeKey( (LPCTSTR)s_AssetKey ).c_str(), Settings.VersionCheck.UpgradeSize );
		if ( Settings.VersionCheck.UpgradeSize.SpanIncluding( _T("0123456789") ) != Settings.VersionCheck.UpgradeSize )
			Settings.VersionCheck.UpgradeSize.Empty();	// Only a whole number of bytes is a size
		Settings.VersionCheck.UpgradeSources = s_UriAsset;
//		oResponse.Lookup( _T("UpgradeSources"), Settings.VersionCheck.UpgradeSources );
		//oResponse.Lookup( _T("name"), Settings.VersionCheck.UpgradeVersion );
		Settings.VersionCheck.UpgradeVersion = versionString;

		// Old name
		if ( ! Settings.VersionCheck.UpgradeSHA1.GetLength() )
			oResponse.Lookup( _T("UpgradeHash"), Settings.VersionCheck.UpgradeSHA1 );
	}
	else
	{
		ClearVersionCheck();
	}

	// A release without this build's installer is not offered: there would be nothing to download
	if ( ! UpgradeAsset::IsOffered( IsVersionNewer() != FALSE, (LPCTSTR)Settings.VersionCheck.UpgradeSources ) )
	{
		ClearVersionCheck();
	}

	oLock.Unlock();

	if ( oResponse.Lookup( _T("AddDiscovery"), strValue ) )
	{
		strValue.Trim();
		theApp.Message( MSG_DEBUG, _T("[VersionChecker] %s = %s"), _T("AddDiscovery"), (LPCTSTR)strValue );
		DiscoveryServices.Add( strValue, CDiscoveryService::dsWebCache );
	}

	if ( oResponse.Lookup( _T("AddDiscoveryUHC"), strValue ) )
	{
		strValue.Trim();
		theApp.Message( MSG_DEBUG, _T("[VersionChecker] %s = %s"), _T("AddDiscoveryUHC"), (LPCTSTR)strValue );
		DiscoveryServices.Add( strValue, CDiscoveryService::dsGnutella, PROTOCOL_G1 );
	}

	if ( oResponse.Lookup( _T("AddDiscoveryKHL"), strValue ) )
	{
		strValue.Trim();
		theApp.Message( MSG_DEBUG, _T("[VersionChecker] %s = %s"), _T("AddDiscoveryKHL"), (LPCTSTR)strValue );
		DiscoveryServices.Add( strValue, CDiscoveryService::dsGnutella, PROTOCOL_G2 );
	}

	if ( oResponse.Lookup( _T("NextCheck"), strValue ) )
	{
		strValue.Trim();
		theApp.Message( MSG_DEBUG, _T("[VersionChecker] %s = %s"), _T("NextCheck"), (LPCTSTR)strValue );
		_stscanf( strValue, _T("%d"), &nDays );
	}
	
	SetNextCheck( nDays );
}

//////////////////////////////////////////////////////////////////////
// CVersionChecker NextCheck update

void CVersionChecker::SetNextCheck(int nDays)
{
	CTimeSpan tPeriod( nDays, 0, 0, 0 );
	CTime tNextCheck = CTime::GetCurrentTime() + tPeriod;
	Settings.VersionCheck.NextCheck = (DWORD)tNextCheck.GetTime();
}

//////////////////////////////////////////////////////////////////////
// CVersionChecker check if a download is an upgrade

CString CVersionChecker::GetUpgradePath()
{
	CQuickLock oLock( m_pSection );
	return m_sUpgradePath;
}

BOOL CVersionChecker::CheckUpgradeHash(const CLibraryFile* pFile)
{
	CSingleLock oUpgradeLock( &m_pSection, TRUE );
	const bool bAvailable = IsUpgradeAvailable();
	const CString strSHA1 = Settings.VersionCheck.UpgradeSHA1;
	const CString strSize = Settings.VersionCheck.UpgradeSize;
	oUpgradeLock.Unlock();

	if ( bAvailable )
	{
		CShareazaFile oFilter;
		if ( oFilter.m_oSHA1.fromString( strSHA1 ) )
		{
			oFilter.m_nSize = _tstoi64( strSize );

			CQuickLock oLock( Library.m_pSection );
			if ( ! pFile )
				pFile = LibraryMaps.LookupFileByHash( &oFilter, FALSE, TRUE );

			if ( pFile &&
				validAndEqual( pFile->m_oSHA1, oFilter.m_oSHA1 ) &&
				 pFile->m_nSize == oFilter.m_nSize &&
				_tcsicmp( PathFindExtension( pFile->GetPath() ), _T(".exe") ) == 0 )
			{
				oUpgradeLock.Lock();
				m_sUpgradePath = pFile->GetPath();
				oUpgradeLock.Unlock();
				PostMainWndMessage( WM_VERSIONCHECK, VC_UPGRADE );
				return TRUE;
			}
		}
	}
	return FALSE;
}
