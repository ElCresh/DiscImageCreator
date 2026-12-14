/* w2k_snprintf and the others (w2k/w2k_compat.c) must behave like
 * Microsoft's _snprintf: text shorter than the count gets a NUL, text that
 * fills the count exactly gets no NUL and returns the count, longer text is
 * cut at the count without a NUL and returns -1. The formats are C99 ones
 * (%zu, %llu, %hhx), which the msvcrt.dll of Windows 2000 lacks.
 * Where ucrtbase.dll is there (Windows 10 and later), the same calls go to
 * its _snprintf too (the official build's runtime) and must agree.
 * `make -f Makefile.mingw test` runs it.
 */
#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <wchar.h>
#include "w2k_compat.h"

#define GUARD 0x5A

static int g_fail, g_checked;

static void check(int ok, const char* what)
{
	g_checked++;
	if (!ok) {
		g_fail++;
		printf("  FAIL: %s\n", what);
	}
}

/* char buffer of 32 filled with GUARD; returns the call's result */
static int narrow(char* buf, size_t count, const char* fmt, ...)
{
	va_list ap;
	memset(buf, GUARD, 32);
	va_start(ap, fmt);
	int ret = w2k_vsnprintf(buf, count, fmt, ap);
	va_end(ap);
	return ret;
}

static void test_narrow(void)
{
	char buf[32];
	/* the MCN of set.cpp: 13 digits, count 13 */
	int r = w2k_snprintf((memset(buf, GUARD, 32), buf), 13,
		"%c%c%c%c%c%c%c%c%c%c%c%c%c",
		'0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0', '0');
	check(r == 13, "exact fit returns the count");
	check(!memcmp(buf, "0000000000000", 13), "exact fit writes all the text");
	check((unsigned char)buf[13] == GUARD, "exact fit writes no NUL");

	r = narrow(buf, 5, "%s", "abcdefgh");
	check(r == -1, "truncation returns -1");
	check(!memcmp(buf, "abcde", 5), "truncation writes count chars");
	check((unsigned char)buf[5] == GUARD, "truncation writes no NUL");

	r = narrow(buf, 10, "%s", "abc");
	check(r == 3 && !strcmp(buf, "abc"), "short text gets a NUL");
	check((unsigned char)buf[4] == GUARD, "short text: nothing after the NUL");

	r = narrow(buf, 0, "%s", "abc");
	check(r == -1 && (unsigned char)buf[0] == GUARD, "count 0 writes nothing");
	r = narrow(buf, 0, "%s", "");
	check(r == 0 && (unsigned char)buf[0] == GUARD, "count 0, empty text");

	r = narrow(buf, 32, "%zu %llu %hhx %lld", (size_t)7, 18446744073709551615ULL,
		(unsigned char)0xAB, -5LL);
	check(r >= 0 && !strcmp(buf, "7 18446744073709551615 ab -5"), "C99 formats");

	r = w2k_snprintf(buf, 32, "%.2f m/s", 3.5);
	check(r == 8 && !strcmp(buf, "3.50 m/s"), "%.2f");
}

static void test_wide(void)
{
	wchar_t buf[32];
	wmemset(buf, 0x5A5A, 32);
	int r = w2k_snwprintf(buf, 8, L"%08lx", 0xdeadbeefUL);
	check(r == 8, "wide exact fit returns the count");
	check(!wmemcmp(buf, L"deadbeef", 8), "wide exact fit writes all the text");
	check(buf[8] == 0x5A5A, "wide exact fit writes no NUL");

	wmemset(buf, 0x5A5A, 32);
	r = w2k_snwprintf(buf, 3, L"%ls", L"abcdef");
	check(r == -1 && !wmemcmp(buf, L"abc", 3) && buf[3] == 0x5A5A, "wide truncation");

	wmemset(buf, 0x5A5A, 32);
	r = w2k_snwprintf(buf, 32, L"%llu-%zu", 1234567890123ULL, (size_t)42);
	check(r == 16 && !wcscmp(buf, L"1234567890123-42"), "wide C99 formats");
}

/* The UCRT has no _snprintf export: the official build's _snprintf is the
   inline one of its headers, __stdio_common_vsprintf with the legacy
   option "no NUL when the text fills the buffer". */
typedef int (__cdecl *common_vsprintf_t)(unsigned long long, char*, size_t,
	const char*, void*, va_list);
#define LEGACY_VSPRINTF_NULL_TERMINATION 1ULL
static common_vsprintf_t g_common;

static int ucrt_snprintf(char* out, size_t count, const char* fmt, ...)
{
	va_list ap;
	va_start(ap, fmt);
	int ret = g_common(LEGACY_VSPRINTF_NULL_TERMINATION, out, count, fmt, NULL, ap);
	va_end(ap);
	return ret < 0 ? -1 : ret;
}

/* The same calls to the UCRT's _snprintf, when it is there. */
static void test_against_ucrt(void)
{
	HMODULE dll = LoadLibraryA("ucrtbase.dll");
	g_common = dll ? (common_vsprintf_t)GetProcAddress(dll, "__stdio_common_vsprintf") : NULL;
	if (!g_common) {
		printf("  (no ucrtbase.dll: UCRT comparison skipped)\n");
		return;
	}
	static const struct { size_t count; const char* text; } cases[] = {
		{ 13, "0000000000000" }, { 12, "0000000000000" }, { 14, "0000000000000" },
		{ 0, "abc" }, { 1, "" }, { 5, "abcdefgh" },
	};
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		char a[32], b[32];
		memset(a, GUARD, 32);
		memset(b, GUARD, 32);
		int ra = w2k_snprintf(a, cases[i].count, "%s", cases[i].text);
		int rb = ucrt_snprintf(b, cases[i].count, "%s", cases[i].text);
		char what[64];
		snprintf(what, sizeof(what), "same as UCRT: count %u, \"%s\"",
			(unsigned)cases[i].count, cases[i].text);
		check(ra == rb && !memcmp(a, b, 32), what);
	}
	/* The one float format of DiscImageCreator: "%.2f" of a WORD / 100
	   (NominalRecordingSpeed, outputScsiCmdLogforDVD.cpp). All 65536. */
	int differ = 0;
	for (unsigned n = 0; n <= 0xFFFF; n++) {
		char a[32] = {}, b[32] = {};
		w2k_snprintf(a, sizeof(a), "%.2f", (double)n / 100);
		ucrt_snprintf(b, sizeof(b), "%.2f", (double)n / 100);
		if (strcmp(a, b) && differ++ < 3) {
			printf("  %%.2f of %u / 100: ours %s, UCRT %s\n", n, a, b);
		}
	}
	check(differ == 0, "%.2f of WORD / 100 as the UCRT, all values");
	/* Where they do differ: an exact binary tie. MinGW rounds it to even,
	   the UCRT away from zero. DiscImageCreator never prints one. */
	char a[32] = {}, b[32] = {};
	w2k_snprintf(a, sizeof(a), "%.2f", 1.125);
	ucrt_snprintf(b, sizeof(b), "%.2f", 1.125);
	printf("  (exact tie, not used by DiscImageCreator: %%.2f of 1.125 is %s here, %s in the UCRT)\n", a, b);
}

int main(void)
{
	test_narrow();
	test_wide();
	test_against_ucrt();
	printf("snprintf: %d checked, %d failed\n", g_checked, g_fail);
	return g_fail != 0;
}
