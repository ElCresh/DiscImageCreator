#!/bin/sh
# Makes the .dat of a 1.44 MB image with dat_test_real.exe (xml.cpp + the
# real xmllite.dll) and dat_test_shim.exe (xml.cpp + w2k/xmllite_shim.cpp),
# with and without /d, and compares them byte for byte. The folder name
# becomes the game name: it has & (escaped in XML), an apostrophe and a non-ASCII letter (CP_ACP).
# Usage (from the repository root): dat_compare.sh DIR_WITH_THE_EXES
dir=$1
name="fd&test é 'q' (1)"
fail=0
for side in real shim; do
    mkdir -p "$dir/$side/$name"
    cp Release_ANSI/default.dat "$dir/"
    # a reproducible 1,474,560-byte image
    awk 'BEGIN { for (i = 0; i < 1474560 / 16; i++) printf "%015d\n", i }' > "$dir/$side/$name/test.bin"
done
for opt in "" /d; do
    for side in real shim; do
        rm -f "$dir/$side/$name"/*.dat
        (cd "$dir/$side/$name" && "../../dat_test_$side.exe" test.bin $opt > /dev/null) || exit 1
    done
    for f in test.dat test_suppl.dat; do
        if cmp "$dir/real/$name/$f" "$dir/shim/$name/$f"; then
            echo "  dat $opt $f: same bytes ($(wc -c < "$dir/real/$name/$f"))"
        else
            fail=1
        fi
    done
done
exit $fail
