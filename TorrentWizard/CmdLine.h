////////////////////////////////////////////////////////////////
// Microsoft Systems Journal -- October 1999
// If this code works, it was written by Paul DiLascia.
// If not, I don't know who wrote it.
// Compiles with Visual C++ 6.0, runs on Windows 98 and probably Windows NT too.
//
#pragma once

//////////////////
// Improved CCommandLineInfo parses arbitrary switches.
// Use instead of CCommandLineInfo:
//
//    CCommandLineInfoEx cmdinfo;
//    ParseCommandLine(cmdinfo); // (from app object)
//
// After parsing, you can call GetOption to get the value of any switch. Eg:
//
//    CString filename;
//    if (cmdinfo.GetOption("f", filename)) {
//       // now filename is string following -f option
//    }
//

class CCommandLineInfoEx : public CCommandLineInfo
{
public:
	BOOL GetOption(LPCTSTR option, CString& val);

protected:
	CMapStringToString m_options; // hash of options
	CString  m_sLastOption;       // last option encountered
	virtual void ParseParam(const TCHAR* pszParam, BOOL bFlag, BOOL bLast);
};
