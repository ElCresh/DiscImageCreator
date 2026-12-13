/* The bit-fields of layout_check_rt.inc: those of structures with a union,
 * which __builtin_bit_cast cannot read at compile time (layout_check.cpp).
 * Same three tests, at run time with memcpy. `make check` runs it.
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "struct.h"
#include "layout/local_types.h"

static int g_checked, g_wrong;

template <class T, class Get>
static void w2k_rt_bits(const char* what, size_t off, unsigned start, unsigned n, Get get)
{
	const size_t bit = off * 8 + start;
	const unsigned long long all = n >= 64 ? ~0ULL : (1ULL << n) - 1;
	unsigned char only[sizeof(T)] = {}, low[sizeof(T)] = {}, rest[sizeof(T)];
	memset(rest, 0xff, sizeof(rest));
	for (unsigned i = 0; i < n; i++) {
		only[(bit + i) / 8] |= (unsigned char)(1u << ((bit + i) % 8));
		rest[(bit + i) / 8] &= (unsigned char)~(1u << ((bit + i) % 8));
	}
	low[bit / 8] = (unsigned char)(1u << (bit % 8));
	T t;
	bool ok = true;
	memcpy(&t, only, sizeof(T));
	ok = ok && (get(t) & all) == all;
	memcpy(&t, low, sizeof(T));
	ok = ok && (get(t) & all) == 1;
	memcpy(&t, rest, sizeof(T));
	ok = ok && get(t) == 0;
	g_checked++;
	if (!ok) {
		g_wrong++;
		printf("  %s is not at byte %u bit %u (%u bits) as in MSVC\n",
			what, (unsigned)off, start, n);
	}
}

#define W2K_RT_BITS(T, m, off, start, n) \
	w2k_rt_bits<T>(#T "." #m, off, start, n, [](const T& t) { return (unsigned long long)t.m; })

int main()
{
#include "layout_check_rt.inc"
	printf("  layout: %d bit-fields checked at run time, %d wrong\n", g_checked, g_wrong);
	return g_wrong != 0;
}
