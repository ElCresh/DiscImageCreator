/* Structure layout of the official build, checked at compile time.
 *
 * Every structure that DiscImageCreator sends to the drive, receives from
 * it or from DeviceIoControl (WDK scsi.h, ntddcdrm.h, ntddmmc.h,
 * ntddcdvd.h, ntddscsi.h, winioctl.h) and every structure of its own
 * struct.h must have here the size, the member offsets and the bit-field
 * positions that MSVC gives them in the official 32-bit build. A wrong
 * guess about MinGW's layout stops the build.
 *
 * The numbers are not written by hand: they come from MSVC itself (cl.exe
 * /d1reportAllClassLayout, 32-bit) compiling DiscImageCreator's stdafx.h and
 * struct.h, with the WDK 7600 text of scsi.h, ntddcdrm.h and ntddmmc.h (the
 * copies in DiscImageCreator/_linux) and the Windows SDK for the rest, at
 * _WIN32_WINNT 0x0601 as the official build. How, and which structures,
 * in w2k/layout/README.txt; w2k/layout/gen_layout.py writes layout_check.inc.
 * Types that DiscImageCreator declares inside functions are copied, verbatim,
 * into w2k/layout/local_types.h (namespace w2k_local).
 *
 * Bit-fields: a byte image with only the bits MSVC gives the field must read
 * back as all ones, with only its lowest bit as 1, and the complement as 0
 * (__builtin_bit_cast, so at compile time). A structure that contains a
 * union cannot go through __builtin_bit_cast at compile time: those few are
 * in layout_check_rt.inc and checked by w2k/layout_rt.cpp, which `make check`
 * runs.
 */
#include <stddef.h>
#include "struct.h"
#include "layout/local_types.h"

template <size_t N> struct W2kBytes { unsigned char b[N]; };

template <class T, class Get>
constexpr bool w2k_bits(size_t off, unsigned start, unsigned n, Get get)
{
	const size_t bit = off * 8 + start;
	const unsigned long long all = n >= 64 ? ~0ULL : (1ULL << n) - 1;
	W2kBytes<sizeof(T)> only{}, low{}, rest{};
	for (size_t i = 0; i < sizeof(T); i++) rest.b[i] = 0xff;
	for (unsigned i = 0; i < n; i++) {
		only.b[(bit + i) / 8] |= (unsigned char)(1u << ((bit + i) % 8));
		rest.b[(bit + i) / 8] &= (unsigned char)~(1u << ((bit + i) % 8));
	}
	low.b[bit / 8] = (unsigned char)(1u << (bit % 8));
	return (get(__builtin_bit_cast(T, only)) & all) == all
		&& (get(__builtin_bit_cast(T, low)) & all) == 1
		&& get(__builtin_bit_cast(T, rest)) == 0;
}

#define W2K_SIZE(T, n) \
	static_assert(sizeof(T) == (n), "sizeof(" #T ") is not " #n " as in MSVC")
#define W2K_OFF(T, m, n) \
	static_assert(offsetof(T, m) == (n), "offsetof(" #T ", " #m ") is not " #n " as in MSVC")
#define W2K_BITS(T, m, off, start, n) \
	static_assert(w2k_bits<T>(off, start, n, [](const T& t) { return (unsigned long long)t.m; }), \
		#T "." #m " is not at byte " #off " bit " #start " (" #n " bits) as in MSVC")

/* Not structures, but the same kind of guess: the official build has the
   64-bit time_t of the UCRT, and DiscImageCreator prints it with %llu
   (Makefile.mingw: __MINGW_USE_VC2005_COMPAT). */
static_assert(sizeof(time_t) == 8, "time_t is not 64 bits as in the official build");

#include "layout_check.inc"
