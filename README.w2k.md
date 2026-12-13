# DiscImageCreator for Windows 2000 (w2k branch)

This branch builds [DiscImageCreator](https://github.com/saramibreak/DiscImageCreator)
(tag `20260101`) so that it runs on **Windows 2000 SP4**. The official build
needs `XmlLite.dll`, the Visual C++ 2015-2019 runtime and functions that
Windows 2000 does not have; this one is compiled with MinGW-w64, 32-bit,
fully static, with zlib and an XmlLite replacement inside the `.exe`.

It is meant for Windows 2000 only. From Windows XP on, use the official build.

## Building

In a Linux shell (WSL works) with `i686-w64-mingw32-g++`:

```
make -f Makefile.mingw          # build/DiscImageCreator.exe
make -f Makefile.mingw check    # imported functions vs Windows 2000 SP4
make -f Makefile.mingw test     # the XmlLite replacement vs the real one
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

`__USE_MINGW_ANSI_STDIO=1` is defined, and `stdafx.h` sends `_snprintf` and
`_snwprintf` to MinGW's implementations too: the `msvcrt.dll` of Windows
2000 does not know the C99 formats (`%zu`, `%lld` and the like) that
DiscImageCreator writes for the UCRT of the official build. `strftime`
(`%FT%T` in the log names) and `fwprintf` still come from `msvcrt.dll`.

`build/gen/buildDateTime.h` is written by the makefile, as
`CreateBuildDateTime.bat` does in the Visual Studio build.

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
Windows 2000 Professional SP4 install (no Update Rollup 1, no hotfixes).

## Licenses

DiscImageCreator is under the Apache License 2.0 (`LICENSE`); the files
changed on this branch are listed in `CHANGES.w2k.txt`. zlib is under the
zlib license (`third_party/zlib/LICENSE`).
