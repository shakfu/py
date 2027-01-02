# CHANGELOG for `mamba` object

## [0.1.x]

- Moved from `py-js` to the `py` repo, where `zedit` is. Both now use one `py.h`, in this folder, over two copies kept the same by hand.

- Replaced `py.h` with the version from `zedit`, a repaired copy of it. Objects can share Python with each other and with other externals. Adds `py_set_timeout`, `py_interrupt` and functions that capture output. It needs pthreads, so it no longer compiles with MSVC.

- `py.h` now limits imports and builtins by default. Define `PY_ENABLE_SANDBOX 0` before including it to allow all, as `mamba.c` does.

## [0.1.2]

- Merged `mambo` build system. 

- Changed build process to use re-usable cmake function.

- Added `mamba-framework-pkg` build for Max packages.

- Shared, static, and framework builds successful on macOS.

- Added shared, static, and framework builds via: `make mamba-shared`, `make mamba-static` and `make mamba-framework` respectively.

- Added a slightly modified version of the `source/scripts/buildpy.py` script which was [developed externally](https://github.com/shakfu/buildpy).

- `mambo` project, based on `mamba`, created.

## [0.1.1]

- Added `py_exec_file_input` and `py_exec_single_input` to support interactive console.