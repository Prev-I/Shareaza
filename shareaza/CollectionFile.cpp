//
// ColletionFile.cpp
//
// Copyright (c) Shareaza Development Team, 2002-2014.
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
#include "CollectionFile.h"
#include "CollectionPage.h"
#include "CoolInterface.h"
#include "Skin.h"
#include "ZIPFile.h"
#include "Buffer.h"
#include "BZipBound.h"
#include "IEProtocol.h"
#include "XML.h"
#include "Schema.h"
#include "SchemaCache.h"
#include "EDPacket.h"
#include "Library.h"
#include "Downloads.h"
#include "Transfers.h"
#include "ShareazaURL.h"
#include "SharedFile.h"

#ifdef _DEBUG
#undef THIS_FILE
static char THIS_FILE[]=__FILE__;
#define new DEBUG_NEW
#endif

IMPLEMENT_DYNAMIC(CCollectionFile, CComObject)


/////////////////////////////////////////////////////////////////////////////
// CCollectionFile construction

CCollectionFile::CCollectionFile() :
	m_pMetadata ( NULL )
{
}

CCollectionFile::~CCollectionFile()
{
	Close();
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile open a collection file

BOOL CCollectionFile::Open(LPCTSTR lpszFileName)
{
	Close();

	const CollectionKind::Kind nKind = CollectionKind::FromName( lpszFileName );
	switch ( nKind )
	{
	case CollectionKind::Shareaza:
		if ( LoadShareaza( lpszFileName ) )
			return TRUE;
		break;
	case CollectionKind::EMule:
		if ( LoadEMule( lpszFileName ) )
			return TRUE;
		break;
	case CollectionKind::DCList:
		if ( LoadDC( lpszFileName ) )
			return TRUE;
		break;
	case CollectionKind::DCHubList:
	case CollectionKind::Other:
		break;
	}

	// Nothing a failed parse kept may join the text entries
	Close();
	return LoadText( lpszFileName, nKind );
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile close a collection file

void CCollectionFile::Close()
{
	for ( POSITION pos = GetFileIterator() ; pos ; )
		delete GetNextFile( pos );
	m_pFiles.RemoveAll();

	delete m_pMetadata;
	m_pMetadata = NULL;

	m_sTitle.Empty();
	m_sThisURI.Empty();
	m_sParentURI.Empty();
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile find a file by URN

CCollectionFile::File* CCollectionFile::FindByURN(LPCTSTR pszURN)
{
    Hashes::Sha1Hash oSHA1;
    Hashes::TigerHash oTiger;
    Hashes::Md5Hash oMD5;
    Hashes::Ed2kHash oED2K;
	Hashes::BtHash oBTH;
	
	oSHA1.fromUrn( pszURN );
    oMD5.fromUrn( pszURN );
    oTiger.fromUrn( pszURN );
    oED2K.fromUrn( pszURN );
	oBTH.fromUrn( pszURN ) || oBTH.fromUrn< Hashes::base16Encoding >( pszURN );
	
	for ( POSITION pos = GetFileIterator() ; pos ; )
	{
		File* pFile = GetNextFile( pos );
		
		if ( validAndEqual( oSHA1, pFile->m_oSHA1 ) ) return pFile;
		if ( validAndEqual( oMD5, pFile->m_oMD5 ) ) return pFile;
		if ( validAndEqual( oTiger, pFile->m_oTiger ) ) return pFile;
		if ( validAndEqual( oED2K, pFile->m_oED2K ) ) return pFile;
		if ( validAndEqual( oBTH, pFile->m_oBTH ) ) return pFile;
	}

	return NULL;
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile find a shared file

CCollectionFile::File* CCollectionFile::FindFile(CLibraryFile* pShared, BOOL bApply)
{
	File* pFile = NULL;

	for ( POSITION pos = GetFileIterator() ; pos ; )
	{
		pFile = GetNextFile( pos );
		if ( validAndEqual( pShared->m_oSHA1, pFile->m_oSHA1 ) ) break;
		if ( validAndEqual( pShared->m_oMD5, pFile->m_oMD5 ) ) break;
		if ( validAndEqual( pShared->m_oTiger, pFile->m_oTiger ) ) break;
		if ( validAndEqual( pShared->m_oED2K, pFile->m_oED2K ) ) break;
		if ( validAndEqual( pShared->m_oBTH, pFile->m_oBTH ) ) break;
		pFile = NULL;
	}

	if ( bApply && pFile != NULL )
		pFile->ApplyMetadata( pShared );

	return pFile;
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile get count

int CCollectionFile::GetMissingCount() const
{
	int nCount =0;

	for ( POSITION pos = GetFileIterator() ; pos ; )
	{
		const File* pFile = GetNextFile( pos );
		if ( pFile->IsMissing() ) nCount++;
	}

	return nCount;
}

BOOL CCollectionFile::LoadShareaza(LPCTSTR pszFile)
{
	CZIPFile pZIP;
	if ( ! pZIP.Open( pszFile ) )
		return FALSE;

	CZIPFile::File* pFile = pZIP.GetFile( _T("Collection.xml"), TRUE );
	if ( pFile == NULL )
		return FALSE;

	auto_ptr< CBuffer > pBuffer ( pFile->Decompress() );
	if ( ! pBuffer.get() )
		return FALSE;

	auto_ptr< CXMLElement > pXML ( CXMLElement::FromString( pBuffer->ReadString( pBuffer->m_nLength, CP_UTF8 ), TRUE ) );
	if ( ! pXML.get() )
		return FALSE;
	if ( ! pXML->IsNamed( _T("collection") ) )
		return FALSE;

	CXMLElement* pProperties = pXML->GetElementByName( _T("properties") );
	if ( pProperties == NULL ) return FALSE;
	CXMLElement* pContents = pXML->GetElementByName( _T("contents") );
	if ( pContents == NULL ) return FALSE;

	for ( POSITION pos = pContents->GetElementIterator() ; pos ; )
	{
		CXMLElement* pElement = pContents->GetNextElement( pos );
		if ( pElement->IsNamed( _T("file") ) )
		{
			auto_ptr< File > pNewFile( new File( this ) );
			if ( pNewFile.get() && pNewFile->Parse( pElement ) )
			{
				m_pFiles.AddTail( pNewFile.release() );
			}
		}
	}

	if ( CXMLElement* pMetadata = pProperties->GetElementByName( _T("metadata") ) )
	{
		m_pMetadata = CloneMetadata( pMetadata );
		if ( m_pMetadata )
			m_sThisURI = m_pMetadata->GetAttributeValue( CXMLAttribute::schemaName );
	}

	if ( CXMLElement* pTitle = pProperties->GetElementByName( _T("title") ) )
	{
		m_sTitle = pTitle->GetValue();
	}

	if ( CXMLElement* pMounting = pProperties->GetElementByName( _T("mounting") ) )
	{
		if ( CXMLElement* pParent = pMounting->GetElementByName( _T("parent") ) )
		{
			m_sParentURI = pParent->GetAttributeValue( _T("uri") );
		}
		if ( CXMLElement* pThis = pMounting->GetElementByName( _T("this") ) )
		{
			m_sThisURI = pThis->GetAttributeValue( _T("uri") );
		}
	}

	if ( m_sThisURI.IsEmpty() )
	{
		Close();
		return FALSE;
	}

	return TRUE;
}

BOOL CCollectionFile::LoadEMule(LPCTSTR pszFile)
{
	// TODO: Add schema detection
	m_sThisURI = CSchema::uriFolder;
	m_sParentURI = CSchema::uriCollectionsFolder;

	// Open collection
	DWORD nFileCount = 0;
	CFile pFile;
	if ( pFile.Open( pszFile, CFile::modeRead | CFile::shareDenyWrite ) )
	{
		// Check collection version
		DWORD nVersion;
		if ( pFile.Read( &nVersion, sizeof( nVersion ) ) == sizeof( nVersion ) &&
			( nVersion == ED2K_FILE_VERSION1_INITIAL ||
			  nVersion == ED2K_FILE_VERSION2_LARGEFILES ) )
		{
			// Load collection properties
			DWORD nCount;
			if ( pFile.Read( &nCount, sizeof( nCount ) ) == sizeof( nCount ) &&
				nCount > 0 && nCount < 10 )
			{
				for ( DWORD i = 0; i < nCount; ++i )
				{
					CEDTag pTag;
					if ( ! pTag.Read( &pFile ) )
						break;

					if ( pTag.Check( ED2K_FT_FILENAME, ED2K_TAG_STRING ) )
					{						
						m_sTitle = pTag.m_sValue;
					}
					else if ( pTag.Check( ED2K_FT_COLLECTIONAUTHOR, ED2K_TAG_STRING ) )
					{
						// TODO: ED2K_FT_COLLECTIONAUTHOR
					}
					else if ( pTag.Check( ED2K_FT_COLLECTIONAUTHORKEY, ED2K_TAG_BLOB ) )
					{
						// TODO: ED2K_FT_COLLECTIONAUTHORKEY
					}
				}
			}

			// Load collection files
			if ( pFile.Read( &nFileCount, sizeof( nFileCount ) ) == sizeof( nFileCount ) &&
				nFileCount > 0 && nFileCount < 20000 )
			{
				for ( DWORD i = 0; i < nFileCount; ++i )
				{
					auto_ptr< File > pCollectionFile( new File( this ) );
					bool bReadAll = false;
					const BOOL bValid = pCollectionFile->Parse( pFile, bReadAll );

					// An entry without a name, hash or size is skipped
					if ( bValid )
						m_pFiles.AddTail( pCollectionFile.release() );

					// An entry not read to its end leaves the rest of the file unreadable:
					// keep what was read before it
					if ( ! bReadAll )
						break;
				}
			}
		}
	}
	return ! m_pFiles.IsEmpty();
}

BOOL CCollectionFile::LoadDC(LPCTSTR pszFile)
{
	// TODO: Add schema detection
	m_sThisURI = CSchema::uriFolder;
	m_sParentURI = CSchema::uriCollectionsFolder;

	CFile pFile;
	if ( ! pFile.Open( pszFile, CFile::modeRead | CFile::shareDenyWrite ) )
		// File open error
		return FALSE;

	const ULONGLONG nFileSize = pFile.GetLength();
	if ( ! nFileSize )
		// Empty file
		return FALSE;
	if ( nFileSize > BZipBound::kDCFileList )
	{
		theApp.Message( MSG_DEBUG, _T("DC file list is too large: %s"), pszFile );
		return FALSE;
	}
	const UINT nInSize = (UINT)nFileSize;

	CBuffer pBuffer;
	if ( ! pBuffer.EnsureBuffer( nInSize ) )
		// Out of memory
		return FALSE;

	if ( pFile.Read( pBuffer.GetData(), nInSize ) != nInSize )
		// File read error
		return FALSE;
	pBuffer.m_nLength = nInSize;

	if ( ! pBuffer.UnBZip( BZipBound::kDCFileList ) )
	{
		theApp.Message( MSG_DEBUG, _T("DC file list could not be uncompressed: %s"), pszFile );
		return FALSE;
	}

	auto_ptr< CXMLElement > pXML ( CXMLElement::FromString( pBuffer.ReadString( pBuffer.m_nLength, CP_UTF8 ), TRUE ) );
	if ( ! pXML.get() )
		// XML decoding error
		return FALSE;

	// <FileListing Version="1" CID="SKCB4ZF4PZUDF7RKQ5LX6SVAARQER7QEVELZ2TY" Base="/" Generator="DC++ 0.762">

	if ( ! pXML->IsNamed( _T("FileListing") ) )
		// Invalid XML file format
		return FALSE;

	m_sTitle = pXML->GetAttributeValue( _T("CID") );

	LoadDC( pXML.get() );

	return ( m_pFiles.GetCount() != 0 );
}

void CCollectionFile::LoadDC(CXMLElement* pRoot, const CString& strPath)
{
	for ( POSITION pos = pRoot->GetElementIterator() ; pos ; )
	{
		CXMLElement* pElement = pRoot->GetNextElement( pos );
		if ( pElement->IsNamed( _T("Directory") ) )
		{
			// <Directory Name="Downloads">

			// A path at its limit does not grow further
			LoadDC( pElement, ( strPath.GetLength() > CollectionPage::kMaxPath ) ? strPath :
				strPath + pElement->GetAttributeValue( _T("Name") ) + _T("/") );
		}
		else if ( pElement->IsNamed( _T("File") ) )
		{
			// <File Name="music.mp3" Size="100000" TTH="3A6D6T2NDRLU6BGSTSJNW3R3QWTV6A44M6AGXMA"/>

			auto_ptr< File > pNewFile( new File( this ) );
			if ( pNewFile.get() && pNewFile->Parse( pElement ) )
			{
				pNewFile->m_sPath = strPath;
				m_pFiles.AddTail( pNewFile.release() );
			}
		}
	}
}

BOOL CCollectionFile::LoadText(LPCTSTR pszFile, CollectionKind::Kind nKind)
{
	// TODO: Add schema detection
	m_sThisURI = CSchema::uriFolder;
	m_sParentURI = CSchema::uriCollectionsFolder;

	// Make collection title from file name
	m_sTitle = PathFindFileName( pszFile );
	int nPos = m_sTitle.ReverseFind( _T('.') );
	if ( nPos != -1 )
		m_sTitle = m_sTitle.Left( nPos );

	// CFile::GetLength measures the file itself: CStdioFile's own works through the C stream
	CStdioFile pFile;
	if ( pFile.Open( pszFile, CFile::modeRead | CFile::shareDenyWrite ) &&
		 CollectionKind::ReadAsText( nKind, pFile.CFile::GetLength() ) )
	{
		auto oLine = [ this ]( const wchar_t* pLine, size_t nLine )
		{
			auto_ptr< File > pCollectionFile( new File( this ) );
			if ( pCollectionFile.get() &&
				 pCollectionFile->Parse( CString( pLine, static_cast< int >( nLine ) ) ) )
				m_pFiles.AddTail( pCollectionFile.release() );
		};

		// Pieces of at most a line each, split by CollectionKind::LineSplitter
		CollectionKind::LineSplitter oLines;
		TCHAR szPiece[ 4096 ];
		while ( pFile.ReadString( szPiece, _countof( szPiece ) ) )
			oLines.Add( szPiece, _tcslen( szPiece ), oLine );
		oLines.End( oLine );
	}
	return ( m_pFiles.GetCount() != 0 );
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile clone metadata

CXMLElement* CCollectionFile::CloneMetadata(CXMLElement* pMetadata)
{
	CXMLElement* pCore = pMetadata->GetFirstElement();
	if ( pCore == NULL ) return NULL;

	CString strURI = pMetadata->GetAttributeValue( _T("xmlns:s") );
	if ( strURI.IsEmpty() )
	{
		// Versions from 2019 to 2.8.0 exported it on the inner element
		strURI = pCore->GetAttributeValue( _T("xmlns") );
		if ( strURI.IsEmpty() ) return NULL;
	}

	if ( CSchemaPtr pSchema = SchemaCache.Get( strURI ) )
	{
		pMetadata = pSchema->Instantiate();
	}
	else
	{
		pMetadata = new CXMLElement( NULL, pCore->GetName() + 's' );
		pMetadata->AddAttribute( CXMLAttribute::schemaName, strURI );
	}

	pCore = pCore->Clone();
	pCore->DeleteAttribute( _T("xmlns") );
	pMetadata->AddElement( pCore );

	CString strName = pMetadata->GetName();
	if ( _tcsnicmp( strName, _T("s:"), 2 ) == 0 )
		pMetadata->SetName( strName.Mid( 2 ) );

	strName = pCore->GetName();
	if ( _tcsnicmp( strName, _T("s:"), 2 ) == 0 )
		pCore->SetName( strName.Mid( 2 ) );

	for ( POSITION pos = pCore->GetElementIterator() ; pos ; )
	{
		CXMLNode* pNode = pCore->GetNextElement( pos );
		CString strNodeName = pNode->GetName();
		if ( _tcsnicmp( strNodeName, _T("s:"), 2 ) == 0 )
			pNode->SetName( strNodeName.Mid( 2 ) );
	}

	for ( POSITION pos = pCore->GetAttributeIterator() ; pos ; )
	{
		CXMLNode* pNode = pCore->GetNextAttribute( pos );
		CString strNodeName = pNode->GetName();
		if ( _tcsnicmp( strNodeName, _T("s:"), 2 ) == 0 )
			pNode->SetName( strNodeName.Mid( 2 ) );
	}

	return pMetadata;
}

CXMLElement* CCollectionFile::AddMetadata(CXMLElement* pParent, const CXMLElement* pContent, const CString& strURI)
{
	CXMLElement* pMetadata = pParent->AddElement( _T("metadata") );
	pMetadata->AddAttribute( _T("xmlns:s"), strURI );

	// The attributes belong to their element and need no prefix
	CXMLElement* pCore = pContent->Clone();
	pCore->SetName( _T("s:") + pCore->GetName() );
	for ( POSITION pos = pCore->GetElementIterator() ; pos ; )
	{
		CXMLElement* pElement = pCore->GetNextElement( pos );
		pElement->SetName( _T("s:") + pElement->GetName() );
	}
	pMetadata->AddElement( pCore );

	return pMetadata;
}

CString CCollectionFile::GetDescription(const CXMLElement* pMetadata)
{
	const CXMLElement* pBody = pMetadata ? pMetadata->GetFirstElement() : NULL;
	if ( pBody == NULL ) return CString();

	// The schemas have different names for it
	static LPCTSTR const pszNames[] = { _T("description"), _T("fileDescription"), _T("realdescription"),
		_T("abstract"), _T("comments") };
	for ( LPCTSTR pszName : pszNames )
	{
		const CString strValue = pBody->GetAttributeValue( pszName );
		if ( ! strValue.IsEmpty() ) return strValue;
	}
	return CString();
}

void CCollectionFile::Render(CBuffer& strBuffer) const
{
	CString strFontSize, strNumber;
	strFontSize.Format( _T("%u"), Settings.Fonts.FontSize );
	const CString strWindow = ToCSSColor( CoolInterface.m_crWindow );
	const CString strText = ToCSSColor( CoolInterface.m_crText );
	const CString strLink = ToCSSColor( CoolInterface.m_crTextLink );
	const CString strBanner = ToCSSColor( Skin.m_crBannerBack );
	const CString strBannerText = ToCSSColor( Skin.m_crBannerText );
	const CString strRow = ToCSSColor( Skin.m_crSchemaRow[ 1 ] );
	const CollectionPage::Look oLook = { Settings.Fonts.DefaultFont, strFontSize,
		strWindow, strText, strLink, strBanner, strBannerText, strRow };

	CString strHTML;
	CollectionPage::Begin( strHTML, oLook, GetTitle(), GetDescription( m_pMetadata ) );

	int nRow = 0;
	for ( POSITION pos = GetFileIterator() ; pos && nRow < CollectionPage::kMaxRows &&
		strHTML.GetLength() < CollectionPage::kMaxPage ; )
	{
		const File* pFile = GetNextFile( pos );

		CString strURN;
		if ( pFile->m_oSHA1 )
			strURN = pFile->m_oSHA1.toUrn();
		else if ( pFile->m_oTiger )
			strURN = pFile->m_oTiger.toUrn();
		else if ( pFile->m_oED2K )
			strURN = pFile->m_oED2K.toUrn();
		else if ( pFile->m_oMD5 )
			strURN = pFile->m_oMD5.toUrn();
		else if ( pFile->m_oBTH )
			strURN = pFile->m_oBTH.toUrn();

		CString strSize;
		if ( pFile->m_nSize != SIZE_UNKNOWN )
			strSize = Settings.SmartVolume( pFile->m_nSize );
		const CString strDescription = GetDescription( pFile->m_pMetadata );
		// The same lookup as a click on the row, so a marked file opens
		const bool bHave = LibraryMaps.LookupFileByURN( strURN, FALSE, TRUE ) != NULL;
		const CollectionPage::Row oRow = { strURN, pFile->m_sPath, pFile->m_sName, strSize, strDescription, bHave };

		strNumber.Format( _T("%d"), ++nRow );
		CollectionPage::Add( strHTML, strNumber, ( nRow & 1 ) == 0, oRow );
	}

	CString strLeftOut;
	if ( GetFileCount() > nRow )
		strLeftOut.Format( _T("%Id"), GetFileCount() - nRow );
	CollectionPage::End( strHTML, strLeftOut );

	strBuffer.Print( strHTML, CP_UTF8 );
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile::File construction

CCollectionFile::File::File(CCollectionFile* pParent) :
	m_pParent	( pParent ),
	m_pMetadata	( NULL )
{
}

CCollectionFile::File::~File()
{
	delete m_pMetadata;
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile::File parse

BOOL CCollectionFile::File::Parse(CXMLElement* pRoot)
{
	for ( POSITION pos = pRoot->GetElementIterator() ; pos ; )
	{
		CXMLElement* pXML = pRoot->GetNextElement( pos );

		if ( pXML->IsNamed( _T("id") ) )
		{
			if ( ! m_oSHA1 ) m_oSHA1.fromUrn( pXML->GetValue() );
            if ( ! m_oMD5 ) m_oMD5.fromUrn( pXML->GetValue() );
			if ( ! m_oTiger ) m_oTiger.fromUrn( pXML->GetValue() );
			if ( ! m_oED2K ) m_oED2K.fromUrn( pXML->GetValue() );
			if ( ! m_oBTH ) m_oBTH.fromUrn( pXML->GetValue() );
			if ( ! m_oBTH ) m_oBTH.fromUrn< Hashes::base16Encoding >( pXML->GetValue() );
		}
		else if ( pXML->IsNamed( _T("description") ) )
		{
			if ( CXMLElement* pName = pXML->GetElementByName( _T("name") ) )
			{
				m_sName = pName->GetValue();
			}
			if ( CXMLElement* pSize = pXML->GetElementByName( _T("size") ) )
			{
				if ( _stscanf( pSize->GetValue(), _T("%I64u"), &m_nSize ) != 1 )
					return FALSE;
			}
		}
		else if ( pXML->IsNamed( _T("metadata") ) )
		{
			if ( m_pMetadata != NULL ) delete m_pMetadata;
			m_pMetadata = CCollectionFile::CloneMetadata( pXML );
		}
		else if ( pXML->IsNamed( _T("packaged") ) )
		{
			if ( CXMLElement* pSource = pXML->GetElementByName( _T("source") ) )
			{
				/* m_sSource =*/ pSource->GetValue();
			}
		}
	}

	// DC++ format
	if ( m_sName.IsEmpty() && ! m_oTiger && m_nSize == SIZE_UNKNOWN )
	{
		m_sName = pRoot->GetAttributeValue( _T("Name") );
		_stscanf( pRoot->GetAttributeValue( _T("Size") ), _T("%I64u"), &m_nSize );
		m_oTiger.fromString( pRoot->GetAttributeValue( _T("TTH") ) );
	}

	return HasHash();
}

BOOL CCollectionFile::File::Parse(CFile& pFile, bool& bReadAll)
{
	bReadAll = false;

	DWORD nCount;
	if ( pFile.Read( &nCount, sizeof( nCount ) ) == sizeof( nCount ) &&
		nCount < 10 )
	{
		DWORD i = 0;
		for ( ; i < nCount; ++i )
		{
			CEDTag pTag;
			if ( ! pTag.Read( &pFile ) )
				break;

			if ( pTag.Check( ED2K_FT_FILEHASH, ED2K_TAG_HASH ) )
			{
				m_oED2K = pTag.m_oValue;
			}
			else if ( pTag.Check( ED2K_FT_FILESIZE, ED2K_TAG_INT ) )
			{
				m_nSize = pTag.m_nValue;
			}
			else if ( pTag.Check( ED2K_FT_FILENAME, ED2K_TAG_STRING ) )
			{						
				m_sName = pTag.m_sValue;
			}
			else if ( pTag.Check( ED2K_FT_FILETYPE, ED2K_TAG_STRING ) )
			{
				// TODO: ED2K_FT_FILETYPE
			}
			else if ( pTag.Check( ED2K_FT_FILECOMMENT, ED2K_TAG_STRING ) )
			{
				// TODO: ED2K_FT_FILECOMMENT
			}
			else if ( pTag.Check( ED2K_FT_FILERATING, ED2K_TAG_INT ) )
			{
				// TODO: ED2K_FT_FILERATING
			}
		}
		bReadAll = ( i == nCount );
	}
	return ! m_sName.IsEmpty() && m_oED2K && m_nSize != SIZE_UNKNOWN;
}

BOOL CCollectionFile::File::Parse(LPCTSTR szText)
{
	CShareazaURL pURL;
	if ( pURL.Parse( szText ) &&
		pURL.m_nAction == CShareazaURL::uriDownload &&
		pURL.m_sName.GetLength() &&
		pURL.m_nSize != SIZE_UNKNOWN && pURL.m_nSize != 0 &&
		pURL.HasHash() )
	{
		m_sName = pURL.m_sName;
		if ( pURL.m_oSHA1 )
			m_oSHA1 = pURL.m_oSHA1;
		if ( pURL.m_oTiger )
			m_oTiger = pURL.m_oTiger;
		if ( pURL.m_oED2K )
			m_oED2K = pURL.m_oED2K;
		if ( pURL.m_oMD5 )
			m_oMD5 = pURL.m_oMD5;
		if ( pURL.m_oBTH )
			m_oBTH = pURL.m_oBTH;
		m_nSize = pURL.m_nSize;
		return TRUE;
	}
	return FALSE;
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile::File state

BOOL CCollectionFile::File::IsComplete() const
{
	return LibraryMaps.LookupFileBySHA1( m_oSHA1, FALSE, TRUE )
		|| LibraryMaps.LookupFileByTiger( m_oTiger, FALSE, TRUE )
		|| LibraryMaps.LookupFileByED2K( m_oED2K, FALSE, TRUE )
		|| LibraryMaps.LookupFileByBTH( m_oBTH, FALSE, TRUE )
		|| LibraryMaps.LookupFileByMD5( m_oMD5, FALSE, TRUE );
}

BOOL CCollectionFile::File::IsDownloading() const
{
	CQuickLock oLock( Transfers.m_pSection );

	return Downloads.FindBySHA1( m_oSHA1 )
		|| Downloads.FindByTiger( m_oTiger )
		|| Downloads.FindByED2K( m_oED2K )
		|| Downloads.FindByMD5( m_oMD5 )
		|| Downloads.FindByBTH( m_oBTH );
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile::File download

BOOL CCollectionFile::File::IsMissing() const
{
	return ! IsComplete() && ! IsDownloading();
}

BOOL CCollectionFile::File::Download()
{
	CShareazaURL pURL;
	pURL.m_nAction	= CShareazaURL::uriDownload;
	pURL.m_oSHA1	= m_oSHA1;
    pURL.m_oMD5		= m_oMD5;
	pURL.m_oTiger	= m_oTiger;
	pURL.m_oED2K	= m_oED2K;
	pURL.m_oBTH		= m_oBTH;
	pURL.m_sName	= m_sName;
	pURL.m_nSize	= m_nSize;

	return PostMainWndMessage( WM_URL, (WPARAM)new CShareazaURL( pURL ), TRUE );
}

/////////////////////////////////////////////////////////////////////////////
// CCollectionFile::File apply metadata to a shared file

BOOL CCollectionFile::File::ApplyMetadata(CLibraryFile* pShared)
{
	if ( m_pMetadata == NULL )
		return FALSE;

	ASSERT( m_pMetadata->GetFirstElement() != NULL );

	if ( pShared->m_pMetadata && ! pShared->m_pMetadata->IsNamed( m_pMetadata->GetFirstElement()->GetName() ) )
		return FALSE;

	// Guarded by the library lock
	static bool bBusy = false;
	if ( bBusy )
		return FALSE;
	struct CBusy
	{
		CBusy()		{ bBusy = true; }
		~CBusy()	{ bBusy = false; }
	} oBusy;

	// Merge metadata
	BOOL bMetadataAuto = pShared->m_bMetadataAuto;
	if ( pShared->MergeMetadata( m_pMetadata ) )
	{
		// Preserve flag
		pShared->m_bMetadataAuto = bMetadataAuto;
		return TRUE;
	}

	return FALSE;
}
