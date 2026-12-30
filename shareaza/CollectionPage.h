//
// CollectionPage.h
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
// The page that shows a collection as a list of files. Header-only and free of MFC, so
// tests/collection-page/ can build it with any compiler.

#pragma once

#include "HtmlText.h"

namespace CollectionPage
{

// A longer title, name or description is cut. A list with more files, or a page of more characters,
// ends with the number of files left out.
const int kMaxText = 2000;
const int kMaxRows = 20000;
const int kMaxPage = 16 * 1024 * 1024;

// The folders of a file stop growing at this length.
const int kMaxPath = 260;

struct Look
{
	const wchar_t*	pszFont;
	const wchar_t*	pszFontSize;		// In pixels
	const wchar_t*	pszWindow;			// The colours, as #rrggbb
	const wchar_t*	pszText;
	const wchar_t*	pszLink;
	const wchar_t*	pszBanner;
	const wchar_t*	pszBannerText;
	const wchar_t*	pszRow;
};

struct Row
{
	const wchar_t*	pszURN;
	const wchar_t*	pszPath;
	const wchar_t*	pszName;
	const wchar_t*	pszSize;
	const wchar_t*	pszDescription;
	bool			bHave = false;		// The file is already there
};

// S is a string that has operator+= for a character and for a string.

template< typename S >
inline void Text(S& strHTML, const wchar_t* psz)
{
	for ( int nLength = 0 ; *psz ; ++psz, ++nLength )
	{
		const bool bPair = ( *psz >= 0xD800 && *psz <= 0xDBFF );
		if ( nLength + ( bPair ? 1 : 0 ) >= kMaxText )
		{
			strHTML += L"...";
			return;
		}

		if ( const wchar_t* pszReference = HtmlText::Reference( *psz ) )
			strHTML += pszReference;
		else
			strHTML += ( *psz < 32 ) ? L' ' : *psz;
	}
}

template< typename S >
inline void Begin(S& strHTML, const Look& oLook, const wchar_t* pszTitle, const wchar_t* pszDescription)
{
	strHTML += L"<!DOCTYPE html>\n<html><head><meta http-equiv=\"Content-Type\" content=\"text/html; charset=UTF-8\">\n<style type=\"text/css\">\n"
		L"body { margin: 0; } h1 { margin: 0; padding: 16px 20px; font-size: 150%; }\n"
		L".about { margin: 0; padding: 12px 20px; } .more { padding: 8px 20px; }\n"
		L"table { width: 100%; border-collapse: collapse; table-layout: fixed; font-size: 100%; }\n"
		L"td { padding: 6px 8px; vertical-align: top; word-wrap: break-word; }\n"
		L".num { width: 48px; text-align: right; } .size { width: 90px; text-align: right; } .note { margin-top: 2px; }\n"
		L"a { text-decoration: none; } a:hover { text-decoration: underline; }\n";
	strHTML += L"body { background-color: ";	strHTML += oLook.pszWindow;
	strHTML += L"; color: ";					strHTML += oLook.pszText;
	strHTML += L"; } a { color: ";				strHTML += oLook.pszLink;
	strHTML += L"; } a.have { color: ";			strHTML += oLook.pszText;
	strHTML += L"; } h1 { background-color: ";	strHTML += oLook.pszBanner;
	strHTML += L"; color: ";					strHTML += oLook.pszBannerText;
	strHTML += L"; } .odd { background-color: ";	strHTML += oLook.pszRow;
	strHTML += L"; }\n</style></head>\n<body style=\"font-family: '";
	Text( strHTML, oLook.pszFont );
	strHTML += L"'; font-size: ";
	strHTML += oLook.pszFontSize;
	strHTML += L"px\">\n<h1>";
	Text( strHTML, pszTitle );
	strHTML += L"</h1>\n";
	if ( *pszDescription )
	{
		strHTML += L"<p class=\"about\">";
		Text( strHTML, pszDescription );
		strHTML += L"</p>\n";
	}
	strHTML += L"<table>\n";
}

template< typename S >
inline void Add(S& strHTML, const wchar_t* pszNumber, bool bOdd, const Row& oRow)
{
	strHTML += bOdd ? L"<tr class=\"odd\"><td class=\"num\">" : L"<tr><td class=\"num\">";
	strHTML += pszNumber;
	strHTML += oRow.bHave ? L"</td><td><a class=\"have\" href=\"#\" urn=\"" : L"</td><td><a href=\"#\" urn=\"";
	Text( strHTML, oRow.pszURN );
	strHTML += oRow.bHave ? L"\">&#10003; " : L"\">";
	Text( strHTML, oRow.pszPath );
	Text( strHTML, oRow.pszName );
	strHTML += L"</a>";
	if ( *oRow.pszDescription )
	{
		strHTML += L"<div class=\"note\">";
		Text( strHTML, oRow.pszDescription );
		strHTML += L"</div>";
	}
	strHTML += L"</td><td class=\"size\">";
	Text( strHTML, oRow.pszSize );
	strHTML += L"</td></tr>\n";
}

// pszLeftOut is the number of files left out, or an empty text.
template< typename S >
inline void End(S& strHTML, const wchar_t* pszLeftOut)
{
	strHTML += L"</table>\n";
	if ( *pszLeftOut )
	{
		strHTML += L"<p class=\"more\">... + ";
		strHTML += pszLeftOut;
		strHTML += L"</p>\n";
	}
	strHTML += L"<script type=\"text/javascript\">\n"
		L"function urn(e) { e = e || window.event; var t = e.target || e.srcElement;\n"
		L"while ( t && ! ( t.getAttribute && t.getAttribute( 'urn' ) ) ) t = t.parentNode;\n"
		L"return t ? t.getAttribute( 'urn' ) : ''; }\n"
		L"document.onclick = function(e) { var u = urn( e ); if ( ! u ) return true;\n"
		L"if ( ! window.external.open( u ) ) window.external.download( u ); return false; };\n"
		L"document.onmouseover = function(e) { window.external.hover( urn( e ) ); };\n"
		L"document.onmouseout = function(e) { window.external.hover( '' ); };\n"
		L"</script></body></html>\n";
}

} // namespace CollectionPage
