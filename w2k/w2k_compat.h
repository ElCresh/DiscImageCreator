/* What Windows 2000 lacks and DiscImageCreator needs, see w2k_compat.c. */
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <time.h>
#include <wchar.h>

#ifdef __cplusplus
extern "C" {
#endif

/* strftime with the C99 conversions %F, %T and %z of the official build's
   UCRT, which the msvcrt.dll of Windows 2000 lacks; the rest is msvcrt's. */
size_t w2k_strftime(char* out, size_t size, const char* format, const struct tm* t);

/* _snprintf, _snwprintf, _vsnprintf, _vsnwprintf with the semantics of
   Microsoft's (msvcrt.dll and the UCRT alike), formatted by MinGW's C99
   printf: when the text fills the count exactly, all of it is written and
   no terminating NUL, and the result is the count; when it is longer,
   count characters, no NUL, result -1; when shorter, the text and a NUL,
   result its length. DiscImageCreator relies on the exact fit: set.cpp
   writes the 13 digits of an MCN with a count of 13. */
int w2k_snprintf(char* out, size_t count, const char* format, ...);
int w2k_vsnprintf(char* out, size_t count, const char* format, va_list ap);
int w2k_snwprintf(wchar_t* out, size_t count, const wchar_t* format, ...);
int w2k_vsnwprintf(wchar_t* out, size_t count, const wchar_t* format, va_list ap);

/* printf, fprintf, vprintf, vfprintf with the UCRT's %ls, %ws and %S
   (w2k_printf.c): each wide character converted in the current locale, the
   call stopped at the first that cannot be, precision and width in wide
   characters. Formats without them go straight to MinGW's printf. */
#include <stdio.h>
int w2k_printf(const char* format, ...);
int w2k_vprintf(const char* format, va_list ap);
int w2k_fprintf(FILE* file, const char* format, ...);
int w2k_vfprintf(FILE* file, const char* format, va_list ap);
/* setlocale that also keeps the code page of those conversions, and UTF-8
   for ".UTF8", which the msvcrt.dll of Windows 2000 refuses. */
char* w2k_setlocale(int category, const char* locale);
/* For w2k_vsnprintf: see w2k_printf.c */
int w2k_format_has_wide(const char* format);
int w2k_format_wide(char** out, int* len, const char* format, va_list ap);

#ifdef __cplusplus
}
#endif
