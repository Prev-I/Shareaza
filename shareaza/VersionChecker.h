//
// VersionChecker.h
//
// Copyright (c) Shareaza Development Team, 2002-2015.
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

#pragma once

#include "HttpRequest.h"

class CLibraryFile;


class CVersionChecker : public CThreadImpl
{
// Construction
public:
	CVersionChecker();
	virtual ~CVersionChecker();
	
// Attributes
public:
	CString		m_sMessage;

protected:
	bool			m_bVerbose;			// The user asked for the check, and sees any result
	bool			m_bPending;			// Started, and OnResponse() not called yet
	CString			m_sURL;
	CHttpRequest	m_pRequest;
	CCriticalSection	m_pSection;		// Taken after Library.m_pSection, never before it
	CString			m_sUpgradePath;		// Guarded by m_pSection

// Operations
public:
	BOOL		Start(bool bUser = false);
	void		Stop();
	void		ForceCheck();			// A check that the user asked for
	static bool	IsScoop();				// Scoop installed this copy, and updates it
	static bool	ShouldAsk();			// Ask the user whether to check for new versions?
	void		Answer(bool bCheck);
	void		SetNextCheck(int nDays);
	void		OnResponse(CStringIMap* pResponse);	// Takes the response; NULL if the request failed
	CString		GetUpgradePath();
    BOOL		CheckUpgradeHash(const CLibraryFile* pFile = NULL);

	// Test if available version is newer than current
	static BOOL	IsVersionNewer();

	inline bool	IsUpgradeAvailable() const throw()
	{
		return ! Settings.VersionCheck.UpgradePrompt.IsEmpty();
	}

	inline bool IsVerbose() const throw()
	{
		return m_bVerbose;
	}

protected:
	BOOL		NeedToCheck();
	void		OnRun();
	BOOL		ExecuteRequest(CStringIMap& oResponse);
	void		ProcessResponse(const CStringIMap& oResponse);
	void		ClearVersionCheck();
};

extern CVersionChecker VersionChecker;

enum VERSION_CHECK	// WM_VERSIONCHECK message wParam argument
{
	VC_MESSAGE_AND_CONFIRM = 0, // Show message and then ask to download new version
	VC_CONFIRM = 1,				// Ask to download new version
	VC_UPGRADE = 2,				// Ask then start upgrading of already downloaded installer
	VC_RESPONSE = 3,			// A check ended: lParam is its CStringIMap*, or NULL
	VC_ASK = 4					// Ask whether to check for new versions
};
