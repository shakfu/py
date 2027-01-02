#!/bin/sh
# Build and run zedit's tests without Max: py.h against embedded CPython, the
# web server with py.h, then the web server through test-server.
# Usage: run.sh [work dir]. Exits 77 (ctest skip) without python3-config.
# CFLAGS is passed on, e.g. CFLAGS=-fsanitize=address.
set -e
here=$(cd "$(dirname "$0")" && pwd)
zedit=$(cd "$here/.." && pwd)
spore=$zedit/../../thirdparty/spore
work=${1:-${TMPDIR:-/tmp}/zedit_harness}
command -v python3-config >/dev/null 2>&1 || { echo "python3-config not found"; exit 77; }
mkdir -p "$work"

build() {
    out=$1; shift
    cc $CFLAGS -g -Wall -I"$zedit" -I"$zedit/../mamba" -I"$spore/include" \
        -I"$zedit/../../max-sdk-base/c74support/max-includes" \
        $(python3-config --includes) "$@" "$here/max_stubs.c" \
        -o "$work/$out" $(python3-config --ldflags --embed)
}
build py_h_harness "$here/py_h_harness.c"
"$work/py_h_harness"
build web_harness -DZEDIT_LOGIN_SECONDS=1 "$here/web_harness.c" "$zedit/zedit_web.c" \
    "$spore/src/buf.c" "$spore/src/http.c" "$spore/src/json.c" "$spore/src/server.c" "$spore/src/static.c"
"$work/web_harness"
env -u CFLAGS make -C "$zedit/test-server" BUILD="$work"

# zedit.c in a package without sources, as git has the files
res=$work/package/externals/zedit.mxo/Contents/Resources
rm -rf "$work/package"
mkdir -p "$res"
cp -R "$zedit/web/public" "$res"
rm -f "$res/public/js/editor.bundle.js"
ln -s "$(python3-config --prefix)/lib" "$res/lib"
# -dead_strip: only the tested functions need stubs
build package_harness -DRELEASE -DPY_STATIC_EXT -Wl,-dead_strip "$here/package_harness.c"
root=$("$work/package_harness" "$work/package")
python3 -B "$here/test_web.py" "$work/test-server" "$root"
