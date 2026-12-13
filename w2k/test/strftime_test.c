/* w2k_strftime (w2k/w2k_compat.c) must write what the UCRT of the official
 * build writes for the formats DiscImageCreator uses: "%FT%T%z" for
 * StartTime and EndTime, "%FT%T" for the time stamps in the logs.
 *
 * The expected strings below were written by the UCRT (cl.exe 19.51, /MT,
 * Windows 11) with the same TZ values. Where ucrtbase.dll is there (Windows
 * 10 and later) the test also asks it directly, for those zones and for the
 * time zone of Windows (TZ unset). `make -f Makefile.mingw test` runs it.
 */
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "w2k_compat.h"

typedef size_t (__cdecl *strftime_t)(char*, size_t, const char*, const struct tm*);
typedef int (__cdecl *putenv_t)(const char*);
typedef void (__cdecl *tzset_t)(void);

static strftime_t u_strftime;
static putenv_t u_putenv;
static tzset_t u_tzset;
static int g_fail, g_checked, g_live;

struct expected {
	const char* tz;
	const char* text[4]; /* tm_isdst -1, 0, 1, 2 */
};

static const struct expected cases[] = {
	{ "UTC0", { "+0100", "+0000", "+0100", "+0100" } },
	{ "CET-1CEST", { "+0200", "+0100", "+0200", "+0200" } },
	{ "PST8PDT", { "-0700", "-0800", "-0700", "-0700" } },
	{ "IST-5:30", { "+0630", "+0530", "+0630", "+0630" } },
	{ "NPT-5:45", { "+0645", "+0545", "+0645", "+0645" } },
	{ "XYZ+3:30", { "-0230", "-0330", "-0230", "-0230" } },
	{ "ABC-14", { "+1500", "+1400", "+1500", "+1500" } },
};

static void set_tz(const char* tz)
{
	char env[64];
	snprintf(env, sizeof(env), "TZ=%s", tz);
	_putenv(env);
	_tzset();
	if (u_putenv) {
		u_putenv(env);
		u_tzset();
	}
}

static void check(const char* what, const char* got, const char* want)
{
	g_checked++;
	if (strcmp(got, want)) {
		g_fail++;
		printf("  strftime %s: \"%s\", UCRT \"%s\"\n", what, got, want);
	}
}

static void same_as_ucrt(const char* what, const char* format, const struct tm* t, const char* got)
{
	char want[128];
	if (!u_strftime) {
		return;
	}
	u_strftime(want, sizeof(want), format, t);
	g_live++;
	check(what, got, want);
}

static struct tm sample(int isdst)
{
	struct tm t;
	memset(&t, 0, sizeof(t));
	t.tm_year = 126;
	t.tm_mon = 11;
	t.tm_mday = 13;
	t.tm_hour = 10;
	t.tm_min = 20;
	t.tm_sec = 30;
	t.tm_wday = 0;
	t.tm_yday = 346;
	t.tm_isdst = isdst;
	return t;
}

static void zones(void)
{
	for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
		set_tz(cases[i].tz);
		for (int dst = -1; dst <= 2; dst++) {
			struct tm t = sample(dst);
			char got[128], want[128], what[64];
			w2k_strftime(got, sizeof(got), "%FT%T%z", &t);
			snprintf(want, sizeof(want), "2026-12-13T10:20:30%s", cases[i].text[dst + 1]);
			snprintf(what, sizeof(what), "TZ=%s isdst=%d", cases[i].tz, dst);
			check(what, got, want);
			same_as_ucrt(what, "%FT%T%z", &t, got);
		}
	}
}

/* TZ unset: the time zone of Windows, as DiscImageCreator runs */
static void windows_zone(void)
{
	time_t now = time(NULL);
	set_tz("");
	for (int dst = 0; dst <= 1; dst++) {
		struct tm t = sample(dst);
		char got[128];
		w2k_strftime(got, sizeof(got), "%FT%T%z", &t);
		same_as_ucrt(dst ? "Windows zone, DST" : "Windows zone", "%FT%T%z", &t, got);
	}
	{
		struct tm* t = localtime(&now);
		char got[128];
		w2k_strftime(got, sizeof(got), "%FT%T%z", t);
		same_as_ucrt("localtime(now)", "%FT%T%z", t, got);
		printf("  StartTime as DiscImageCreator writes it here: %s\n", got);
	}
}

/* GetTimeStamp (get.cpp) and GetMacTime (outputFileSystem.cpp) */
static void timestamps(void)
{
	static const struct { long long t; const char* want; } stamps[] = {
		{ 0, "1970-01-01T00:00:00" },
		{ 1700000000, "2023-11-14T22:13:20" },
		{ 0x7fffffff, "2038-01-19T03:14:07" },
		{ 0xffffffffLL, "2106-02-07T06:28:15" },
	};
	for (size_t i = 0; i < sizeof(stamps) / sizeof(stamps[0]); i++) {
		time_t t = (time_t)stamps[i].t;
		struct tm* tm = gmtime(&t);
		char got[128];
		if (!tm) {
			g_fail++;
			printf("  gmtime(%lld) failed\n", stamps[i].t);
			continue;
		}
		w2k_strftime(got, sizeof(got), "%FT%T", tm);
		check(stamps[i].want, got, stamps[i].want);
		same_as_ucrt(stamps[i].want, "%FT%T", tm, got);
	}
	{
		/* %% stays a percent sign, the rest is msvcrt's */
		struct tm t = sample(0);
		char got[128];
		w2k_strftime(got, sizeof(got), "%%F=%F %Y%%", &t);
		check("%%", got, "%F=2026-12-13 2026%");
		same_as_ucrt("%%", "%%F=%F %Y%%", &t, got);
		/* too small: 0, as UCRT */
		g_checked++;
		if (w2k_strftime(got, 8, "%FT%T", &t) != 0) {
			g_fail++;
			printf("  strftime into 8 bytes did not return 0\n");
		}
	}
}

int main(void)
{
	HMODULE ucrt = LoadLibraryA("ucrtbase.dll");
	if (ucrt) {
		u_strftime = (strftime_t)(void (*)(void))GetProcAddress(ucrt, "strftime");
		u_putenv = (putenv_t)(void (*)(void))GetProcAddress(ucrt, "_putenv");
		u_tzset = (tzset_t)(void (*)(void))GetProcAddress(ucrt, "_tzset");
		if (!u_strftime || !u_putenv || !u_tzset) {
			u_strftime = NULL;
			u_putenv = NULL;
		}
	}
	zones();
	windows_zone();
	timestamps();
	printf("  strftime: %d checks (%d against ucrtbase.dll%s), %d wrong\n",
		g_checked, g_live, u_strftime ? "" : ", not here", g_fail);
	return g_fail != 0;
}
