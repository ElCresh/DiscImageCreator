#!/bin/sh
# Runs xmllite_test_real.exe (real XmlLite) and xmllite_test_shim.exe
# (w2k/xmllite_shim.cpp) on the same calls and inputs, and compares.
# Usage (from the repository root): xmllite_compare.sh DIR_WITH_THE_EXES
dir=$1
fail=0
inputs="w2k/test/reader_input.xml w2k/test/reader_truncated.xml
        w2k/test/reader_mismatch.xml Release_ANSI/default.dat"
"$dir/xmllite_test_real.exe" write "$dir/real.dat" || exit 1
"$dir/xmllite_test_shim.exe" write "$dir/shim.dat" || exit 1
if cmp "$dir/real.dat" "$dir/shim.dat"; then
    echo "  write: same bytes ($(wc -c < "$dir/real.dat"))"
else
    fail=1
fi
for f in $inputs "$dir/real.dat"; do
    "$dir/xmllite_test_real.exe" read "$f" "$dir/real.txt" || exit 1
    "$dir/xmllite_test_shim.exe" read "$f" "$dir/shim.txt" || exit 1
    if cmp -s "$dir/real.txt" "$dir/shim.txt"; then
        echo "  read $f: same nodes"
    else
        echo "  read $f: DIFFERENT"
        diff "$dir/real.txt" "$dir/shim.txt"
        fail=1
    fi
done
exit $fail
