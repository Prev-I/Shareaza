setlocal
cd /d "%~dp0"
set msgmerge="%ProgramFiles(x86)%\Poedit\GettextTools\bin\msgmerge.exe"
if exist %msgmerge% goto msgmerge
set msgmerge="%ProgramFiles%\Poedit\GettextTools\bin\msgmerge.exe"
if exist %msgmerge% goto msgmerge
where msgmerge.exe >nul 2>nul && (set "msgmerge=msgmerge.exe" & goto msgmerge)
echo The msgmerge utility is missing. Install Poedit from https://www.poedit.net/ or GNU gettext, and put msgmerge.exe on the PATH.
exit /b 1
:msgmerge
for %%i in (*.po) do %msgmerge% --no-escape --quiet --no-wrap --update --backup=off --no-fuzzy-matching "%%i" default-en.pot
