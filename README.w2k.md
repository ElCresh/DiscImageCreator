# DiscImageCreator for Windows 2000 (w2k branch)

This branch builds [DiscImageCreator](https://github.com/saramibreak/DiscImageCreator)
(tag `20260101`) so that it runs on **Windows 2000 SP4**. The official build
needs `XmlLite.dll`, the Visual C++ 2015-2019 runtime and functions that
Windows 2000 does not have; this one is compiled with MinGW-w64, 32-bit,
fully static, with zlib and the XML code inside the `.exe`.

It is meant for Windows 2000 only. From Windows XP on, use the official build.

## Building

In a Linux shell (WSL works) with `i686-w64-mingw32-g++`:

```
make -f Makefile.mingw          # build/DiscImageCreator.exe
make -f Makefile.mingw check    # imported functions vs Windows 2000 SP4
make -f Makefile.mingw clean
```

The source list is the one of the Windows build in
`DiscImageCreator/DiscImageCreator.vcxproj` (not `DiscImageCreator/makefile`,
which is the Linux build). The build is the ANSI one, like the official
`Release_ANSI`. `_WIN32_WINNT` is `0x0500`, so the Windows headers do not
offer functions newer than Windows 2000.

`build/gen/buildDateTime.h` is written by the makefile, as
`CreateBuildDateTime.bat` does in the Visual Studio build.

## What changes and why

- **XML**: tinyxml2 (already in `_external/`, used by the Linux build)
  instead of XmlLite, which Windows 2000 does not have.
- **zlib 1.3.1** compiled in from `third_party/zlib/` (source, version and
  SHA-256 of the tarball in `third_party/zlib/VERSION`), instead of
  `zlib1.dll`.
- **Headers**: MinGW-w64's `ntddcdrm.h`, `ntddmmc.h`, `scsi.h` and
  `ntddcdvd.h` are older than the WDK 7600 headers the official build uses.
  `mingw/include/` makes the first three the copies of the WDK headers that
  DiscImageCreator already carries for Linux (`DiscImageCreator/_linux/`),
  read with the `NTDDI_VERSION` of the official build (Windows 7), and adds
  to MinGW's `ntddcdvd.h` the DVD structures it lacks, copied from
  `DiscImageCreator/_linux/defineForLinux.h`. It also maps the mixed-case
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
zlib license (`third_party/zlib/LICENSE`), tinyxml2 under the zlib license
(header of `DiscImageCreator/_external/tinyxml2.h`).
