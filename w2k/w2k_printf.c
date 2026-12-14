/*
 * printf and fprintf with the UCRT's handling of wide strings in narrow
 * output (%ls, %ws, %S), and setlocale with the UCRT's ".UTF8".
 *
 * What the UCRT of the official build does (measured on Windows 11 against
 * ucrtbase.dll, w2k/test/printf_test.c):
 * - each wide character of a %ls is converted on its own in the current
 *   locale and written at once. When one cannot be converted the call stops:
 *   what it wrote so far stays (in the FILE, or in the buffer followed by a
 *   NUL when there is room), the rest of the format is dropped and the
 *   result is -1 (errno EILSEQ). In a Joliet volume descriptor DIC reads
 *   the Abstract File Identifier from an odd offset, gets U+2000 and loses
 *   the rest of that fprintf.
 * - precision and width count wide characters, not bytes.
 * - "C" locale: U+0000-U+00FF become that byte, the rest fails.
 *   A code page locale (setlocale(LC_ALL, ""), e.g. Italian_Italy.1252):
 *   WideCharToMultiByte without WC_NO_BEST_FIT_CHARS, failing only when the
 *   default character was used (so U+2000 becomes a space in 1252).
 *   ".UTF8": UTF-8; a surrogate pair is joined, a lone low surrogate or a
 *   high one followed by anything else fails, a high one at the end of the
 *   string (or of the precision) writes nothing and does not fail.
 * - a NULL string prints "(null)".
 *
 * MinGW's printf converts with the C runtime instead and goes on after a
 * character it cannot convert. So a format with a wide string conversion is
 * done here, piece by piece: every other conversion still goes to MinGW's
 * printf (C99 formats), on its own, with its own arguments. A format without
 * one goes straight to MinGW's printf, as before.
 *
 * The msvcrt.dll of Windows 2000 has no ".UTF8" locale: setlocale fails and
 * leaves the locale as it was. w2k_setlocale then keeps UTF-8 for the wide
 * conversions here (the only thing DIC prints in its ".UTF8" window,
 * OutputFsExFATDirectoryEntry0xc1); the rest of the C runtime (LC_NUMERIC,
 * LC_CTYPE of msvcrt) stays in the previous locale.
 */
#include <windows.h>
#include <errno.h>
#include <limits.h>
#include <locale.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <wchar.h>
#include "w2k_compat.h"

int __cdecl __mingw_vfprintf(FILE*, const char*, va_list);
int __cdecl __mingw_snprintf(char*, size_t, const char*, ...);

#undef setlocale

/* ---- the code page of the wide conversions ---- */

#define CP_C_LOCALE 0 /* "C": bytes 0-255 */

static UINT g_cp = CP_C_LOCALE;

static int has_utf8_name(const char* name)
{
	const char* dot = strrchr(name, '.');
	return dot && (!_stricmp(dot + 1, "utf8") || !_stricmp(dot + 1, "utf-8"));
}

/* The LC_CTYPE code page of a locale name as setlocale returns it:
   "C", "Italian_Italy.1252", "English_United States.utf8", "...ACP". */
static UINT cp_of_name(const char* name)
{
	if (!name || !strcmp(name, "C") || !strcmp(name, "POSIX")) {
		return CP_C_LOCALE;
	}
	if (has_utf8_name(name)) {
		return CP_UTF8;
	}
	const char* dot = strrchr(name, '.');
	if (!dot) {
		return GetACP();
	}
	if (!_stricmp(dot + 1, "ACP")) {
		return GetACP();
	}
	if (!_stricmp(dot + 1, "OCP")) {
		return GetOEMCP();
	}
	UINT cp = (UINT)strtoul(dot + 1, NULL, 10);
	return cp ? cp : GetACP();
}

char* w2k_setlocale(int category, const char* locale)
{
	char* ret = setlocale(category, locale);
	if (!locale || (category != LC_ALL && category != LC_CTYPE)) {
		return ret;
	}
	if (ret) {
		g_cp = cp_of_name(setlocale(LC_CTYPE, NULL));
	}
	else if (has_utf8_name(locale)) {
		/* Windows 2000: no UTF-8 locale in msvcrt.dll, the UCRT has it */
		g_cp = CP_UTF8;
		static char utf8_name[] = ".UTF8";
		ret = utf8_name;
	}
	return ret;
}

/* ---- where the text goes: a FILE or a growing buffer ---- */

typedef struct {
	FILE* file;
	char* buf;
	size_t len, cap;
	int count; /* characters written */
	int error; /* the FILE refused them */
} sink_t;

static void sink_put(sink_t* s, const char* p, size_t n)
{
	if (!n || s->error) {
		return;
	}
	if (s->file) {
		if (fwrite(p, 1, n, s->file) != n) {
			s->error = 1;
			return;
		}
	}
	else {
		if (s->len + n + 1 > s->cap) {
			size_t cap = (s->len + n + 1) * 2;
			char* b = (char*)realloc(s->buf, cap);
			if (!b) {
				s->error = 1;
				return;
			}
			s->buf = b;
			s->cap = cap;
		}
		memcpy(s->buf + s->len, p, n);
		s->len += n;
		s->buf[s->len] = 0;
	}
	s->count += (int)n;
}

static void sink_pad(sink_t* s, int n)
{
	for (; n > 0; n--) {
		sink_put(s, " ", 1);
	}
}

/* ---- one wide character, as the UCRT converts it ---- */

/* Bytes written to out (at most 4), 0 for a pending high surrogate, -1 when
   it cannot be converted. *high carries a high surrogate between calls. */
static int utf8_of(wchar_t c, wchar_t* high, char* out)
{
	unsigned u = c;
	if (*high) {
		if (u < 0xDC00 || u > 0xDFFF) {
			return -1;
		}
		u = 0x10000 + ((*high - 0xD800u) << 10) + (u - 0xDC00u);
		*high = 0;
		out[0] = (char)(0xF0 | (u >> 18));
		out[1] = (char)(0x80 | ((u >> 12) & 0x3F));
		out[2] = (char)(0x80 | ((u >> 6) & 0x3F));
		out[3] = (char)(0x80 | (u & 0x3F));
		return 4;
	}
	if (u >= 0xD800 && u <= 0xDBFF) {
		*high = c;
		return 0;
	}
	if (u >= 0xDC00 && u <= 0xDFFF) {
		return -1;
	}
	if (u < 0x80) {
		out[0] = (char)u;
		return 1;
	}
	if (u < 0x800) {
		out[0] = (char)(0xC0 | (u >> 6));
		out[1] = (char)(0x80 | (u & 0x3F));
		return 2;
	}
	out[0] = (char)(0xE0 | (u >> 12));
	out[1] = (char)(0x80 | ((u >> 6) & 0x3F));
	out[2] = (char)(0x80 | (u & 0x3F));
	return 3;
}

static int mb_of(wchar_t c, wchar_t* high, char* out)
{
	if (g_cp == CP_UTF8) {
		return utf8_of(c, high, out);
	}
	if (g_cp == CP_C_LOCALE) {
		if ((unsigned)c > 0xFF) {
			return -1;
		}
		out[0] = (char)c;
		return 1;
	}
	BOOL defused = FALSE;
	int n = WideCharToMultiByte(g_cp, 0, &c, 1, out, 4, NULL, &defused);
	return n <= 0 || defused ? -1 : n;
}

/* ---- the format ---- */

typedef struct {
	const char* start; /* the '%' */
	const char* end;   /* past the conversion character */
	char flags[8];
	int width, prec;   /* -1: none */
	int width_star, prec_star;
	char len[4];       /* "", "h", "hh", "l", "ll", "L", "I64", ... */
	char conv;
} spec_t;

/* Parses the conversion at p (just past '%'). */
static const char* parse_spec(const char* p, spec_t* sp)
{
	size_t nf = 0;
	memset(sp, 0, sizeof(*sp));
	sp->width = sp->prec = -1;
	while (*p && strchr("-+ #0", *p)) {
		if (nf < sizeof(sp->flags) - 1) {
			sp->flags[nf++] = *p;
		}
		p++;
	}
	if (*p == '*') {
		sp->width_star = 1;
		p++;
	}
	else if (*p >= '0' && *p <= '9') {
		sp->width = (int)strtol(p, (char**)&p, 10);
	}
	if (*p == '.') {
		p++;
		if (*p == '*') {
			sp->prec_star = 1;
			p++;
		}
		else {
			sp->prec = (int)strtol(p, (char**)&p, 10);
		}
	}
	if (!strncmp(p, "I64", 3) || !strncmp(p, "I32", 3)) {
		memcpy(sp->len, p, 3);
		p += 3;
	}
	else if (!strncmp(p, "hh", 2) || !strncmp(p, "ll", 2)) {
		memcpy(sp->len, p, 2);
		p += 2;
	}
	else if (*p && strchr("hlLjztwIq", *p)) {
		sp->len[0] = *p++;
	}
	sp->conv = *p;
	return *p ? p + 1 : p;
}

static int is_wide_string(const spec_t* sp)
{
	return (sp->conv == 's' && (sp->len[0] == 'l' || sp->len[0] == 'w') && !sp->len[1])
		|| (sp->conv == 'S' && sp->len[0] != 'h');
}

/* Does the format have a %ls, %ws or %S? */
int w2k_format_has_wide(const char* format)
{
	for (const char* p = format; *p; ) {
		if (*p++ != '%') {
			continue;
		}
		spec_t sp;
		p = parse_spec(p, &sp);
		if (is_wide_string(&sp)) {
			return 1;
		}
	}
	return 0;
}

/* A wide string as the UCRT writes it in narrow output; 0, or -1 when a
   character cannot be converted (the call stops there). */
static int put_wide(sink_t* s, int width, int prec, int left, const wchar_t* w)
{
	if (!w) {
		static const char null_text[] = "(null)";
		int n = prec >= 0 && prec < 6 ? prec : 6;
		if (!left) sink_pad(s, width - n);
		sink_put(s, null_text, (size_t)n);
		if (left) sink_pad(s, width - n);
		return 0;
	}
	int n = 0;
	while ((prec < 0 || n < prec) && w[n]) {
		n++;
	}
	if (!left) {
		sink_pad(s, width - n);
	}
	wchar_t high = 0;
	for (int i = 0; i < n; i++) {
		char mb[8];
		int k = mb_of(w[i], &high, mb);
		if (k < 0) {
			return -1;
		}
		sink_put(s, mb, (size_t)k);
	}
	if (left) {
		sink_pad(s, width - n);
	}
	return 0;
}

/* One conversion that is not a wide string: MinGW's printf, with the
   argument fetched here by its type. */
static void put_other(sink_t* s, const spec_t* sp, int width, int prec, int left, va_list* ap)
{
	char fmt[48];
	char* f = fmt;
	*f++ = '%';
	for (const char* q = sp->flags; *q; q++) {
		if (*q != '-') {
			*f++ = *q;
		}
	}
	if (left) {
		*f++ = '-';
	}
	if (width >= 0) {
		f += sprintf(f, "%d", width);
	}
	if (prec >= 0) {
		f += sprintf(f, ".%d", prec);
	}
	strcpy(f, sp->len);
	f += strlen(sp->len);
	*f++ = sp->conv;
	*f = 0;

	char small[128];
	char* out = small;
	int n = 0;
	const char* L = sp->len;
	int is64 = !strcmp(L, "ll") || !strcmp(L, "I64") || !strcmp(L, "j") || !strcmp(L, "q");
	switch (sp->conv) {
	case 'd': case 'i': case 'u': case 'o': case 'x': case 'X': {
		if (is64) {
			long long v = va_arg(*ap, long long);
			n = __mingw_snprintf(small, sizeof(small), fmt, v);
			if (n >= (int)sizeof(small) && (out = (char*)malloc((size_t)n + 1))) {
				__mingw_snprintf(out, (size_t)n + 1, fmt, v);
			}
		}
		else {
			int v = va_arg(*ap, int); /* int, long, size_t: 32 bits here */
			n = __mingw_snprintf(small, sizeof(small), fmt, v);
			if (n >= (int)sizeof(small) && (out = (char*)malloc((size_t)n + 1))) {
				__mingw_snprintf(out, (size_t)n + 1, fmt, v);
			}
		}
		break;
	}
	case 'c': case 'C': {
		int v = va_arg(*ap, int);
		n = __mingw_snprintf(small, sizeof(small), fmt, v);
		if (n >= (int)sizeof(small) && (out = (char*)malloc((size_t)n + 1))) {
			__mingw_snprintf(out, (size_t)n + 1, fmt, v);
		}
		break;
	}
	case 'e': case 'E': case 'f': case 'F': case 'g': case 'G': case 'a': case 'A': {
		if (L[0] == 'L') {
			long double v = va_arg(*ap, long double);
			n = __mingw_snprintf(small, sizeof(small), fmt, v);
			if (n >= (int)sizeof(small) && (out = (char*)malloc((size_t)n + 1))) {
				__mingw_snprintf(out, (size_t)n + 1, fmt, v);
			}
		}
		else {
			double v = va_arg(*ap, double);
			n = __mingw_snprintf(small, sizeof(small), fmt, v);
			if (n >= (int)sizeof(small) && (out = (char*)malloc((size_t)n + 1))) {
				__mingw_snprintf(out, (size_t)n + 1, fmt, v);
			}
		}
		break;
	}
	case 'n': {
		void* v = va_arg(*ap, void*);
		if (!strcmp(L, "hh")) *(signed char*)v = (signed char)s->count;
		else if (!strcmp(L, "h")) *(short*)v = (short)s->count;
		else if (is64) *(long long*)v = s->count;
		else *(int*)v = s->count;
		return;
	}
	default: { /* s (narrow), p and anything else that takes a pointer */
		void* v = va_arg(*ap, void*);
		n = __mingw_snprintf(small, sizeof(small), fmt, v);
		if (n >= (int)sizeof(small) && (out = (char*)malloc((size_t)n + 1))) {
			__mingw_snprintf(out, (size_t)n + 1, fmt, v);
		}
		break;
	}
	}
	if (n > 0) {
		if (out) {
			sink_put(s, out, (size_t)n);
		}
		else {
			s->error = 1;
		}
	}
	if (out != small) {
		free(out);
	}
}

/* The whole format into the sink; 0, or -1 when a wide character could not
   be converted (what was written before it stays). */
static int format_pieces(sink_t* s, const char* format, va_list ap0)
{
	va_list ap;
	va_copy(ap, ap0);
	const char* p = format;
	int ret = 0;
	while (*p && !s->error) {
		const char* pct = strchr(p, '%');
		if (!pct) {
			sink_put(s, p, strlen(p));
			break;
		}
		sink_put(s, p, (size_t)(pct - p));
		spec_t sp;
		p = parse_spec(pct + 1, &sp);
		if (sp.conv == '%') {
			sink_put(s, "%", 1);
			continue;
		}
		if (!sp.conv) {
			break;
		}
		int width = sp.width, prec = sp.prec;
		int left = strchr(sp.flags, '-') != NULL;
		if (sp.width_star) {
			width = va_arg(ap, int);
			if (width < 0) {
				left = 1;
				width = -width;
			}
		}
		if (sp.prec_star) {
			prec = va_arg(ap, int);
			if (prec < 0) {
				prec = -1;
			}
		}
		if (is_wide_string(&sp)) {
			if (put_wide(s, width, prec, left, va_arg(ap, const wchar_t*)) < 0) {
				ret = -1;
				break;
			}
		}
		else {
			put_other(s, &sp, width, prec, left, &ap);
		}
	}
	va_end(ap);
	return ret;
}

int w2k_vfprintf(FILE* file, const char* format, va_list ap)
{
	if (!w2k_format_has_wide(format)) {
		return __mingw_vfprintf(file, format, ap);
	}
	sink_t s = {0};
	s.file = file;
	if (format_pieces(&s, format, ap) < 0) {
		errno = EILSEQ;
		return -1;
	}
	return s.error ? -1 : s.count;
}

int w2k_fprintf(FILE* file, const char* format, ...)
{
	va_list ap;
	va_start(ap, format);
	int ret = w2k_vfprintf(file, format, ap);
	va_end(ap);
	return ret;
}

int w2k_vprintf(const char* format, va_list ap)
{
	return w2k_vfprintf(stdout, format, ap);
}

int w2k_printf(const char* format, ...)
{
	va_list ap;
	va_start(ap, format);
	int ret = w2k_vfprintf(stdout, format, ap);
	va_end(ap);
	return ret;
}

/* For w2k_vsnprintf: the text of a format with a wide string conversion,
   in a malloc'ed buffer (*out, NUL terminated, *len characters). Returns 0,
   or -1 when a wide character could not be converted (*out then has what
   came before it), or -2 when out of memory. */
int w2k_format_wide(char** out, int* len, const char* format, va_list ap)
{
	sink_t s = {0};
	int ret = format_pieces(&s, format, ap);
	if (s.error) {
		free(s.buf);
		return -2;
	}
	if (!s.buf) {
		s.buf = (char*)calloc(1, 1);
		if (!s.buf) {
			return -2;
		}
	}
	*out = s.buf;
	*len = (int)s.len;
	if (ret < 0) {
		errno = EILSEQ;
	}
	return ret;
}
