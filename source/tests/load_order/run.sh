#!/bin/sh
# Load each pair of built externals into a fake Max, in both orders: do they
# run side by side, and share Python in `local` and `framework-pkg` builds? Usage: run.sh <externals dir> [name...]
set -e
[ "$(uname)" = Darwin ] || { echo "macOS only"; exit 77; }
here=$(cd "$(dirname "$0")" && pwd)
sdk=$here/../../max-sdk-base/c74support
externals=$(cd "$1" && pwd); shift
if [ $# -eq 0 ]; then # those that embed Python and are built
    for n in py zedit pyjs mamba; do [ -d "$externals/$n.mxo" ] && set -- "$@" $n; done
fi
work=$(mktemp -d); trap 'rm -rf "$work"' EXIT
mkdir "$work/bin" "$work/logs"

for n in "$@"; do nm -m "$externals/$n.mxo/Contents/MacOS/$n"; done > "$work/symbols"
# symbols <where>: those the externals import from there
symbols() { sed -n "s/.*(undefined).* _\([A-Za-z0-9_]*\) ($1)\$/\1/p" "$work/symbols" | sort -u; }
# functions that do nothing, or return empty storage to create something
stubs() {
    echo "#include <stdlib.h>"
    sed -E -e 's/^(outlet_append|bangout|.*_new)$/void* \1(void) { return calloc(1, 4096); }/' -e t \
        -e 's/.*/void* &(void) { return 0; }/'
}

# the audio and Jitter frameworks, which Max has in its bundle
for f in MaxAudioAPI JitterAPI; do
    mkdir -p "$work/Frameworks/$f.framework/Versions/A"
    symbols "from $f" | stubs > "$work/$f.c"
    cc -w -dynamiclib -compatibility_version 999 "$work/$f.c" -o "$work/Frameworks/$f.framework/Versions/A/$f"
done
cc -w -g -c "$here/host.c" -I"$sdk/max-includes" -o "$work/host.o"
nm -gU "$work/host.o" | sed 's/.* _//' | sort -u > "$work/present"
symbols "dynamically looked up" | comm -23 - "$work/present" | stubs > "$work/rest.c"
cc -w "$work/host.o" -x c "$work/rest.c" -o "$work/bin/host"

for a in "$@"; do for b in "$@"; do echo "$a $b"; done; done |
    xargs -P 6 -L 1 sh -c 'cd "$0/logs"; "$0/bin/host" "$1/$2.mxo" "$1/$3.mxo" > "$2-$3.log" 2>&1 || echo "exit $?" > "$2-$3.failed"' "$work" "$externals"
failed=0
for f in "$work"/logs/*.failed; do
    [ -e "$f" ] || continue
    failed=$((failed + 1))
    echo "$(basename "$f" .failed): $(cat "$f")"
    head -8 "${f%.failed}.log"
done
echo "$(($# * $# - failed)) of $(($# * $#)) pairs passed"
[ $failed -eq 0 ]
