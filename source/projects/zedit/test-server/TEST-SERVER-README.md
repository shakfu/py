# test-server

Serves zedit's web interface without Max, to tell web problems from Max problems. It shares `zedit_web.c` with the external. Only the Python side differs: `test-server.c` calls the Python C API, without the sandbox of `py.h`.

```bash
make        # PYTHON_CONFIG=python3.13-config selects another Python
make run    # or: ./test-server WEBROOT
```

It prints `open http://127.0.0.1:PORT/#token=TOKEN`. Open that address in a browser. Executed code and its output are printed to the terminal. Ctrl+C stops it.

The page needs `web/public/js/editor.bundle.js`: run `make` in `web/` first.

`../tests/run.sh` runs the automated tests.
