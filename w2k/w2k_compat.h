/* What Windows 2000 lacks and DiscImageCreator needs, see w2k_compat.c. */
#pragma once
#include <stddef.h>
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

/* strftime with the C99 conversions %F, %T and %z of the official build's
   UCRT, which the msvcrt.dll of Windows 2000 lacks; the rest is msvcrt's. */
size_t w2k_strftime(char* out, size_t size, const char* format, const struct tm* t);

#ifdef __cplusplus
}
#endif
