@echo off
rem read_both.cmd - read one disc with the official DiscImageCreator and with
rem the Windows 2000 build, same arguments RetroArchiver uses, into
rem C:\dic-compare\NAME\official\ and C:\dic-compare\NAME\w2k\ .
rem
rem   read_both LETTER NAME [cd [OFFSET]]            CD, cd command (default)
rem   read_both LETTER NAME data END [OFFSET]        CD, data command (see COMPARE.md)
rem   read_both LETTER NAME dvd                      DVD
rem
rem Optional environment variables:
rem   DIC_OFFICIAL_DIR  folder of the official build (default: RetroArchiver's)
rem   DIC_W2K_EXE       our DiscImageCreator.exe (default: next to this file)
rem   SF=1              add /sf (the disc has a copy protection)
rem   SPEED=N           drive speed (default: 16 for CD, 8 for DVD)
rem
rem Commands from RetroArchiver's src\core\optical.c (read_media, read_data):
rem   cd   X NAME.bin 16 /c2 20 [/sf] /q
rem   data X NAME.bin 16 0 END /c2 20 [/sf] /q
rem   dvd  X NAME.iso 8 /q
rem Standard input is NUL; with an OFFSET it is a file with the offset, which
rem is how RetroArchiver answers DIC's "Please input drive offset" question.
rem NAME must have no spaces.
setlocal

if "%~2"=="" goto usage
set LETTER=%~1
set LETTER=%LETTER:~0,1%
set NAME=%~2
set TYPE=%~3
if "%TYPE%"=="" set TYPE=cd
set ARG4=%~4
set ARG5=%~5

set BASE=CD01
set SPEEDARG=16
set OFFSET=
if /i "%TYPE%"=="cd" set OFFSET=%ARG4%
if /i "%TYPE%"=="data" set OFFSET=%ARG5%
if /i "%TYPE%"=="data" if "%ARG4%"=="" goto usage
if /i "%TYPE%"=="dvd" set BASE=DVD01
if /i "%TYPE%"=="dvd" set SPEEDARG=8
if not "%SPEED%"=="" set SPEEDARG=%SPEED%
set SFARG=
if "%SF%"=="1" set SFARG=/sf
if /i not "%TYPE%"=="cd" if /i not "%TYPE%"=="data" if /i not "%TYPE%"=="dvd" goto usage

if "%DIC_OFFICIAL_DIR%"=="" set DIC_OFFICIAL_DIR=%ProgramFiles%\RetroArchiver\tools\DIC
if "%DIC_W2K_EXE%"=="" set DIC_W2K_EXE=%~dp0DiscImageCreator.exe
if not exist "%DIC_OFFICIAL_DIR%\DiscImageCreator.exe" goto noofficial
if not exist "%DIC_W2K_EXE%" goto now2k

set ROOT=C:\dic-compare\%NAME%
set TOOLS=C:\dic-compare\_w2k-tools
if exist "%ROOT%\official\*.*" goto notempty
if exist "%ROOT%\w2k\*.*" goto notempty
mkdir "%ROOT%\official" 2>nul
mkdir "%ROOT%\w2k" 2>nul

rem Ours runs from a copy of the official folder with only the exe replaced:
rem the same driveOffset.txt and data files for both.
if exist "%TOOLS%" rmdir /s /q "%TOOLS%"
xcopy /e /i /y /q "%DIC_OFFICIAL_DIR%" "%TOOLS%" >nul
if errorlevel 1 goto copyfail
copy /y "%DIC_W2K_EXE%" "%TOOLS%\DiscImageCreator.exe" >nul
if errorlevel 1 goto copyfail

set INPUT=NUL
if not "%OFFSET%"=="" >"%ROOT%\offset.txt" echo %OFFSET%
if not "%OFFSET%"=="" set INPUT=%ROOT%\offset.txt

>"%ROOT%\versions.txt" echo official:
"%DIC_OFFICIAL_DIR%\DiscImageCreator.exe" /v >>"%ROOT%\versions.txt" 2>&1 <NUL
>>"%ROOT%\versions.txt" echo w2k:
"%TOOLS%\DiscImageCreator.exe" /v >>"%ROOT%\versions.txt" 2>&1 <NUL
>"%ROOT%\commands.txt" echo type=%TYPE% drive=%LETTER% input=%INPUT%

echo.
echo === official ===
call :one official "%DIC_OFFICIAL_DIR%\DiscImageCreator.exe"
echo.
echo === w2k ===
call :one w2k "%TOOLS%\DiscImageCreator.exe"

echo.
echo Done. Files written (sizes in bytes):
dir /s "%ROOT%\official"
dir /s "%ROOT%\w2k"
echo.
echo Hashes are not printed (Windows XP has no certutil -hashfile).
echo Copy the folder %ROOT% to the PC with Python and run:
echo   python compare_reads.py %NAME%\official %NAME%\w2k
goto end

:one
set TAG=%1
set EXE=%~2
set OUT=%ROOT%\%TAG%
if /i "%TYPE%"=="cd" set ARGS=cd %LETTER% "%OUT%\%BASE%.bin" %SPEEDARG% /c2 20 %SFARG% /q
if /i "%TYPE%"=="data" set ARGS=data %LETTER% "%OUT%\%BASE%.bin" %SPEEDARG% 0 %ARG4% /c2 20 %SFARG% /q
if /i "%TYPE%"=="dvd" set ARGS=dvd %LETTER% "%OUT%\%BASE%.iso" %SPEEDARG% /q
>>"%ROOT%\commands.txt" echo %TAG%: "%EXE%" %ARGS%
echo "%EXE%" %ARGS%
"%EXE%" %ARGS% <"%INPUT%"
set RC=%errorlevel%
>"%OUT%\read_both-exit.txt" echo exit=%RC%
echo exit code %RC%
goto :eof

:usage
echo Usage:
echo   read_both LETTER NAME [cd [OFFSET]]
echo   read_both LETTER NAME data END [OFFSET]
echo   read_both LETTER NAME dvd
echo See COMPARE.md. Example: read_both D win2k cd
exit /b 2

:noofficial
echo Official DiscImageCreator.exe not found in "%DIC_OFFICIAL_DIR%".
echo Set DIC_OFFICIAL_DIR to the folder of the official build.
exit /b 2

:now2k
echo Our DiscImageCreator.exe not found: "%DIC_W2K_EXE%".
echo Put it next to read_both.cmd or set DIC_W2K_EXE.
exit /b 2

:notempty
echo %ROOT% already has a read. Delete it or choose another NAME.
exit /b 2

:copyfail
echo Cannot copy the official folder and our exe into %TOOLS%.
exit /b 2

:end
endlocal
