#!/bin/sh
# Build and run the real py.c and api.c in a fake Max, with the modules folder.
# Usage: run.sh [work dir]. Exits 77 (ctest skip) without python3-config.
# CFLAGS is passed on, e.g. CFLAGS=-fsanitize=address.
set -e
here=$(cd "$(dirname "$0")" && pwd)
py=$(cd "$here/../.." && pwd)
sdk=$py/../../max-sdk-base/c74support
work=${1:-${TMPDIR:-/tmp}/py_host_harness}
[ "$(uname)" = Darwin ] || { echo "macOS only"; exit 77; }
command -v python3-config >/dev/null 2>&1 || { echo "python3-config not found"; exit 77; }
mkdir -p "$work/py.mxo/Contents/Resources"
ln -sfn "$py/modules" "$work/py.mxo/Contents/Resources/modules"

flags="-g -w $CFLAGS $(python3-config --includes) -I$py -I$sdk/max-includes -I$sdk/msp-includes -I$sdk/jit-includes"
pids=
for source in "$py/api.c" "$py/py.c" "$py/py_editor.c" "$here/max_host.c" "$here/host_test.c" "$here/shared_test.c"; do
    cc $flags -c "$source" -o "$work/$(basename "$source" .c).o" & pids="$pids $!"
done
cc -w "$py/tests/preset_test.c" -o "$work/preset_test" & pids="$pids $!"
for pid in $pids; do wait "$pid"; done
"$work/preset_test"

objects="$work/api.o $work/py.o $work/py_editor.o $work/max_host.o"
link() { cc $CFLAGS $objects "$work/host_test.o" "$@" -o "$work/host_test" $(python3-config --ldflags --embed); }
# the Max functions that max_host.c lacks stop the test if they are called
echo > "$work/rest.c"
if ! link 2> "$work/undefined.txt"; then
    { echo '#include <stdio.h>'; echo '#include <stdlib.h>'
      sed -n 's/^  "_\([A-Za-z0-9_]*\)", referenced from:.*/void* \1(void) { fprintf(stderr, "not in the fake Max: \1\\n"); abort(); }/p' "$work/undefined.txt"
    } > "$work/rest.c"
    link -w "$work/rest.c"
fi
cc -w $CFLAGS $objects "$work/shared_test.o" "$work/rest.c" -o "$work/shared_test" $(python3-config --ldflags --embed)
"$work/shared_test" "$work"
"$work/shared_test" "$work" other-api
"$work/host_test" "$work" "$py/../../../examples/py_ext"
