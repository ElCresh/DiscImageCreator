#!/usr/bin/env python3
"""Compare two DiscImageCreator read folders: the official build against ours.

    python compare_reads.py OFFICIAL_DIR W2K_DIR

Prints one line per file: "same", "differs", "only in official" or
"only in w2k" (then the path). Exit code: 0 all the same, 1 any difference,
2 bad arguments or a folder missing or empty (nothing proven).

Every file is compared byte for byte (.bin .iso .img .sub .c2 .scm .cue
.ccd and everything else), except the .txt logs and the .dat files (folder name only): these are compared after
the NORMALISATION rules below. Anything a rule does not cover is a
difference. Standard library only.
"""
import os
import re
import sys

# .txt normalisation, one rule per line. ("drop", regex): the whole line is
# removed; ("sub", regex, text): the match is replaced. Applied to each line
# (bytes, line ending kept).
NORMALISATION = [
    ("drop", rb"^StartTime: "),                                          # date and time of the run
    ("drop", rb"^EndTime: "),
    ("drop", rb"^\s*\d+ bit, \w+, \d{8}T\d{6}\s*$"),                     # AppVersion stamp line
    ("drop", rb"^\s*RetroArchiver build for Windows 2000\b.*, w2k\d+\s*$"),  # our extra version line
    # DIC prints __LINE__ as [L:n]; MSVC and GCC differ for a multi-line macro call
    ("sub", rb"\[L:\d+\]", rb"[L:#]"),
    ("sub", rb"[A-Za-z]:\\(?:[^\s\"\\]*\\)*", rb"<dir>\\"),             # folder part of a path, file name kept
]
# .dat: DIC writes the output folder's own name in <game name="..."> and
# <description>...</description> (official xml.cpp uses the current folder);
# here the two sides are folders with different names, in RetroArchiver they
# would not be. Only those two places are replaced, by DAT_FOLDER; the rest of
# the .dat is compared byte for byte (see normalise_dat).
DAT_FOLDER = b"<folder>"
# DIC's main log is named after the build stamp: CD01_20260101T233129.txt
STAMPED_NAME = re.compile(r"_\d{8}T\d{6}(\.txt)$")


def normalise_log(data):
    out = []
    for line in data.split(b"\n"):
        if any(r[0] == "drop" and re.search(r[1], line) for r in NORMALISATION):
            continue
        for r in NORMALISATION:
            if r[0] == "sub":
                line = re.sub(r[1], r[2], line)
        out.append(line)
    return out


def normalise_dat(data, folder):
    f = re.escape(folder.encode("latin-1", "replace"))
    data = re.sub(rb'(<game name=")' + f + rb'(")', rb"\g<1>" + DAT_FOLDER + rb"\g<2>", data)
    return re.sub(rb"(<description>)" + f + rb"(</description>)",
                  rb"\g<1>" + DAT_FOLDER + rb"\g<2>", data)


def listing(root):
    """{key: path}, and the keys that more than one file maps to."""
    files, dups = {}, set()
    for here, _, names in os.walk(root):
        for name in names:
            rel = os.path.relpath(os.path.join(here, name), root).replace(os.sep, "/")
            key = STAMPED_NAME.sub(r"_<stamp>\1", rel)
            if key in files:
                dups.add(key)       # two stamped logs: which one pairs?
            files[key] = os.path.join(here, name)
    return files, dups


def read(path):
    with open(path, "rb") as f:
        return f.read()


def same_bytes(a, b):
    # chunked: a DVD image is bigger than memory on the old PC
    if os.path.getsize(a) != os.path.getsize(b):
        return False
    with open(a, "rb") as fa, open(b, "rb") as fb:
        while True:
            ca, cb = fa.read(1 << 20), fb.read(1 << 20)
            if ca != cb:
                return False
            if not ca:
                return True


def first_difference(a, b):
    """First pair of normalised lines that differ (None if one is a prefix)."""
    la, lb = normalise_log(read(a)), normalise_log(read(b))
    for x, y in zip(la, lb):
        if x != y:
            return x, y
    return (la[len(lb)] if len(la) > len(lb) else b"",
            lb[len(la)] if len(lb) > len(la) else b"")


def same_file(key, a, b, folders):
    if key.lower().endswith(".txt"):
        return normalise_log(read(a)) == normalise_log(read(b))
    if key.lower().endswith(".dat"):     # small files: read whole
        return normalise_dat(read(a), folders[0]) == normalise_dat(read(b), folders[1])
    return same_bytes(a, b)


def main(argv):
    if len(argv) != 2:
        print("usage: compare_reads.py OFFICIAL_DIR W2K_DIR", file=sys.stderr)
        return 2
    for d in argv:
        if not os.path.isdir(d):
            print("not a folder: " + d, file=sys.stderr)
            return 2
    (off, dup_off), (w2k, dup_w2k) = listing(argv[0]), listing(argv[1])
    if not off and not w2k:
        print("both folders are empty: nothing compared", file=sys.stderr)
        return 2
    folders = [os.path.basename(os.path.abspath(d)) for d in argv]
    bad = 0
    for key in sorted(set(off) | set(w2k)):
        if key in dup_off or key in dup_w2k:
            print("differs: %s (two files with the same stamped name)" % key)
            bad += 1
        elif key not in w2k:
            print("only in official: " + key)
            bad += 1
        elif key not in off:
            print("only in w2k: " + key)
            bad += 1
        elif same_file(key, off[key], w2k[key], folders):
            print("same: " + key)
        else:
            print("differs: " + key)
            bad += 1
            if key.lower().endswith(".txt"):
                x, y = first_difference(off[key], w2k[key])
                print("  official: " + x.decode("latin-1").rstrip("\r"))
                print("  w2k: " + y.decode("latin-1").rstrip("\r"))
    print("%d file(s) differ or are missing" % bad if bad else "all files the same")
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
