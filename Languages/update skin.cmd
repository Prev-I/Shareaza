@echo off
setlocal
cd /d "%~dp0"
set tool="%~dp0..\vc143\SkinUpdate\Win32\Release\SkinUpdate.exe"
if exist %tool% goto find
echo SkinUpdate.exe is missing. Build vc143\SkinUpdate.sln as Release Win32 with Visual Studio 2022.
exit /b 1
:find
rem SkinUpdate reads the IDs of the MFC resources (AFX_IDS_*, ID_WINDOW_*) from
rem afxres.h. Without it, the strings with those IDs are left out of the output.
set afxres=
if defined VCToolsInstallDir if exist "%VCToolsInstallDir%atlmfc\include\afxres.h" set afxres=%VCToolsInstallDir%atlmfc\include\afxres.h
if defined afxres goto ok
set vswhere="%ProgramFiles(x86)%\Microsoft Visual Studio\Installer\vswhere.exe"
if not exist %vswhere% goto missing
for /f "usebackq delims=" %%i in (`%vswhere% -latest -products * -find VC\Tools\MSVC\**\atlmfc\include\afxres.h`) do set afxres=%%i
if defined afxres goto ok
:missing
echo File afxres.h missed! Install the "C++ MFC for latest build tools" component of Visual Studio 2022.
exit /b 1
:ok
%tool% ..\shareaza\resource.h "%afxres%" ..\shareaza\shareaza.rc default-en-updated.xml > SkinUpdate.log
start notepad SkinUpdate.log
