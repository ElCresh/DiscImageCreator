/* w2k_fprintf and the others (w2k/w2k_printf.c) must write %ls as the UCRT
 * of the official build does: each wide character converted in the current
 * locale, the call stopped at the first one that cannot be (what came before
 * stays, the result is -1), precision and width in wide characters, and the
 * ".UTF8" locale that the msvcrt.dll of Windows 2000 lacks.
 * The expectations below were measured against ucrtbase.dll on Windows 11
 * and hold everywhere; where ucrtbase.dll is there, a table of cases also
 * goes to its fprintf and _snprintf and must give the same bytes and results.
 * `make -f Makefile.mingw test` runs it.
 */
#include <windows.h>
#include <errno.h>
#include <locale.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "w2k_compat.h"

#define TMP "printf_test.tmp"

static int g_fail, g_checked;

static void check(int ok, const char* what)
{
	g_checked++;
	if (!ok) {
		g_fail++;
		printf("  FAIL: %s\n", what);
	}
}

static int read_file(const char* name, char* buf, int size)
{
	FILE* f = fopen(name, "rb");
	if (!f) {
		return -1;
	}
	int n = (int)fread(buf, 1, (size_t)size, f);
	fclose(f);
	return n;
}

static void show(const char* tag, const char* p, int n)
{
	printf("    %s [%d] \"", tag, n);
	for (int i = 0; i < n; i++) {
		unsigned char c = (unsigned char)p[i];
		if (c >= 32 && c < 127 && c != '\\') putchar(c);
		else printf("\\x%02X", c);
	}
	printf("\"\n");
}

/* ours: the format into a fresh file (binary), its bytes and result */
static int ours(char* out, int* n, int* err, const char* fmt, ...)
{
	FILE* f = fopen(TMP, "wb");
	va_list ap;
	va_start(ap, fmt);
	errno = 0;
	int r = w2k_vfprintf(f, fmt, ap);
	*err = errno;
	va_end(ap);
	fclose(f);
	*n = read_file(TMP, out, 1024);
	return r;
}

static void expect(const char* what, const char* want, int want_len, int want_ret,
	const char* got, int got_len, int got_ret)
{
	int ok = got_ret == want_ret && got_len == want_len && !memcmp(got, want, (size_t)want_len);
	check(ok, what);
	if (!ok) {
		printf("    want ret %d, got %d\n", want_ret, got_ret);
		show("want", want, want_len);
		show("got ", got, got_len);
	}
}

#define EXPECT(what, want, want_ret, ...) do { \
	char got_[1024]; int n_, e_; \
	int r_ = ours(got_, &n_, &e_, __VA_ARGS__); \
	expect(what, want, (int)sizeof(want) - 1, want_ret, got_, n_, r_); \
	if (want_ret == -1) check(e_ == EILSEQ, what " (errno EILSEQ)"); \
} while (0)

/* ---- the Joliet volume descriptor of the real disc ---- */

/* Bytes 190-811 of the Joliet supplementary volume descriptor (LBA 17) of
   the DVD of the gate (technet-dvd1): the identifiers in UCS-2 big endian,
   padded with U+0020, the three file identifiers all U+0020. */
static void joliet_svd(unsigned char* buf)
{
	static const struct { int ofs; const char* text; } ids[] = {
		{ 190, "VISTA_CTP_5270" },
		{ 318, "Microsoft Corporation" },
		{ 446, "Microsoft Corporation, One Microsoft Way, Redmond WA 98052" },
		{ 574, "CDIMAGE 2.52 (03/09/2004 TM)" },
	};
	memset(buf, 0, 2048);
	for (int i = 190; i < 812; i += 2) {
		buf[i] = 0x00;
		buf[i + 1] = 0x20;
	}
	for (size_t k = 0; k < sizeof(ids) / sizeof(ids[0]); k++) {
		for (int i = 0; ids[k].text[i]; i++) {
			buf[ids[k].ofs + i * 2] = 0;
			buf[ids[k].ofs + i * 2 + 1] = (unsigned char)ids[k].text[i];
		}
	}
}

#define JOLIET_FORMAT \
	"\t                        Volume Set Identifier: %.64ls\n" \
	"\t                         Publisher Identifier: %.64ls\n" \
	"\t                     Data Preparer Identifier: %.64ls\n" \
	"\t                       Application Identifier: %.64ls\n" \
	"\t                    Copyright File Identifier: %.18ls\n" \
	"\t                     Abstract File Identifier: %.18ls\n" \
	"\t                Bibliographic File Identifier: %.18ls\n"

/* The fprintf of OutputFsVolumeDescriptorDetail (outputFileSystem.cpp),
   with its WCHARs built as DIC builds them. */
static int joliet_fprintf(FILE* f, const unsigned char* lpBuf)
{
	wchar_t lpWBuf[256] = {0};
	for (int i = 0, j = 190; i < 256; i++, j += 2) {
		lpWBuf[i] = (wchar_t)((lpBuf[j] << 8) | (lpBuf[j + 1]));
	}
	wchar_t lpWBufCopyright[18] = {0};
	for (int i = 0, j = 702; i < 18; i++, j += 2) {
		lpWBufCopyright[i] = (wchar_t)((lpBuf[j] << 8) | (lpBuf[j + 1]));
	}
	wchar_t lpWBufAbstract[18] = {0};
	for (int i = 0, j = 739; i < 18; i++, j += 2) {
		lpWBufAbstract[i] = (wchar_t)((lpBuf[j] << 8) | (lpBuf[j + 1]));
	}
	wchar_t lpWBufBibliographic[18] = {0};
	for (int i = 0, j = 776; i < 18; i++, j += 2) {
		lpWBufBibliographic[i] = (wchar_t)((lpBuf[j] << 8) | (lpBuf[j + 1]));
	}
	return w2k_fprintf(f, JOLIET_FORMAT
		, &lpWBuf, &lpWBuf[64], &lpWBuf[128], &lpWBuf[192], &lpWBufCopyright, &lpWBufAbstract, &lpWBufBibliographic);
}

static void put_padded(char** p, const char* label, const char* text, int width)
{
	*p += sprintf(*p, "%s%s%*s", label, text, width - (int)strlen(text), "");
}

static void test_joliet(void)
{
	static unsigned char svd[2048];
	joliet_svd(svd);
	/* DVD01_volDesc.txt of the official build, lines 63-68, up to where its
	   fprintf stopped (text mode: CR LF) */
	char want[1024], * p = want;
	put_padded(&p, "\t                        Volume Set Identifier: ", "VISTA_CTP_5270", 64);
	p += sprintf(p, "\r\n");
	put_padded(&p, "\t                         Publisher Identifier: ", "Microsoft Corporation", 64);
	p += sprintf(p, "\r\n");
	put_padded(&p, "\t                     Data Preparer Identifier: ",
		"Microsoft Corporation, One Microsoft Way, Redmond WA 98052", 64);
	p += sprintf(p, "\r\n");
	put_padded(&p, "\t                       Application Identifier: ", "CDIMAGE 2.52 (03/09/2004 TM)", 64);
	p += sprintf(p, "\r\n");
	put_padded(&p, "\t                    Copyright File Identifier: ", "", 18);
	p += sprintf(p, "\r\n");
	p += sprintf(p, "\t                     Abstract File Identifier: ");
	/* the next fprintf of DIC, which goes on the same line */
	const char* next = "\t                Volume Creation Date and Time: 2006-01-08T16:00:00.00-08:00\r\n";
	p += sprintf(p, "%s", next);
	check(p - want == 572 + 78, "Joliet: expectation is 572 + 78 bytes as in the official log");

	w2k_setlocale(LC_ALL, "C");
	FILE* f = fopen(TMP, "w"); /* text mode, as DIC opens its logs */
	int r = joliet_fprintf(f, svd);
	w2k_fprintf(f, "\t                Volume Creation Date and Time: %s\n", "2006-01-08T16:00:00.00-08:00");
	fclose(f);
	char got[1024];
	int n = read_file(TMP, got, sizeof(got));
	expect("Joliet, \"C\" locale: stops at U+2000 of the Abstract File Identifier, as the official log",
		want, (int)(p - want), 1, got, n, r == -1 ? 1 : r);

	if (GetACP() == 1252) {
		/* after setlocale(LC_ALL, "") U+2000 is a space in 1252 (best fit) */
		w2k_setlocale(LC_ALL, "");
		f = fopen(TMP, "w");
		r = joliet_fprintf(f, svd);
		fclose(f);
		n = read_file(TMP, got, sizeof(got));
		char want2[1024];
		memcpy(want2, want, 572 - 1);
		int m = 572 - 1;
		m += sprintf(want2 + m, " %18s\r\n\t                Bibliographic File Identifier: %18s\r\n", "", "");
		expect("Joliet, cp1252 locale: U+2000 written as spaces, nothing lost",
			want2, m, m - 7, got, n, r);
		w2k_setlocale(LC_ALL, "C");
	}
	else {
		printf("  (ANSI code page %u, not 1252: cp1252 Joliet check skipped)\n", GetACP());
	}
	remove(TMP);
}

/* ---- the rules, measured on ucrtbase.dll ---- */

static void test_rules(void)
{
	w2k_setlocale(LC_ALL, "C");
	EXPECT("C: the call stops at U+2000, what came before stays", "pre[ab", -1,
		"pre[%ls]post\n", L"ab\x2000" L"cd");
	EXPECT("C: earlier conversions stay", "A:xy|B:", -1, "A:%ls|B:%ls|C\n", L"xy", L"\x2000\x2000");
	EXPECT("C: U+0080-U+00FF are bytes", "[a\x80\x9F\xA0\xFF]\n", 8, "[%ls]\n", L"a\x80\x9f\xa0\xff");
	EXPECT("C: right-justified padding comes first", "[    ", -1, "[%5ls]x\n", L"\x3042");
	EXPECT("C: width counts wide characters", "[    \xE9][\xE9    ]\n", 15, "[%5ls][%-5ls]\n", L"\xe9", L"\xe9");
	EXPECT("C: precision 0 converts nothing", "[]x\n", 4, "[%.0ls]x\n", L"\x2000");
	EXPECT("C: %S and %ws are wide strings, %hs narrow", "[\xE9][\xE9][\xE9]\n", 10,
		"[%S][%ws][%hs]\n", L"\xe9", L"\xe9", "\xe9");
	EXPECT("NULL is (null)", "[(null)]\n", 9, "[%ls]\n", (wchar_t*)NULL);
	EXPECT("other conversions in a wide format", "-3 [ok] s 1234567890123 z ff  3.14|%|  7|ab\n", 44,
		"%d [%ls] %s %llu %c %x %5.2f|%%|%*zu|%.*s\n", -3, L"ok", "s", 1234567890123ULL, 'z', 255u,
		3.14159, 3, (size_t)7, 2, "abc");
	EXPECT("a format without %ls goes to MinGW's printf", "18446744073709551615 7\n", 23,
		"%llu %zu\n", 18446744073709551615ULL, (size_t)7);

	w2k_setlocale(LC_ALL, ".UTF8");
	EXPECT("UTF-8: U+2000 is E2 80 80", "pre[ab\xE2\x80\x80" "cd]post\n", 17, "pre[%ls]post\n", L"ab\x2000" L"cd");
	EXPECT("UTF-8: precision counts wide characters", "[\xC3\xA9\xC3\xA9]\n", 7, "[%.2ls]\n", L"\xe9\xe9\xe9");
	EXPECT("UTF-8: width counts wide characters", "[    \xC3\xA9]\n", 9, "[%5ls]\n", L"\xe9");
	EXPECT("UTF-8: a surrogate pair is joined", "[\xF0\x9F\x98\x80!]\n", 8, "[%ls]\n", L"\xd83d\xde00!");
	EXPECT("UTF-8: the pair counts 2 in width", "[   \xF0\x9F\x98\x80]x\n", 11, "[%5ls]x\n", L"\xd83d\xde00");
	EXPECT("UTF-8: a high surrogate cut by the precision writes nothing", "[]x\n", 4, "[%.1ls]x\n", L"\xd83d\xde00");
	EXPECT("UTF-8: a high surrogate at the end writes nothing", "[a]x\n", 5, "[%ls]x\n", L"a\xd83d");
	EXPECT("UTF-8: a lone low surrogate stops the call", "[a]", -1, "[%ls]%ls\n", L"a\xd83d", L"\xde00");
	EXPECT("UTF-8: a high surrogate before another stops the call", "[", -1, "[%ls]x\n", L"\xd83d\xd83d\xde00");
	EXPECT("UTF-8: U+FFFE, U+FFFF and U+10FFFF", "[\xEF\xBF\xBE\xEF\xBF\xBF\xF4\x8F\xBF\xBF]\n", 13,
		"[%ls]\n", L"\xfffe\xffff\xdbff\xdfff");

	if (GetACP() == 1252) {
		w2k_setlocale(LC_ALL, "");
		EXPECT("cp1252: best fit (U+0100 -> A, U+2000 -> space)", "[\x8C\x80" "A\x96 ]\n", 8,
			"[%ls]\n", L"\x0152\x20ac\x0100\x2013\x2000");
		EXPECT("cp1252: U+0080 has no mapping and stops the call", "[a", -1, "[%ls]\n", L"a\x80");
		EXPECT("cp1252: U+3042 stops the call", "[", -1, "[%.1ls]\n", L"\x3042\x3042");
	}

	/* the exFAT window of DIC: ".UTF8", then "" */
	w2k_setlocale(LC_ALL, "C");
	w2k_setlocale(LC_ALL, ".UTF8");
	w2k_setlocale(LC_ALL, "");
	if (GetACP() == 1252) {
		EXPECT("\"\" after \".UTF8\" is the ANSI code page again", "[\xE9]\n", 4, "[%ls]\n", L"\xe9");
	}
	w2k_setlocale(LC_ALL, "C");
	EXPECT("\"C\" again", "[\xE9]\n", 4, "[%ls]\n", L"\xe9");
}

/* _snprintf with a %ls: Microsoft's count rules, and the text up to the
   character that stops the call, then a NUL when there is room. */
static int ours_sn(char* buf, size_t count, const char* fmt, ...)
{
	va_list ap;
	memset(buf, '#', 32);
	va_start(ap, fmt);
	int r = w2k_vsnprintf(buf, count, fmt, ap);
	va_end(ap);
	return r;
}

static void test_snprintf(void)
{
	char b[32];
	w2k_setlocale(LC_ALL, "C");
	int r = ours_sn(b, 32, "pre[%ls]post", L"ab\x2000" L"cd");
	check(r == -1 && !memcmp(b, "pre[ab\0#", 8), "_snprintf: stops, NUL after what came before");
	r = ours_sn(b, 5, "pre[%ls]", L"ab\x2000");
	check(r == -1 && !memcmp(b, "pre[a#", 6), "_snprintf: stops, count 5: no NUL");
	r = ours_sn(b, 6, "pre[%ls]", L"ab\x2000");
	check(r == -1 && !memcmp(b, "pre[ab#", 7), "_snprintf: stops, count 6: no NUL");
	r = ours_sn(b, 7, "pre[%ls]", L"ab\x2000");
	check(r == -1 && !memcmp(b, "pre[ab\0#", 8), "_snprintf: stops, count 7: NUL");
	r = ours_sn(b, 32, "[%ls]", L"\xe9\xe9");
	check(r == 4 && !memcmp(b, "[\xE9\xE9]\0", 5), "_snprintf: %ls converted");
	r = ours_sn(b, 4, "[%ls]", L"\xe9\xe9");
	check(r == 4 && !memcmp(b, "[\xE9\xE9]#", 5), "_snprintf: %ls exact fit, no NUL");
}

/* ---- the same calls to the UCRT, when it is there ---- */

typedef int (__cdecl *vfprintf_t)(unsigned long long, FILE*, const char*, void*, va_list);
typedef int (__cdecl *vsprintf_t)(unsigned long long, char*, size_t, const char*, void*, va_list);
typedef char* (__cdecl *setlocale_t)(int, const char*);
typedef FILE* (__cdecl *fopen_t)(const char*, const char*);
typedef int (__cdecl *fclose_t)(FILE*);
static vfprintf_t U_vfprintf;
static vsprintf_t U_vsprintf;
static setlocale_t U_setlocale;
static fopen_t U_fopen;
static fclose_t U_fclose;
#define LEGACY_VSPRINTF_NULL_TERMINATION 1ULL

static int ucrt_file(char* out, int* n, const char* fmt, va_list ap)
{
	FILE* f = U_fopen(TMP, "wb");
	int r = U_vfprintf(0, f, fmt, NULL, ap);
	U_fclose(f);
	*n = read_file(TMP, out, 1024);
	return r;
}

static int ours_file(char* out, int* n, const char* fmt, va_list ap)
{
	FILE* f = fopen(TMP, "wb");
	int r = w2k_vfprintf(f, fmt, ap);
	fclose(f);
	*n = read_file(TMP, out, 1024);
	return r;
}

/* fprintf and _snprintf (counts 4 and 64) through both, same results */
static void same(const char* loc, const char* fmt, ...)
{
	char what[160];
	snprintf(what, sizeof(what), "same as UCRT in \"%s\": %s", loc, fmt);
	char a[1024], b[1024];
	int na, nb;
	va_list ap, ap2;
	va_start(ap, fmt);
	va_copy(ap2, ap);
	int ra = ours_file(a, &na, fmt, ap);
	int rb = ucrt_file(b, &nb, fmt, ap2);
	va_end(ap2);
	expect(what, b, nb, rb, a, na, ra);
	size_t counts[] = { 4, 64 };
	for (int k = 0; k < 2; k++) {
		char sa[80], sb[80];
		memset(sa, '#', sizeof(sa));
		memset(sb, '#', sizeof(sb));
		va_copy(ap2, ap);
		ra = w2k_vsnprintf(sa, counts[k], fmt, ap2);
		va_end(ap2);
		va_copy(ap2, ap);
		rb = U_vsprintf(LEGACY_VSPRINTF_NULL_TERMINATION, sb, counts[k], fmt, NULL, ap2);
		va_end(ap2);
		rb = rb < 0 ? -1 : rb;
		char w2[200];
		snprintf(w2, sizeof(w2), "%s (_snprintf, count %u)", what, (unsigned)counts[k]);
		expect(w2, sb, sizeof(sb), rb, sa, sizeof(sa), ra);
	}
	va_end(ap);
}

static void test_against_ucrt(void)
{
	HMODULE dll = LoadLibraryA("ucrtbase.dll");
	if (dll) {
		U_vfprintf = (vfprintf_t)GetProcAddress(dll, "__stdio_common_vfprintf");
		U_vsprintf = (vsprintf_t)GetProcAddress(dll, "__stdio_common_vsprintf");
		U_setlocale = (setlocale_t)GetProcAddress(dll, "setlocale");
		U_fopen = (fopen_t)GetProcAddress(dll, "fopen");
		U_fclose = (fclose_t)GetProcAddress(dll, "fclose");
	}
	if (!U_vfprintf || !U_vsprintf || !U_setlocale || !U_fopen || !U_fclose) {
		printf("  (no ucrtbase.dll: UCRT comparison skipped)\n");
		return;
	}
	static const char* locales[] = { "C", "", ".UTF8", "C" };
	static unsigned char svd[2048];
	joliet_svd(svd);
	for (int L = 0; L < 4; L++) {
		const char* loc = locales[L];
		U_setlocale(LC_ALL, loc);
		w2k_setlocale(LC_ALL, loc);
		same(loc, "pre[%ls]post\n", L"ab\x2000" L"cd");
		same(loc, "A:%ls|B:%ls|C\n", L"xy", L"\x2000\x2000");
		same(loc, "pre[%.18ls]post %d\n", L"\x2000\x2000\x2000", 5);
		same(loc, "[%.2ls][%.3ls]\n", L"\xe9\xe9\xe9", L"\xe9\xe9\xe9");
		same(loc, "[%.1ls]\n", L"\x3042\x3042");
		same(loc, "[%5ls][%-5ls]\n", L"\xe9", L"\xe9");
		same(loc, "[%5ls]x\n", L"a\x2000");
		same(loc, "[%-5ls]x\n", L"a\x2000");
		same(loc, "[%ls]\n", L"\x0152\x20ac\x0100\x2013");
		same(loc, "[%ls]\n", L"a\x80\x9f\xa0\xff");
		same(loc, "[%ls]\n", L"\xd83d\xde00!");
		same(loc, "[%.1ls]x\n", L"\xd83d\xde00");
		same(loc, "[%ls]x\n", L"a\xd83d");
		same(loc, "[%ls]%ls\n", L"a\xd83d", L"\xde00");
		same(loc, "[%ls]x\n", L"\xd83d\xd83d\xde00");
		same(loc, "[%ls]x\n", L"\xdc00");
		same(loc, "[%ls]\n", L"\xfffe\xffff\xfffd");
		same(loc, "[%ls]\n", (wchar_t*)NULL);
		same(loc, "[%S][%ws][%hs]\n", L"\xe9", L"\xe9", "\xe9");
		same(loc, "%s\t String: %ls - %d\n", "\t", L"Caf\xe9", 7);
		same(loc, "%d [%ls] %s %llu %c %x\n", -3, L"ok", "s", 1234567890123ULL, 'z', 255u);
		/* the Joliet fprintf of DIC, with its identifiers built as DIC does */
		wchar_t wbuf[256], copy[18], abstract[18], biblio[18];
		for (int i = 0, j = 190; i < 256; i++, j += 2) {
			wbuf[i] = (wchar_t)((svd[j] << 8) | svd[j + 1]);
		}
		for (int i = 0; i < 18; i++) {
			copy[i] = (wchar_t)((svd[702 + i * 2] << 8) | svd[703 + i * 2]);
			abstract[i] = (wchar_t)((svd[739 + i * 2] << 8) | svd[740 + i * 2]);
			biblio[i] = (wchar_t)((svd[776 + i * 2] << 8) | svd[777 + i * 2]);
		}
		same(loc, JOLIET_FORMAT, wbuf, &wbuf[64], &wbuf[128], &wbuf[192], copy, abstract, biblio);
	}
	U_setlocale(LC_ALL, "C");
	w2k_setlocale(LC_ALL, "C");
	remove(TMP);
}

int main(void)
{
	test_joliet();
	test_rules();
	test_snprintf();
	test_against_ucrt();
	printf("printf: %d checked, %d failed\n", g_checked, g_fail);
	return g_fail != 0;
}
