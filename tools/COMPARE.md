# Same reads as the official build: the check on the Windows XP PC

Before the Windows 2000 build of DiscImageCreator is handed out, it must read
discs exactly like the official 20260101 build, on the same drive. This is
the step-by-step. The reads need the physical XP PC (real CD/DVD drive).

## What to copy to the XP PC

From this kit, into one folder (for example `C:\compare-kit`):

- `DiscImageCreator.exe` (the Windows 2000 build)
- `read_both.cmd`

The official build is the one RetroArchiver installed, in
`%ProgramFiles%\RetroArchiver\tools\DIC\` (if it is somewhere else, set
`DIC_OFFICIAL_DIR` to that folder first). `read_both.cmd` runs the official
exe in place and ours from a copy of that folder with only the exe replaced,
so both use the same `driveOffset.txt` and data files. Close RetroArchiver
first: it must not use the drive.

## Discs

1. The Windows 2000 CD already used (a data CD; on the ASUS it goes through
   the `data` fallback).
2. An audio CD or a mixed-mode CD (audio and data tracks).
3. A DVD with more than 2 GB of data.

## Disk space

Each command reads the disc twice. Keep free on `C:` about two times the
disc (a DVD over 2 GB: 5 GB or more for one name; a CD about 1.5 GB). `C:`
must be NTFS: FAT32 cannot hold a file over 4 GB. Delete `C:\dic-compare\NAME`
folders you have brought back before the next disc.

## Reads

Open a command prompt in the kit folder. `D` is the drive letter; the second
word is a name for the disc, with no spaces. Each command reads the disc twice
(official first, then ours) and takes as long as two reads.

Data CD, drive that reads the lead-in/lead-out (normal `cd` command):

    read_both D win2k cd

Audio or mixed CD (needs `cd`; no fallback exists):

    read_both D audio cd

DVD:

    read_both D dvd2g dvd

Add `set SF=1` before a command if the disc has a copy protection (RetroArchiver
uses `/sf` only then). `set SPEED=8` changes the speed, for both builds.

### The ASUS DRW-08D6MT (not in `driveOffset.txt`, cannot read the lead-in)

DIC asks the drive's offset on its input. RetroArchiver answers it with the
offset set in its settings (the ASUS: +6). Do both:

1. Without offset. Both builds must fail the same way (the question fails):

        read_both D asus-nooffset cd

2. With the offset RetroArchiver gives. Both stop on the lead-in the same way:

        read_both D asus-cd cd 6

3. The data CD through the `data` fallback, as RetroArchiver does when `cd`
   stops on the lead-in of a single-data-track CD. END is the number of
   sectors of the disc: the `Total` line of
   `C:\dic-compare\asus-cd\official\CD01_disc.txt` (for the Windows 2000 CD,
   208949):

        read_both D asus-data data 208949 6

On a drive that reads the lead-in (and is in `driveOffset.txt`) the first
command of the section above is all that is needed; add the offset as the
last argument only if DIC asks for it.

## Bring the folders back

Copy `C:\dic-compare` (every `NAME` folder; `_w2k-tools` is only a working
copy of the official folder, do not bring it back) to a USB stick or a network
share. Nothing in it is private; the images are big (a DVD is 2 GB or more),
so copy only what is needed.

## Compare

On a PC with Python 3 (this repository's `tools\`):

    python compare_reads.py win2k\official win2k\w2k

Each file is listed as `same`, `differs` or `only in official` / `only in w2k`;
the exit code is 0 only if everything is the same. Images (`.bin`, `.iso`,
`.img`, `.sub`, `.c2`, `.scm`, `.dat`, `.cue`, `.ccd`, and any other file that
is not a `.txt`) are compared byte for byte. `.txt` logs are compared after
removing: the `StartTime:` and `EndTime:` lines, the `AppVersion` stamp line,
our "RetroArchiver build for Windows 2000" line, and the folder part of
paths (`C:\dic-compare\...\`). `CD01_<stamp>.txt` is paired with its twin
whatever the stamp. `read_both-exit.txt` holds each run's exit code, so a
different exit code counts. The rules are a list at the top of
`compare_reads.py`.

If a read differs, repeat it before concluding anything: two reads of a
marginal disc can differ by themselves. Run `read_both` again with a new NAME,
and compare the two official folders with each other as well
(`python compare_reads.py first\official second\official`): if the official
build differs from itself, the disc or the drive is the cause, not our build.
Also try the opposite order (ours first): edit nothing, just swap the two
`call :one` blocks in a copy of `read_both.cmd`. A `.txt` that differs prints
the first differing line of each side.

Expected: 0 for every disc, and for the ASUS failures too (both builds fail
the same way). If anything differs, stop: find out why before the build is
distributed.

`versions.txt` and `commands.txt` in each `NAME` folder record the two
builds' `/v` output and the exact command lines.
