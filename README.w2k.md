# DiscImageCreator, MinGW static build (w2k branch)

This branch builds [DiscImageCreator](https://github.com/saramibreak/DiscImageCreator)
(tag `20260101`) so that it runs on **Windows 2000 SP4 and later** (XP,
Vista, 7, 8, 10, 11). The official build needs `XmlLite.dll`, the Visual
C++ 2015-2019 runtime and functions that Windows 2000 does not have; this
one is compiled with MinGW-w64, 32-bit, fully static, with zlib and an
XmlLite replacement inside the `.exe`: nothing to install next to it.
RetroArchiver installs it on every Windows version.

It also carries two fixes sent upstream and not yet in an upstream release
(see `CHANGES.w2k.txt`): page-aligned SCSI buffers
(saramibreak/DiscImageCreator#340, merged) and the track copied to `.bin`
a piece at a time (saramibreak/DiscImageCreator#341, open).

## Building

In a Linux shell (WSL works) with `i686-w64-mingw32-g++`:

```
make -f Makefile.mingw          # build/DiscImageCreator.exe
make -f Makefile.mingw check    # imported functions vs Windows 2000 SP4 and XP SP3, layout
make -f Makefile.mingw test     # the XmlLite replacement vs the real one, strftime
make -f Makefile.mingw clean
```

The source list is the one of the Windows build in
`DiscImageCreator/DiscImageCreator.vcxproj` (not `DiscImageCreator/makefile`,
which is the Linux build). The build is the ANSI one, like the official
`Release_ANSI`. `_WIN32_WINNT` is `0x0500`, so the Windows headers do not
offer functions newer than Windows 2000.

`_MBCS` is **not** defined (the official ANSI build defines it): MinGW's
`tchar.h` maps the `_tcs*` functions to the `_mbs*` ones of `msvcrt.dll`
under `_MBCS`, and they do not link here. The `_tcs*` functions are the
byte-wise `str*` ones, so only single-byte ANSI code pages are handled
right in file names and paths: 1252 and 850 (Western Europe) are fine,
932, 936, 949 and 950 (Japanese, Chinese, Korean) are not supported.

`__USE_MINGW_ANSI_STDIO=1` is defined: the `msvcrt.dll` of Windows 2000
does not know the C99 formats (`%zu`, `%lld`, `%hhx` and the like) that
DiscImageCreator writes for the UCRT of the official build. `stdafx.h`
sends `_snprintf`, `_snwprintf`, `_vsnprintf` and `_vsnwprintf` (and so
`_sntprintf`) to `w2k_snprintf` and the others in `w2k/w2k_compat.c`: C99
formats from MinGW's printf, but Microsoft's semantics. When the text
fills the count exactly, Microsoft's `_snprintf` writes all of it and no
NUL; C99's `snprintf` always ends with a NUL and drops the last character.
DiscImageCreator counts on the exact fit: `SetMCNToString`,
`SetISRCToString` and `SetAdr6ToString` (`set.cpp`) write the 13, 12 and
16 characters of the MCN, ISRC and ADR 6 with a count of 13, 12 and 16
(build `w2k1` lost the last MCN digit: `CATALOG=000000000000` against the
official `0000000000000`), and `GetUnscCmd` (`get.cpp`) the unscrambler
command with a count equal to its length. `w2k/test/snprintf_test.c`
checks exact fit, truncation and short text, narrow and wide, against the
UCRT where it is there. `fwprintf` still comes from `msvcrt.dll`.

`printf`, `fprintf`, `vprintf` and `vfprintf` (so `_tprintf`, `_ftprintf`
and every log of DiscImageCreator) go to `w2k_printf` and the others in
`w2k/w2k_printf.c`, and `setlocale` to `w2k_setlocale`. A format without a
wide string conversion goes straight to MinGW's printf, as before. A format
with `%ls` (`%ws`, `%S`) is done piece by piece: every other conversion
still by MinGW's printf, the wide strings as the UCRT of the official build
writes them (measured against `ucrtbase.dll` on Windows 11):

- each wide character is converted on its own in the current locale and
  written at once; when one cannot be converted the **call stops**: what
  it wrote stays, the rest of the format is lost, the result is -1
  (`errno` `EILSEQ`). `_snprintf` keeps the text up to there, with a NUL
  when there is room. MinGW's printf instead skipped the string and went
  on. Seen on a real DVD: the Joliet volume descriptor's Abstract File
  Identifier is read from an odd offset (`outputFileSystem.cpp`), its
  spaces become U+2000, and the official `_volDesc.txt` has
  `Abstract File Identifier: ` followed directly by the next line's text,
  without the newline and the Bibliographic File Identifier;
- precision and width count wide characters, not bytes;
- `"C"` locale (the start): U+0000-U+00FF are that byte, anything else
  fails. A code page locale (`setlocale(LC_ALL, "")`, `Italian_Italy.1252`):
  `WideCharToMultiByte` without `WC_NO_BEST_FIT_CHARS`, failing only when
  the default character is used (U+2000 becomes a space, U+0100 an `A`,
  U+0080 fails in 1252). `".UTF8"`: UTF-8, a surrogate pair joined, a lone
  low surrogate or a high one followed by anything else fails, a high one
  at the end of the string or of the precision writes nothing;
- a NULL string is `(null)`.

DiscImageCreator calls `setlocale(LC_ALL, ".UTF8")` around the file names
of exFAT directory entries (`OutputFsExFATDirectoryEntry0xc1`) and
`setlocale(LC_ALL, "")` after them. The `msvcrt.dll` of Windows 2000 has
no UTF-8 locale: `setlocale` fails and leaves the locale as it was.
`w2k_setlocale` then keeps UTF-8 for the `%ls` conversions above, which
are all DiscImageCreator prints in that window, so those lines match the
official build. The rest of the C runtime stays in the previous locale
during the window (the UCRT's `".UTF8"` is the user's locale with UTF-8,
so its `LC_NUMERIC` and character classes are the user's); nothing in the
window uses them. After `setlocale(LC_ALL, "")` both builds are in the
user's ANSI locale, and both print `%.2f` with the locale's decimal
separator (a comma in Italian). `w2k/test/printf_test.c` checks all of
this against `ucrtbase.dll` where it is there (each case to a file and to
`_snprintf`, in `"C"`, `""` and `".UTF8"`), and with fixed expectations
everywhere, among them the exact bytes of the official `_volDesc.txt` for
that Joliet descriptor; it passes on Windows 2000 SP4 too (41 fixed checks,
no `ucrtbase.dll`). `%lc` is left to MinGW (DiscImageCreator does not use
it; the UCRT skips an unconvertible `%lc` and goes on).

The one floating-point format, `%.2f` of a WORD / 100
(NominalRecordingSpeed of a DVD), gives the UCRT's text for all 65536
values (also in that test). MinGW and the UCRT do round an exact binary
tie differently (`%.2f` of 1.125: `1.12` here, `1.13` in the UCRT), but
no WORD / 100 is one.

`strftime` feeds the `StartTime:` and `EndTime:` lines (`%FT%T%z`) and the
time stamps of executables and file systems inside the logs (`%FT%T`, from
`gmtime`); the log names use the build stamp, not `strftime`. `%F`, `%T`
and `%z` are C99: the `msvcrt.dll` of Windows 2000 does not know the first
two, and its `%z` writes the name of the time zone, where the UCRT writes
the offset (`+0100`). `stdafx.h` sends `_tcsftime` to `w2k_strftime`
(`w2k/w2k_compat.c`), which writes `%F` and `%T` as `%Y-%m-%d` and
`%H:%M:%S`, `%z` as the UCRT does (`_timezone`, plus `_dstbias` when
`tm_isdst` is not 0, as `+hhmm` or `-hhmm`), and leaves the rest to
`msvcrt.dll`. `make -f Makefile.mingw test` compares it with the UCRT
(`w2k/test/strftime_test.c`).

`__MINGW_USE_VC2005_COMPAT` makes `time_t` 64 bits, as in the official build:
MinGW makes it 32 bits for `msvcrt.dll`, and DiscImageCreator prints
`time_t` values with `%llu` (the HFS dates in the logs) and keeps 32-bit
times past 2038 in it (`GetTimeStamp`). `time`, `gmtime` and `localtime`
become `_time64`, `_gmtime64` and `_localtime64`, which Windows 2000 has.

`w2k/buildDateTime.h` is committed and fixed: `20260101T000004` (w2k1 was
`000001`), the date of the upstream release plus a few seconds, so
RetroArchiver reads it as the official 20260101. `/v` prints one more line
after it, `RetroArchiver build for Windows 2000 and later (MinGW, static),
w2k2` (change `w2k2` and the stamp when the build changes; the line starts
with `RetroArchiver build for` in every release).

## What changes and why

- **XML**: Windows 2000 has no `xmllite.dll`. `xml.cpp` is not changed: it
  keeps its Windows code, and `w2k/xmllite_shim.cpp` provides the part of
  XmlLite and of ATL's `CComPtr` that it uses (`CreateXmlWriter`,
  `CreateXmlReader`; `stdafx.h` includes `w2k/xmllite_shim.h` instead of
  ATL and `xmllite.h`). The writer gives the same bytes as XmlLite (UTF-8
  without BOM, CRLF, two-space indent, `<x />`, the same escaping in text
  and in attributes, no line end at the end), the reader the same nodes and
  the same error codes for what DiscImageCreator reads (`default.dat` and
  its own `.dat`). Everything else returns `E_NOTIMPL`. tinyxml2, which the
  Linux build uses, was not taken: its output is not XmlLite's (other
  indent, line ends and escaping), and the `.dat` must be the official one.

  `make -f Makefile.mingw test` checks it: `w2k/test/xmllite_test.cpp`
  writes a `.dat`-like document with awkward strings and reads several
  documents (also truncated and mismatched ones) once with the real
  `xmllite.dll` and once with the shim; `w2k/test/dat_test.cpp` runs
  DiscImageCreator's own `ReadWriteDat` (as after `fd`, with and without
  `/d`) linked once with each. Bytes and nodes must be the same. Done on
  Windows 11 and on Windows XP SP3 (xmllite.dll 1.00.1018.0): same bytes,
  and XP's XmlLite writes the same bytes as Windows 11's. The official
  DiscImageCreator could not be compared on a real `.dat`: `fd`/`disk` on
  the emulated floppy drive of the Hyper-V XP machine stop at
  TestUnitReady (GetLastError 1) for the official build and this one
  alike, before any `.dat`.
- **GetThreadId**: libstdc++'s exception code (`eh_alloc.o`) pulls in
  libgcc's `gthr-win32.o`, which imports `GetThreadId` (Vista and later;
  not even XP has it). `w2k/getthreadid.c` defines the import pointer
  `__imp__GetThreadId@4` itself, so the linker does not take it from
  `kernel32.dll`; the replacement uses `NtQueryInformationThread`.
- **Windows 2000 imports**: `make -f Makefile.mingw check` must say "all
  present in Windows 2000 SP4". Besides `GetThreadId`, three functions were
  missing, all replaced in `w2k/w2k_compat.c`: `_strtoi64` and `_strtoui64`
  of `msvcrt.dll` (MinGW's `strtoll`/`strtoull`, called by its `sscanf` for
  the `%hhx` of `fix.cpp`; defined there, as RetroArchiver's
  `src/core/crt64.c` does), and `IsWow64Process` (XP SP2 and later), used
  only by `OutputWindowsVersion`, which nothing calls (its call is under
  `#if 0`): its import pointer is defined there, looked up at run time and,
  where missing, "not WOW64", what it says on any 32-bit Windows.
- **Structure layout**: `w2k/layout_check.cpp` checks at compile time that
  every structure DiscImageCreator sends to the drive or gets back (CDBs,
  sense data, inquiry, TOC, feature pages, DVD structures, IOCTL buffers)
  and the ones of `struct.h` have the size, member offsets and bit-field
  positions MSVC gives them in the official build; the numbers come from
  MSVC itself (`w2k/layout/README.txt`). A few bit-fields are checked at
  run time by `make -f Makefile.mingw check`.
- **zlib 1.3.1** compiled in from `third_party/zlib/` (source, version and
  SHA-256 of the tarball in `third_party/zlib/VERSION`), instead of
  `zlib1.dll`.
- **Headers**: MinGW-w64's `ntddcdrm.h`, `ntddmmc.h`, `scsi.h` and
  `ntddcdvd.h` are older than the WDK 7600 headers the official build uses
  and in places laid out differently.
  `mingw/include/` makes the first three the copies of the WDK headers that
  DiscImageCreator already carries for Linux (`DiscImageCreator/_linux/`),
  read with the `NTDDI_VERSION` of the official build (Windows 7), and adds
  to MinGW's `ntddcdvd.h` the DVD structures it lacks, copied from
  `DiscImageCreator/_linux/defineForLinux.h`; it also replaces MinGW's
  `DVD_LAYER_DESCRIPTOR` (18 bytes) with the WDK's (17, packed), so that
  `DVD_FULL_LAYER_DESCRIPTOR` is 2048 bytes as in the official build
  (`static_assert`s in the header). It also maps the mixed-case
  header names (`Windows.h`, `SDKDDKVer.h`, `WinCrypt.h`) to MinGW's
  lower-case ones.
- **Small source changes**, each inside `#ifdef DIC_W2K` and listed in
  `CHANGES.w2k.txt`: things MSVC accepts and GCC does not, and constants
  that MinGW's headers hide below `_WIN32_WINNT` 0x0600 or XP.

`tools/check_imports.sh` checks the imported functions against
`tools/w2k-sp4-exports.txt`, the exports by name of the DLLs of a plain
Windows 2000 Professional SP4 install (no Update Rollup 1, no hotfixes), and
`tools/xp-sp3-exports.txt`, the same for Windows XP SP3 (the DLLs this
build imports, from the XP test machine).

## Known differences in logs

Fixed: `_volDesc.txt` of a Joliet disc had the Bibliographic File
Identifier line that the official build loses (see the `%ls` notes above).

- `[L:%d]` in `_mainInfo.txt`: where a log call spans several lines and
  `__LINE__` is one of its arguments on a later line, MSVC writes the line
  of the `__LINE__` token and GCC the line where the macro call starts
  (`byTransferLen: 1 [L:611]` in the official build, `[L:610]` here, from
  `execScsiCmdforFileSystem.cpp` 610-611; the same at 479, 511, 581 and
  596). Only the number in the log differs; the sources are not changed.

## Tested systems

Run on 2026-12-13, build `w2k1` (`/v` prints `RetroArchiver build for
Windows 2000, w2k1` after the usual version line):

| System | Result |
| --- | --- |
| Windows 2000 Professional SP4, plain (Hyper-V VM) | starts; `/v` exit 0; `ls D:` exit 1 with `NOT_READY - MEDIUM NOT PRESENT` (virtual DVD, empty); no arguments with stdin from NUL exits 1 in under a second |
| Windows 2000 SP4 with hotfixes (ThinkPad 380Z, internal CD-ROM) | the same; the drive letter D: opens, no disc in it, so `_drive.txt` is empty and nothing is known yet about lead-in, scrambled reading or C2 |
| Windows XP SP3 (Hyper-V VM), official 20260101 build | same exit codes and same messages for the same commands |

Details checked:

- Accented path: `cd D: "C:\Prova è (1999)\CD01.bin" 16` creates the
  folder with the right ANSI character (U+00E8) and the same nine files as
  the official build on XP (same names apart from the build stamp in
  `CD01_<build>.txt`, same sizes, same contents). Both Windows 2000
  machines have ANSI code page 1252 and OEM code page 850.
- `StartTime` / `EndTime` come out as `2026-12-13T18:47:03+0100`: ISO date
  and time, `%z` as `+hhmm`, as with the UCRT.
- Real discs: see "Reads compared with the official build" below.

## Reads compared with the official build

On 2026-12-14, on a Windows XP SP3 PC with a PLEXTOR PX-760A (firmware
1.07, on a JMicron JMB368 PATA controller with Microsoft's `atapi.sys`),
each disc read once with the official 20260101 build and once with this
one, same commands (`tools/read_both.cmd`), compared with
`tools/compare_reads.py`:

| Disc | Command | Result |
| --- | --- | --- |
| TechNet CD (data, one track) | `cd D: ... 16` | every image file identical (`.bin`, `.img`, `.scm`, `.sub`, `.c2`, `.cue`, `.ccd`, `.toc`, `.dat`); the 13-digit MCN as in the official build |
| TechNet DVD, double layer, PTP, 4,773,611,520 bytes | `dvd D: ... 8` | identical ISO (CRC32 da7af118), identical logs including `_volDesc.txt` (Joliet) |
| Audio CD, 12 tracks | `cd D: ... 16` | every track `.bin`, `.img`, `.scm`, `.sub`, `.c2`, `.cue`, `.ccd`, `.dat` identical |

What differs comes from the drive, not the build: every file listed here
also differs between two reads with the same build. The TechNet CD and the
audio CD were each read twice with both builds. The differences are the
lead-in files, the pre-gap subchannel (`(Track 01)(-LBA).sub`),
`_subError.txt`, the drive's `Idle` / `IdleTimer` in `_drive.txt`, and on
the audio CD one `No MCN, ISRC sector` line of `_mainInfo.txt` and, once,
the ISRC spacing in `_disc.txt` (`per 90` / `per 90, 180, 90`), both
taken from the raw subchannel. The final `.sub` is identical every time.

The DVD was read with both builds carrying the page-aligned buffer fix
(saramibreak/DiscImageCreator#340): without it no DVD can be read on that
controller, with either build. The official side was 20260101 with only
that change, built with MSVC.

These reads were made with build `w2k1`; `w2k2` adds only the track copy
of #341 (`output.cpp`), whose `.bin` files are byte for byte the same. On
2026-12-15, on the same PC, the official 20260101 built with MSVC with both
fixes (#340 and #341) wrote a 715 MB data CD to a network share (SMB, a NAS
mapped as a drive letter) with `.bin` equal to `.img`; without #341 the same
disc failed in `CreateBin` after the read.

## Download / Release

Release **w2k2**: `DiscImageCreator_20260101-w2k2.zip`, built with
`make -f Makefile.mingw dist` (which runs `check` and `test` first; same
bytes every time). It holds `Release_ANSI_w2k/DiscImageCreator.exe` and, at
the top, `LICENSE`, `NOTICE.w2k.txt`, `CHANGES.w2k.txt` and this file. The
zip is not in the repository (`dist/` is ignored): it is attached to the
release. Its SHA-256 is printed at the end of `make dist`.

The release includes the page-aligned buffer fix
(saramibreak/DiscImageCreator#340, merged upstream, not yet released);
without it no DVD could be read on the XP test machine's ATAPI controller.
It also includes the chunked track copy (saramibreak/DiscImageCreator#341,
`fix/chunked-track-copy`, open); without it a large CD written to a network
share on XP fails after the read.

## Licenses

DiscImageCreator is under the Apache License 2.0 (`LICENSE`); the files
changed on this branch are listed in `CHANGES.w2k.txt`. What else is linked
into the `.exe` (zlib, mbedtls, libunshield and the others, the GCC and
mingw-w64 runtimes) and its license texts are in `NOTICE.w2k.txt`.
