# mamba: a single-header c-based python3 library for max externals

This project is a single-header python3 library for Max externals. It is the result of an attempt to modularize the python interpreter for Max and make it re-usable so that it can be easily nested inside another external.

The idea is that by including a single header file, `py.h` any max external can provide general or specialized python 'services'.

`zedit` uses this header. Its tests are in `../zedit/tests`. It needs pthreads, so it does not compile with MSVC.

## Build

From the root of the repository:

```sh
make local TARGETS=mamba       # uses your installed Python
make shared-ext TARGETS=mamba  # self-contained; also static-ext, framework-ext
```

Then open `help/mamba.maxhelp`.
