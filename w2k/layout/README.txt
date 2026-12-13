Structure layout of the official build, checked in the MinGW build
==================================================================

DiscImageCreator talks to the drive with C structures: the CDBs it sends
(CDB::_READ_CD, _READ12...), what comes back (SENSE_DATA, INQUIRYDATA, the
TOC, the feature pages, the DVD structures), the IOCTL buffers
(SCSI_PASS_THROUGH_DIRECT, DISK_GEOMETRY, GET_MEDIA_TYPES...), and the
tables it reads from the disc into structures (struct.h, the SACD and
PARAM.SFO tables inside execScsiCmdforFileSystem.cpp). If MinGW laid one out
differently from MSVC, the bytes sent to the drive or written to the logs
would change with no error. w2k/layout_check.cpp stops the build instead.

Where the numbers come from
---------------------------

From MSVC itself, not from reasoning about the headers:

- cl.exe /d1reportAllClassLayout (19.51, 32-bit) compiles probe.cpp, which
  includes DiscImageCreator's stdafx.h and struct.h and local_types.h, with
  _WIN32_WINNT 0x0601 (the default of the Windows 7.1A SDK of the official
  v141_xp build). It prints size, member offsets and bit-field positions of
  every class.
- The headers are those of the official build where it matters: scsi.h,
  ntddcdrm.h and ntddmmc.h are DiscImageCreator's copies of the WDK 7600 ones
  (DiscImageCreator/_linux, through wdk7600/), which is also what the MinGW
  build reads (mingw/include). The rest (ntddcdvd.h, ntddscsi.h, winioctl.h,
  windows.h) is from the Windows SDK 10.0.26100: these IOCTL structures do
  not change between SDKs at the same _WIN32_WINNT.
- cl's report does not say which nested class belongs to a named member of
  an unnamed type (DEVICE_MEDIA_INFO.DeviceSpecific.DiskInfo.MediaType):
  clang-cl -fdump-record-layouts lists those members (only their names are
  used), and nested_probe.exe, compiled by cl, prints their offsets and bit
  positions.

Checked against the WDK 7600 text: the same probe compiled by cl with the
SDK 10.0.26100 scsi.h, ntddcdrm.h and ntddmmc.h instead differs only in
names of reserved bits and in members added after 7600 at the same offsets,
plus:
- INQUIRYDATA: 104 bytes with the 26100 header (VersionDescriptors), 96 with
  WDK 7600. The official 20260101 build sends 96: its INQUIRY CDB is built
  with AllocationLength 0x60 (disassembly at 0x40aedc). 96 is checked.
- CDB::_PLAY_CD: DiscImageCreator's copy has the LBA/MSF union under #if 0
  (4 bytes; 12 with the WDK). DiscImageCreator never uses it: not checked.

Which structures: every structure tag of those headers and of struct.h that
DiscImageCreator's sources name (as _X, X, PX or LPX), the types of their
members, and every type of local_types.h; see select() in gen_layout.py.
Not checked: DVD_BCA_DESCRIPTOR's size (only a zero-length array: MSVC 1,
GCC 0; used only through a pointer) and CDB::_PLAY_CD (above).

How
---

  sizeof, offsetof    static_assert
  bit-fields          a byte image with only the field's MSVC bits must read
                      as all ones, its lowest bit alone as 1, the complement
                      as 0. With __builtin_bit_cast at compile time; for a
                      structure with a union (or GCC 13 cannot bit_cast it)
                      the same test runs in build/layout_rt.exe, which
                      `make -f Makefile.mingw check` runs.

Doing it again (DiscImageCreator updated, headers changed)
---------------------------------------------------------

On Windows, with Visual Studio (C++ x86 tools and its clang), the Windows
SDK and Python:

  w2k\layout\msvc_layout.cmd

It writes build\layout\ and then local_types.h, msvc_layout.txt,
msvc_nested.txt and w2k\layout_check*.inc. VSDIR and SDKVER choose another
Visual Studio or SDK. msvc_layout.txt and msvc_nested.txt are the part of
MSVC's output that is used; `python w2k/layout/gen_layout.py asserts`
writes the .inc files from them again without MSVC.
