/* What Windows 2000 SP4 lacks and the MinGW build of DiscImageCreator would
 * import (tools/check_imports.sh), or does differently from the UCRT of the
 * official build.
 *
 * - strtoll, strtoull: MinGW's sscanf (mingw_vfscanf.o, used for the C99
 *   %hhx of fix.cpp) calls them, and MinGW's libmsvcrt.a sends them to
 *   _strtoi64 and _strtoui64 of msvcrt.dll, which Windows 2000 does not
 *   have (XP does). Defined here, the linker takes these instead. Same
 *   approach as RetroArchiver's src/core/crt64.c.
 * - IsWow64Process (kernel32.dll, from XP SP2): imported by
 *   OutputWindowsVersion (output.cpp), which nothing calls (its only call,
 *   in DiscImageCreator.cpp, is under #if 0). Defining the import pointer
 *   here, as w2k/getthreadid.c does for GetThreadId, keeps it out of the
 *   imports; looked up at run time, and where it is missing the answer is
 *   the one it gives on any 32-bit Windows: not WOW64.
 * - w2k_strftime: see w2k_compat.h. stdafx.h sends _tcsftime here.
 * - w2k_snprintf and the others: see w2k_compat.h. stdafx.h sends
 *   _snprintf, _snwprintf, _vsnprintf and _vsnwprintf here.
 */
#include <windows.h>
#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "w2k_compat.h"

/* ---- strtoll, strtoull ---- */

/* digit_of, parse, strtoull and strtoll below are adapted from crt64.c of
   RetroArchiver by its author, who licenses this copy under the Apache
   License 2.0 like the rest of this repository. */

static int digit_of(int ch)
{
	if (ch >= '0' && ch <= '9') return ch - '0';
	if (ch >= 'a' && ch <= 'z') return ch - 'a' + 10;
	if (ch >= 'A' && ch <= 'Z') return ch - 'A' + 10;
	return 99;
}

/* The magnitude, without sign; *neg tells the sign, *over an overflow.
   As C99: spaces, sign, 0x for base 0 and 16, octal for a leading 0 in
   base 0; *end at the first character not used (str if none). */
static unsigned long long parse(const char* str, char** end, int base, int* neg, int* over)
{
	const char* p = str;
	unsigned long long n = 0, lim;
	int d, any = 0;
	*neg = *over = 0;
	if (end) *end = (char*)str;
	if (base < 0 || base == 1 || base > 36) { errno = EINVAL; return 0; }
	while (isspace((unsigned char)*p)) p++;
	if (*p == '+' || *p == '-') *neg = *p++ == '-';
	if ((base == 0 || base == 16) && p[0] == '0' && (p[1] == 'x' || p[1] == 'X')
		&& digit_of((unsigned char)p[2]) < 16) {
		p += 2;
		base = 16;
	}
	else if (base == 0) {
		base = p[0] == '0' ? 8 : 10;
	}
	lim = ULLONG_MAX / (unsigned)base;
	for (; (d = digit_of((unsigned char)*p)) < base; p++, any = 1) {
		if (n > lim || n * (unsigned)base > ULLONG_MAX - (unsigned)d) *over = 1;
		else n = n * (unsigned)base + (unsigned)d;
	}
	if (!any) { *neg = 0; return 0; }
	if (end) *end = (char*)p;
	return n;
}

unsigned long long strtoull(const char* str, char** end, int base)
{
	int neg, over;
	unsigned long long n = parse(str, end, base, &neg, &over);
	if (over) { errno = ERANGE; return ULLONG_MAX; }
	return neg ? 0 - n : n;
}

long long strtoll(const char* str, char** end, int base)
{
	int neg, over;
	unsigned long long n = parse(str, end, base, &neg, &over);
	if (neg) {
		if (over || n > (unsigned long long)LLONG_MAX + 1) { errno = ERANGE; return LLONG_MIN; }
		return n ? -(long long)(n - 1) - 1 : 0;
	}
	if (over || n > LLONG_MAX) { errno = ERANGE; return LLONG_MAX; }
	return (long long)n;
}

/* ---- IsWow64Process ---- */

typedef BOOL (WINAPI *IsWow64Process_t)(HANDLE, PBOOL);

static BOOL WINAPI w2k_IsWow64Process(HANDLE process, PBOOL wow64)
{
	static IsWow64Process_t real;
	static int looked;
	if (!looked) {
		HMODULE kernel32 = GetModuleHandleA("kernel32.dll");
		real = kernel32 ? (IsWow64Process_t)(void (*)(void))
			GetProcAddress(kernel32, "IsWow64Process") : NULL;
		looked = 1;
	}
	if (real) {
		return real(process, wow64);
	}
	*wow64 = FALSE;
	return TRUE;
}

/* the import pointer output.cpp calls through */
BOOL (WINAPI *w2k_imp_IsWow64Process)(HANDLE, PBOOL) __asm__("__imp__IsWow64Process@8")
	= w2k_IsWow64Process;

/* ---- strftime ---- */

/* UCRT's %z: the offset from UTC as +hhmm or -hhmm, from the time zone of
   _tzset (the TZ variable, or the one of Windows) plus the DST bias when
   tm_isdst is not 0 (also when negative, as UCRT does). msvcrt's %z would
   write the name of the time zone instead. */
static void utc_offset(char* out, size_t size, const struct tm* t)
{
	long bias, minutes;
	_tzset();
	bias = _timezone;
	if (t->tm_isdst) {
		bias += _dstbias;
	}
	minutes = (bias < 0 ? -bias : bias) / 60;
	snprintf(out, size, "%c%02ld%02ld", bias > 0 ? '-' : '+', minutes / 60, minutes % 60);
}

size_t w2k_strftime(char* out, size_t size, const char* format, const struct tm* t)
{
	/* %F, %T and %z rewritten for msvcrt: at most 8 characters for 2 */
	size_t len = strlen(format), n = 0, ret;
	char* fmt = (char*)malloc(len * 4 + 1);
	if (!fmt) {
		errno = ENOMEM;
		if (size) out[0] = '\0';
		return 0;
	}
	for (const char* p = format; *p; p++) {
		if (*p != '%' || !p[1]) {
			fmt[n++] = *p;
			continue;
		}
		p++;
		if (*p == 'F') {
			memcpy(fmt + n, "%Y-%m-%d", 8);
			n += 8;
		}
		else if (*p == 'T') {
			memcpy(fmt + n, "%H:%M:%S", 8);
			n += 8;
		}
		else if (*p == 'z' && t) {
			char z[16];
			utc_offset(z, sizeof(z), t);
			memcpy(fmt + n, z, strlen(z));
			n += strlen(z);
		}
		else {
			/* %% and msvcrt's %#x stay whole, so the next % is not misread */
			fmt[n++] = '%';
			fmt[n++] = *p;
			if (*p == '#' && p[1]) {
				fmt[n++] = *++p;
			}
		}
	}
	fmt[n] = '\0';
	ret = strftime(out, size, fmt, t);
	free(fmt);
	return ret;
}

/* ---- _snprintf and friends: Microsoft's semantics, C99 formats ---- */

int __cdecl __mingw_vsnprintf(char*, size_t, const char*, va_list);
int __cdecl __mingw_vsnwprintf(wchar_t*, size_t, const wchar_t*, va_list);

/* Copies the first `len` characters of the formatted text (`full`, NUL
   terminated) as Microsoft's _snprintf would leave them in `out`. */
static int ms_result(void* out, const void* full, int len, size_t count, size_t unit)
{
	size_t n = (size_t)len < count ? (size_t)len + 1 : count;
	if (n > 0) {
		memcpy(out, full, n * unit);
	}
	return (size_t)len <= count ? len : -1;
}

int w2k_vsnprintf(char* out, size_t count, const char* format, va_list ap)
{
	if (w2k_format_has_wide(format)) {
		/* %ls: converted as the UCRT does (w2k_printf.c); a character it
		   cannot convert ends the text there and the result is -1 */
		char* text;
		int len;
		int r = w2k_format_wide(&text, &len, format, ap);
		if (r == -2) {
			return -1;
		}
		int ret = ms_result(out, text, len, count, sizeof(char));
		free(text);
		return r < 0 ? -1 : ret;
	}
	va_list ap2;
	va_copy(ap2, ap);
	int len = __mingw_vsnprintf(NULL, 0, format, ap2);
	va_end(ap2);
	if (len < 0) {
		return -1;
	}
	char* full = (char*)malloc((size_t)len + 1);
	if (!full) {
		return -1;
	}
	__mingw_vsnprintf(full, (size_t)len + 1, format, ap);
	int ret = ms_result(out, full, len, count, sizeof(char));
	free(full);
	return ret;
}

int w2k_vsnwprintf(wchar_t* out, size_t count, const wchar_t* format, va_list ap)
{
	va_list ap2;
	va_copy(ap2, ap);
	int len = __mingw_vsnwprintf(NULL, 0, format, ap2);
	va_end(ap2);
	if (len < 0) {
		return -1;
	}
	wchar_t* full = (wchar_t*)malloc(((size_t)len + 1) * sizeof(wchar_t));
	if (!full) {
		return -1;
	}
	__mingw_vsnwprintf(full, (size_t)len + 1, format, ap);
	int ret = ms_result(out, full, len, count, sizeof(wchar_t));
	free(full);
	return ret;
}

int w2k_snprintf(char* out, size_t count, const char* format, ...)
{
	va_list ap;
	va_start(ap, format);
	int ret = w2k_vsnprintf(out, count, format, ap);
	va_end(ap);
	return ret;
}

int w2k_snwprintf(wchar_t* out, size_t count, const wchar_t* format, ...)
{
	va_list ap;
	va_start(ap, format);
	int ret = w2k_vsnwprintf(out, count, format, ap);
	va_end(ap);
	return ret;
}
