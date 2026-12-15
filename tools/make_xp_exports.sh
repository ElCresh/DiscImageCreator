#!/bin/sh
# Write tools/xp-sp3-exports.txt (one "dll function" line per export, as
# tools/check_imports.sh reads it) from the Windows XP SP3 DLLs in DIR,
# copied from C:\WINDOWS\system32 of an XP SP3 machine. Only the DLLs this
# build imports are needed; rerun when that list changes.
export LC_ALL=C
OBJDUMP=${OBJDUMP:-i686-w64-mingw32-objdump}
[ -d "$1" ] || { echo "  usage: make_xp_exports.sh DIR"; exit 2; }
out=$(dirname "$0")/xp-sp3-exports.txt
for f in "$1"/*.dll; do
    dll=$(basename "$f" | tr 'A-Z' 'a-z')
    "$OBJDUMP" -p "$f" | awk -v dll="$dll" '
        /^\[Ordinal\/Name Pointer\] Table/ { on = 1; next }
        on && /^[[:space:]]*\[[[:space:]]*[0-9]+\]/ { print dll " " $NF; next }
        on && NF == 0 { on = 0 }'
done | sort -u > "$out"
echo "  $(wc -l < "$out") exported functions in $out"
