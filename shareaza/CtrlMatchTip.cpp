//
// CtrlMatchTip.cpp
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
#include "CtrlCoolTip.h"
#include "CtrlMatchTip.h"
#include "CoolInterface.h"
#include "ShellIcons.h"
#include "Library.h"
#include "SharedFile.h"
#include "MatchObjects.h"
#include "QueryHit.h"
#include "Schema.h"
#include "SchemaCache.h"
#include "VendorCache.h"
#include "Flags.h"

#ifdef _DEBUG
#define new DEBUG_NEW
#undef THIS_FILE
static char THIS_FILE[] = __FILE__;
#endif

IMPLEMENT_DYNAMIC(CMatchTipCtrl, CCoolTipCtrl)

BEGIN_MESSAGE_MAP(CMatchTipCtrl, CCoolTipCtrl)
END_MESSAGE_MAP()

/////////////////////////////////////////////////////////////////////////////
// CMatchTipCtrl construction

CMatchTipCtrl::CMatchTipCtrl()
	: m_pFile	( NULL )
	, m_pHit	( NULL )
	, m_nIcon	( 0 )
	, m_nQueueAt	( 0 )
{
}

void CMatchTipCtrl::Show(CMatchFile* pFile, CQueryHit* pHit)
{
	bool bChanged = pFile != m_pFile || pHit != m_pHit;

	m_pFile	= pFile;
	m_pHit	= pHit;

	ShowImpl( bChanged );
}

BOOL CMatchTipCtrl::OnPrepare()
{
	if ( ! Settings.Interface.TipSearch )
		return FALSE;

	if ( m_pHit )
		LoadFromHit();
	else if ( m_pFile )
		LoadFromFile();
	else
		return FALSE;

	CalcSizeHelper();

	return ( m_sz.cx > 0 );
}

void CMatchTipCtrl::OnHide()
{
	m_pFile	= NULL;
	m_pHit	= NULL;
	m_pMetadata.Clear();
}

void CMatchTipCtrl::OnShow()
{
}

/////////////////////////////////////////////////////////////////////////////
// CMatchTipCtrl load from content

// The sentences for each state. A file speaks for its sources: it is busy or
// firewalled only when no source is free or direct (see CMatchFile::Added), and
// stable when any source is.
struct CMatchTipCtrl::CStateIds
{
	UINT	nBusy, nNotBusy, nPush, nDirect, nUnstable, nStable, nPreview, nBrowse;
};

static const CMatchTipCtrl::CStateIds FileIds =
{
	IDS_TIP_FILE_BUSY, IDS_TIP_FILE_NOT_BUSY, IDS_TIP_FILE_FIREWALLED, IDS_TIP_FILE_DIRECT,
	IDS_TIP_FILE_UNSTABLE, IDS_TIP_FILE_STABLE, IDS_TIP_FILE_PREVIEW, 0
};

static const CMatchTipCtrl::CStateIds HitIds =
{
	IDS_TIP_SOURCE_BUSY, IDS_TIP_SOURCE_NOT_BUSY, IDS_TIP_SOURCE_FIREWALLED, IDS_TIP_SOURCE_DIRECT,
	IDS_TIP_SOURCE_UNSTABLE, IDS_TIP_SOURCE_STABLE, IDS_TIP_SOURCE_PREVIEW, IDS_TIP_SOURCE_BROWSE
};

// Adds a line for the busy, firewalled, stable, preview and browse icons of the
// Status column, in its order.
// An unknown state adds no line.
void CMatchTipCtrl::LoadStates(const CStateIds& pIds, TRISTATE bBusy, TRISTATE bPush, TRISTATE bStable, BOOL bPreview, BOOL bBrowse)
{
	m_pStates.clear();

	const auto Add = [this]( UINT nIcon, UINT nString, BOOL bWarning )
	{
		CStateLine pLine = { nIcon, LoadString( nString ), bWarning };
		m_pStates.push_back( pLine );
	};

	if ( bBusy != TRI_UNKNOWN )
		Add( bBusy == TRI_TRUE ? IDI_BUSY : IDI_TICK, bBusy == TRI_TRUE ? pIds.nBusy : pIds.nNotBusy, bBusy == TRI_TRUE );

	// The queue info sits under the busy line
	m_nQueueAt = (int)m_pStates.size();

	if ( bPush != TRI_UNKNOWN )
		Add( bPush == TRI_TRUE ? IDI_FIREWALLED : IDI_TICK, bPush == TRI_TRUE ? pIds.nPush : pIds.nDirect, bPush == TRI_TRUE );

	if ( bStable != TRI_UNKNOWN )
		Add( bStable == TRI_FALSE ? IDI_UNSTABLE : IDI_TICK, bStable == TRI_FALSE ? pIds.nUnstable : pIds.nStable, bStable == TRI_FALSE );

	if ( bPreview )
		Add( IDI_PREVIEW, pIds.nPreview, FALSE );

	if ( bBrowse )
		Add( IDI_BROWSE, pIds.nBrowse, FALSE );
}

void CMatchTipCtrl::LoadFromFile()
{
	m_sName = m_pFile->m_sName;
	if ( m_pFile->GetTotalHitsCount() == 1 )
	{
		m_sCountryCode = m_pFile->GetBestCountry();
		m_sCountry = theApp.GetCountryName( m_pFile->GetBestAddress() );
	}
	else
	{
		m_sCountryCode.Empty();
		m_sCountry.Empty();
	}
	m_sSize = LoadString( IDS_TIP_SIZE ) + _T(": ") + m_pFile->m_sSize;
	LoadTypeInfo();

	if ( Settings.General.GUIMode == GUI_BASIC )
	{
		m_sSHA1.Empty();
		m_sTiger.Empty();
		m_sED2K.Empty();
		m_sBTH.Empty();
		m_sMD5.Empty();
	}
	else
	{
		m_sSHA1 = m_pFile->m_oSHA1.toShortUrn();
		m_sTiger = m_pFile->m_oTiger.toShortUrn();
		m_sED2K = m_pFile->m_oED2K.toShortUrn();
		m_sBTH = m_pFile->m_oBTH.toShortUrn();
		m_sMD5 = m_pFile->m_oMD5.toShortUrn();
	}

	m_pFile->GetPartialTip( m_sPartial );
	m_pFile->GetQueueTip( m_sQueue );

	m_pSchema = m_pFile->AddHitsToMetadata( m_pMetadata );

	if ( m_pSchema != NULL )
	{
		m_pMetadata.Vote();
		m_pMetadata.Clean( 72 );
	}

	m_nRating = m_pFile->m_nRated ? m_pFile->m_nRating / m_pFile->m_nRated : 0;

	m_pFile->GetStatusTip( m_sStatus, m_crStatus );
	m_pFile->GetUser( m_sUser );

	// A file with one hit shows that hit's icons (CMatchCtrl::DrawStatus)
	if ( const CQueryHit* pOnly = ( m_pFile->GetFilteredCount() == 1 ) ? m_pFile->GetBest() : NULL )
		LoadStates( HitIds, pOnly->m_bBusy, pOnly->m_bPush, pOnly->m_bStable, pOnly->m_bPreview, pOnly->m_bBrowseHost );
	else
		LoadStates( FileIds, m_pFile->m_bBusy, m_pFile->m_bPush, m_pFile->m_bStable, m_pFile->m_bPreview, FALSE );
}

void CMatchTipCtrl::LoadFromHit()
{
	m_sName = m_pHit->m_sName;
	m_sSize = LoadString( IDS_TIP_SIZE ) + _T(": ") + Settings.SmartVolume( m_pHit->m_nSize );
	LoadTypeInfo();

	if ( Settings.General.GUIMode == GUI_BASIC )
	{
		m_sSHA1.Empty();
		m_sTiger.Empty();
		m_sED2K.Empty();
		m_sBTH.Empty();
		m_sMD5.Empty();
	}
	else
	{
		m_sSHA1 = m_pHit->m_oSHA1.toShortUrn();
		m_sTiger = m_pHit->m_oTiger.toShortUrn();
		m_sED2K = m_pHit->m_oED2K.toShortUrn();
		m_sBTH = m_pHit->m_oBTH.toShortUrn();
		m_sMD5 = m_pHit->m_oMD5.toShortUrn();
	}

	if ( m_pHit->m_nPartial )
	{
		m_sPartial.Format( LoadString( IDS_TIP_PARTIAL ), 100.0f * (float)m_pHit->m_nPartial / (float)m_pHit->m_nSize );
	}
	else
	{
		m_sPartial.Empty();
	}

	if ( m_pHit->m_nUpSlots )
	{
		m_sQueue.Format( LoadString( IDS_TIP_QUEUE ), m_pHit->m_nUpSlots, max( 0, m_pHit->m_nUpQueue - m_pHit->m_nUpSlots ) );
	}
	else
	{
		m_sQueue.Empty();
	}

	m_pSchema = m_pHit->m_pSchema;

	m_pMetadata.Setup( m_pSchema );

	if ( m_pSchema != NULL )
	{
		if ( m_pHit->m_pXML && m_pSchema->Equals( m_pHit->m_pSchema ) )
		{
			m_pMetadata.Combine( m_pHit->m_pXML );
		}
		m_pMetadata.Clean( 72 );
	}

	m_nRating = m_pHit->m_nRating;

	m_sStatus.Empty();

	if ( m_pFile->GetLibraryStatus() == TRI_FALSE )
	{
		LoadString( m_sStatus, IDS_TIP_EXISTS_LIBRARY );
		m_crStatus = CoolInterface.m_crTextStatus ;
	}
	else if ( m_pFile->m_bDownload || m_pHit->m_bDownload )
	{
		LoadString( m_sStatus, IDS_TIP_EXISTS_DOWNLOAD );
		m_crStatus = CoolInterface.m_crTextStatus ;
	}
	else if ( m_pHit->m_bBogus )
	{
		LoadString( m_sStatus, IDS_TIP_BOGUS );
		m_crStatus = CoolInterface.m_crTextAlert ;
	}
	else if ( m_pHit->m_sComments.GetLength() )
	{
		if ( m_pHit->m_nRating == 1 )
			LoadString( m_sStatus, IDS_TIP_EXISTS_BLACKLISTED );
		m_sStatus += m_pHit->m_sComments;
		m_crStatus = CoolInterface.m_crTextAlert ;
	}
	else if ( m_pFile->GetLibraryStatus() == TRI_TRUE )  // ghost rated
	{
		LoadString( m_sStatus, IDS_TIP_EXISTS_DELETED );
		m_crStatus = CoolInterface.m_crTextAlert ;
	}

	// Is this a firewalled eDonkey client
	if ( ( m_pHit->m_nProtocol == PROTOCOL_ED2K ) && ( m_pHit->m_bPush == TRI_TRUE ) )
	{
		m_sUser.Format( _T("%lu@%s - %s"),
			m_pHit->m_oClientID.begin()[2],
			(LPCTSTR)CString( inet_ntoa( (IN_ADDR&)*m_pHit->m_oClientID.begin() ) ),
			(LPCTSTR)m_pHit->m_pVendor->m_sName );
	}
	else
	{
		m_sUser.Format( _T("%s:%u - %s"),
			(LPCTSTR)CString( inet_ntoa( m_pHit->m_pAddress ) ),
			m_pHit->m_nPort,
			(LPCTSTR)m_pHit->m_pVendor->m_sName );
	}

	// Add the Nickname if there is one and they are being shown
	if ( Settings.Search.ShowNames && !m_pHit->m_sNick.IsEmpty() )
		m_sUser = m_pHit->m_sNick + _T(" (") + m_sUser + _T(")");

	m_sCountryCode = m_pHit->m_sCountry;
	m_sCountry = theApp.GetCountryName( m_pHit->m_pAddress );

	LoadStates( HitIds, m_pHit->m_bBusy, m_pHit->m_bPush, m_pHit->m_bStable, m_pHit->m_bPreview, m_pHit->m_bBrowseHost );
}

BOOL CMatchTipCtrl::LoadTypeInfo()
{
	m_nIcon = ShellIcons.Get( m_sName, 32 );
	m_sType = LoadString( IDS_TIP_TYPE ) + _T(": ") + ShellIcons.GetTypeString( m_sName );
	return FALSE;
}

void CMatchTipCtrl::OnCalcSize(CDC* pDC)
{
	AddSize( pDC, m_sName );
	m_sz.cy += TIP_TEXTHEIGHT;
	pDC->SelectObject( &CoolInterface.m_fntNormal );

	if ( m_sUser.GetLength() )
	{
		AddSize( pDC, m_sUser );
		m_sz.cy += TIP_TEXTHEIGHT;
	}

	if ( m_sCountry.GetLength() )
	{
		AddSize( pDC, m_sCountry, 16 + 2 );
		m_sz.cy += max( 16, TIP_TEXTHEIGHT );
	}

	if ( m_sStatus.GetLength() )
	{
		m_sz.cy += TIP_RULE;
		pDC->SelectObject( &CoolInterface.m_fntBold );
		AddSize( pDC, m_sStatus );
		pDC->SelectObject( &CoolInterface.m_fntNormal );
		m_sz.cy += TIP_TEXTHEIGHT;
	}

	m_sz.cy += TIP_RULE;

	// Icon
	m_sz.cy += max( 32, TIP_TEXTHEIGHT * 2 );
	AddSize( pDC, m_sSize, 40 );
	AddSize( pDC, m_sType, 40 );

	if ( m_sSHA1.GetLength() || m_sTiger.GetLength() || m_sED2K.GetLength() || m_sBTH.GetLength() || m_sMD5.GetLength() )
	{
		m_sz.cy += TIP_RULE;

		if ( m_sSHA1.GetLength() )
		{
			AddSize( pDC, m_sSHA1 );
			m_sz.cy += TIP_TEXTHEIGHT;
		}

		if ( m_sTiger.GetLength() )
		{
			AddSize( pDC, m_sTiger );
			m_sz.cy += TIP_TEXTHEIGHT;
		}

		if ( m_sED2K.GetLength() )
		{
			AddSize( pDC, m_sED2K );
			m_sz.cy += TIP_TEXTHEIGHT;
		}

		if ( m_sBTH.GetLength() )
		{
			AddSize( pDC, m_sBTH );
			m_sz.cy += TIP_TEXTHEIGHT;
		}

		if ( m_sMD5.GetLength() )
		{
			AddSize( pDC, m_sMD5 );
			m_sz.cy += TIP_TEXTHEIGHT;
		}
	}

	// Status lines and queue info
	if ( ! m_pStates.empty() || m_sQueue.GetLength() )
	{
		m_sz.cy += TIP_RULE;

		for ( int i = 0; i <= (int)m_pStates.size(); i++ )
		{
			if ( i == m_nQueueAt && m_sQueue.GetLength() )
			{
				AddSize( pDC, m_sQueue, m_pStates.empty() ? 0 : 20 ); // Align queue info with the lines (if present)
				m_sz.cy += TIP_TEXTHEIGHT;
			}

			if ( i == (int)m_pStates.size() ) break;

			pDC->SelectObject( m_pStates[ i ].bWarning ? &CoolInterface.m_fntBold : &CoolInterface.m_fntNormal );
			AddSize( pDC, m_pStates[ i ].sText, 20 );
			pDC->SelectObject( &CoolInterface.m_fntNormal );
			m_sz.cy += max( 16, TIP_TEXTHEIGHT );
		}
	}

	//Partial warning
	if ( m_sPartial.GetLength() )
	{
		m_sz.cy += TIP_RULE;
		AddSize( pDC, m_sPartial );
		m_sz.cy += TIP_TEXTHEIGHT;
	}
	
	//Metadata
	if ( int nCount = (int)m_pMetadata.GetCount( TRUE ) )
	{
		m_sz.cy += TIP_RULE;

		int nMetaHeight = nCount * TIP_TEXTHEIGHT;
		int nValueWidth = 0;
		m_nKeyWidth = 40;

		m_pMetadata.ComputeWidth( pDC, m_nKeyWidth, nValueWidth );

		if ( m_nKeyWidth ) m_nKeyWidth += TIP_GAP;
		m_sz.cx =  min( max( m_sz.cx, (LONG)m_nKeyWidth + nValueWidth ), (LONG)GetSystemMetrics( SM_CXSCREEN ) / 2 );
		m_sz.cy += nMetaHeight;
	}
}

void CMatchTipCtrl::OnPaint(CDC* pDC)
{
	CPoint pt( 0, 0 );

	DrawText( pDC, &pt, m_sName );
	pt.y += TIP_TEXTHEIGHT;

	pDC->SelectObject( &CoolInterface.m_fntNormal );

	if ( m_sUser.GetLength() )
	{
		DrawText( pDC, &pt, m_sUser );
		pt.y += TIP_TEXTHEIGHT;
	}

	if ( m_sCountry.GetLength() )
	{
		int nFlagIndex = Flags.GetFlagIndex( m_sCountryCode );
		if ( nFlagIndex >= 0 )
		{
			Flags.Draw( nFlagIndex, *pDC, pt.x, pt.y, CoolInterface.m_crTipBack, CoolInterface.m_crTipBack );
			pDC->ExcludeClipRect( pt.x, pt.y, pt.x + 16, pt.y + 16 );
		}
		pt.x += 16 + 4;
		DrawText( pDC, &pt, m_sCountry );
		pt.x -= 16 + 4;
		pt.y += max( 16, TIP_TEXTHEIGHT );
	}

	if ( m_sStatus.GetLength() )
	{
		DrawRule( pDC, &pt );

		pDC->SetTextColor( m_crStatus );
		pDC->SelectObject( &CoolInterface.m_fntBold );
		DrawText( pDC, &pt, m_sStatus );
		pDC->SelectObject( &CoolInterface.m_fntNormal );
		pDC->SetTextColor( CoolInterface.m_crTipText );
		pt.y += TIP_TEXTHEIGHT;
	}

	DrawRule( pDC, &pt );

	ShellIcons.Draw( pDC, m_nIcon, 32, pt.x, pt.y, CoolInterface.m_crTipBack );
	pDC->ExcludeClipRect( pt.x, pt.y, pt.x + 32, pt.y + 32 );

	if ( m_nRating > 1 )
	{
		CPoint ptStar( m_sz.cx - 3, pt.y - 2 );

		for ( int nRating = m_nRating - 1 ; nRating ; nRating-- )
		{
			ptStar.x -= 16;
			CoolInterface.Draw( pDC, IDI_STAR, 16, ptStar.x, ptStar.y, CoolInterface.m_crTipBack );
			pDC->ExcludeClipRect( ptStar.x, ptStar.y, ptStar.x + 16, ptStar.y + 16 );
		}
	}

	pt.x += 40;
	DrawText( pDC, &pt, m_sSize );
	pt.y += TIP_TEXTHEIGHT;
	DrawText( pDC, &pt, m_sType );
	pt.y -= TIP_TEXTHEIGHT;
	pt.x -= 40;

	pt.y += max( 32, TIP_TEXTHEIGHT * 2 );

	//Hashes
	if ( m_sSHA1.GetLength() || m_sTiger.GetLength() || m_sED2K.GetLength() || m_sBTH.GetLength() || m_sMD5.GetLength() )
	{
		DrawRule( pDC, &pt );

		if ( m_sSHA1.GetLength() )
		{
			DrawText( pDC, &pt, m_sSHA1 );
			pt.y += TIP_TEXTHEIGHT;
		}

		if ( m_sTiger.GetLength() )
		{
			DrawText( pDC, &pt, m_sTiger );
			pt.y += TIP_TEXTHEIGHT;
		}

		if ( m_sED2K.GetLength() )
		{
			DrawText( pDC, &pt, m_sED2K );
			pt.y += TIP_TEXTHEIGHT;
		}

		if ( m_sBTH.GetLength() )
		{
			DrawText( pDC, &pt, m_sBTH );
			pt.y += TIP_TEXTHEIGHT;
		}

		if ( m_sMD5.GetLength() )
		{
			DrawText( pDC, &pt, m_sMD5 );
			pt.y += TIP_TEXTHEIGHT;
		}
	}

	//Status lines (warnings in bold) and queue info
	if ( ! m_pStates.empty() || m_sQueue.GetLength() )
	{
		DrawRule( pDC, &pt );

		for ( int i = 0; i <= (int)m_pStates.size(); i++ )
		{
			if ( i == m_nQueueAt && m_sQueue.GetLength() )
			{
				pDC->SetTextColor( CoolInterface.m_crTipText );
				pDC->SelectObject( &CoolInterface.m_fntNormal );
				if ( ! m_pStates.empty() ) // Align queue info with the lines (if present)
				{
					pt.x += 20;
					DrawText( pDC, &pt, m_sQueue );
					pt.x -= 20;
				}
				else
					DrawText( pDC, &pt, m_sQueue );

				pt.y += TIP_TEXTHEIGHT;
			}

			if ( i == (int)m_pStates.size() ) break;

			const CStateLine& pLine = m_pStates[ i ];

			pDC->SetTextColor( pLine.bWarning ? CoolInterface.m_crTipWarnings : CoolInterface.m_crTipText );
			pDC->SelectObject( pLine.bWarning ? &CoolInterface.m_fntBold : &CoolInterface.m_fntNormal );

			CoolInterface.Draw( pDC, pLine.nIcon, 16, pt.x, pt.y, CoolInterface.m_crTipBack );
			pDC->ExcludeClipRect( pt.x, pt.y, pt.x + 16, pt.y + 16 );
			pt.x += 20;
			DrawText( pDC, &pt, pLine.sText );
			pt.x -= 20;
			pt.y += max( 16, TIP_TEXTHEIGHT );
		}

		pDC->SetTextColor( CoolInterface.m_crTipText );
		pDC->SelectObject( &CoolInterface.m_fntNormal );
	}

	//Partial warning
	if ( m_sPartial.GetLength() )
	{
		DrawRule( pDC, &pt );
		DrawText( pDC, &pt, m_sPartial );
		pt.y += TIP_TEXTHEIGHT;
	}

	//Metadata
	if ( m_pMetadata.GetCount( TRUE ) )
	{
		DrawRule( pDC, &pt );
		for ( POSITION pos = m_pMetadata.GetIterator() ; pos ; )
		{
			const CMetaItem* pItem = m_pMetadata.GetNext( pos );
			if ( pItem->m_pMember && pItem->m_pMember->m_bHidden ) continue;

			DrawText( pDC, &pt, Settings.General.LanguageRTL ? _T(':') + pItem->m_sKey : pItem->m_sKey + _T(':') );
			pt.x += m_nKeyWidth;
			DrawText( pDC, &pt, pItem->m_sValue );
			pt.x -= m_nKeyWidth;
			pt.y += TIP_TEXTHEIGHT;
		}
	}
}
