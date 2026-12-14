// stdafx.h : 標準のシステム インクルード ファイルのインクルード ファイル、または
// 参照回数が多く、かつあまり変更されない、プロジェクト専用のインクルード ファイル
// を記述します。
//

#pragma once

#include "targetver.h"

// TODO: プログラムに必要な追加ヘッダーをここで参照してください。
#ifdef _DEBUG
#include <vld.h>
#endif
#pragma warning(disable:4200 4710 4711 5045)
#pragma warning(push)
#pragma warning(disable:4091 4191 4365 4514 4668 4768 4820 4917 5039)
#pragma comment(lib, "Advapi32.lib")
#include <stddef.h>
#include <stdio.h>
#include <shlwapi.h>
#pragma comment(lib, "shlwapi.lib")
#include <imagehlp.h>
#pragma comment(lib, "imagehlp.lib")
#include <conio.h>
#include <locale.h>
#include <tchar.h>
#include <time.h>
#if 0
#include <TlHelp32.h>
#endif
#include <windows.h>
#ifdef UNICODE
#include <fcntl.h>
#include <io.h>
#include <Shlobj.h>
#endif

// extract cab file
#include <setupapi.h>
#pragma comment (lib, "setupapi.lib")

#ifndef DIC_W2K // no xmllite.dll on Windows 2000, no ATL in MinGW
// XML
#define _ATL_CSTRING_EXPLICIT_CONSTRUCTORS
#include <atlbase.h>
#include <atlstr.h>
#include <xmllite.h>
#pragma comment(lib, "xmllite.lib")
#else
#include "xmllite_shim.h" // w2k/: XmlLite and CComPtr built in
#endif

// SPTI(needs Windows Driver Kit(wdk))
#include <ntddcdrm.h> // inc\api
#include <ntddcdvd.h> // inc\api
#include <ntddmmc.h> // inc\api
#include <ntddscsi.h> // inc\api
#define _NTSCSI_USER_MODE_
#include <scsi.h> // inc\ddk
#undef _NTSCSI_USER_MODE_

#ifdef _DEBUG
#define _CRTDBG_MAP_ALLOC
#include <crtdbg.h>
#define new new(_NORMAL_BLOCK,__FILE__,__LINE__)
#endif
#ifdef DIC_W2K
// MSVC spellings that MinGW g++ does not know. DIC writes only
// _declspec(align(4)), and GCC ignores align() in __declspec.
#define _declspec(x) DIC_W2K_DECLSPEC_##x
#define DIC_W2K_DECLSPEC_align(n) __attribute__((aligned(n)))
#define __wchar_t wchar_t
// strftime with UCRT's %F, %T and %z, which the msvcrt.dll of Windows 2000
// lacks or does otherwise (w2k/w2k_compat.c)
#include "w2k_compat.h"
#undef _tcsftime
#define _tcsftime w2k_strftime
// __USE_MINGW_ANSI_STDIO (Makefile.mingw) gives printf, fprintf and sprintf
// the C99 formats (%zu, %llu) that the msvcrt.dll of Windows 2000 lacks.
// _snprintf and the others get them from w2k_compat.c, which keeps
// Microsoft's semantics: no NUL when the text fills the count (set.cpp
// writes the 13 digits of an MCN with a count of 13).
#define _snprintf w2k_snprintf
#define _snwprintf w2k_snwprintf
#define _vsnprintf w2k_vsnprintf
#define _vsnwprintf w2k_vsnwprintf
// %ls in printf and fprintf (the logs) as the UCRT does it: a character the
// locale cannot convert stops the call (the Joliet Abstract File Identifier,
// read from an odd offset, is U+2000), see w2k/w2k_printf.c. setlocale for
// the ".UTF8" that the msvcrt.dll of Windows 2000 lacks.
#define printf w2k_printf
#define vprintf w2k_vprintf
#define fprintf w2k_fprintf
#define vfprintf w2k_vfprintf
#define setlocale w2k_setlocale
#endif
#pragma warning(pop)
