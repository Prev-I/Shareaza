@echo off
setlocal
cd /d "%~dp0"
set tool="%~dp0..\vc143\SkinTranslate\Win32\Release\SkinTranslate.exe"
if exist %tool% goto run
echo SkinTranslate.exe is missing. Build vc143\SkinTranslate.sln as Release Win32 with Visual Studio 2022.
exit /b 1
:run
for %%i in (*.po) do %tool% default-en.xml "%%i" #.xml > "%%i.log"
