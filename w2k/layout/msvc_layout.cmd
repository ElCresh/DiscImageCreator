@echo off
rem MSVC's layout of the structures, the reference for w2k/layout_check.cpp.
rem Needs Windows, Visual Studio with the C++ x86 tools and its clang-cl, the
rem Windows SDK and Python. Writes build\layout\ and then, through
rem gen_layout.py asserts, w2k\layout\msvc_layout.txt, msvc_nested.txt and
rem w2k\layout_check*.inc. See README.txt.
setlocal
if "%VSDIR%"=="" set VSDIR=C:\Program Files\Microsoft Visual Studio\18\Community
if "%SDKVER%"=="" set SDKVER=10.0.26100.0
call "%VSDIR%\VC\Auxiliary\Build\vcvarsall.bat" x64_x86 %SDKVER% >nul
set HERE=%~dp0
set DIC=%HERE%..\..\DiscImageCreator
set KITS=%WindowsSdkDir%Include\%SDKVER%
set OUT=%HERE%..\..\build\layout
if not exist "%OUT%" mkdir "%OUT%"
rem _WIN32_WINNT 0x0601: the default of the Windows 7.1A SDK of the official
rem build (v141_xp). wdk7600 first: scsi.h, ntddcdrm.h, ntddmmc.h as in WDK 7600.
python "%HERE%gen_layout.py" locals || exit /b 1
set DEFS=/DWIN32 /DNDEBUG /D_CONSOLE /D_CRT_SECURE_NO_WARNINGS /D_WIN32_WINNT=0x0601 /DWINVER=0x0601
set INCS=/I"%HERE%wdk7600" /I"%DIC%" /I"%DIC%\_external" /I"%HERE%." /I"%KITS%\shared"

cl /nologo /c /EHsc /d1reportAllClassLayout %DEFS% %INCS% "%HERE%probe.cpp" ^
  /Fo"%OUT%\probe.obj" > "%OUT%\msvc_layout.full.txt"
if errorlevel 1 (type "%OUT%\msvc_layout.full.txt" & exit /b 1)
cl 2>&1 | findstr /c:"Version" > "%OUT%\msvc_version.txt"

python "%HERE%gen_layout.py" clang-probe "%OUT%\msvc_layout.full.txt" || exit /b 1
"%VSDIR%\VC\Tools\Llvm\x64\bin\clang-cl.exe" -m32 /Zs /EHsc -Xclang -fdump-record-layouts ^
  -Wno-everything %DEFS% %INCS% "%OUT%\clang_probe.cpp" > "%OUT%\clang_layout.txt"
if errorlevel 1 exit /b 1

python "%HERE%gen_layout.py" nested-probe "%OUT%\msvc_layout.full.txt" "%OUT%\clang_layout.txt" || exit /b 1
cl /nologo /EHsc /W0 %DEFS% %INCS% "%OUT%\nested_probe.cpp" /Fo"%OUT%\nested_probe.obj" ^
  /Fe"%OUT%\nested_probe.exe" > "%OUT%\nested_probe.log"
if errorlevel 1 (type "%OUT%\nested_probe.log" & exit /b 1)
"%OUT%\nested_probe.exe" > "%OUT%\msvc_nested.full.txt" || exit /b 1

python "%HERE%gen_layout.py" asserts "%OUT%\msvc_layout.full.txt" "%OUT%\msvc_nested.full.txt"
