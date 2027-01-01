# `api` internals

For changes to `source/projects/py/api.pyx`. The guide for scripts is [docs/api.md](../api.md).

## Files

| File | Holds | Imported as |
|-|-|-|
| `api.pyx` | the classes and functions | |
| `api_max.pxd` | Max C API | `mx` |
| `api_msp.pxd` | MSP C API, `buffer~` | `mp` |
| `api_jit.pxd` | Jitter C API | `jt` |
| `api_py.pxd` | functions of `py.c` and its headers | `px` |
| `api.c`, `api.pyi` | generated: run `make api` after a change to `api.pyx` or a `.pxd` | |

The version number is in `py_version.h`.

## Rules

- The module has no state of its own. `caller_py_object()` finds the `py` object that is calling.
- A wrapper of an object that Max owns must learn of its deletion: `MaxObject` through `py_objref.h`, `Buffer` through `py_buffers.h`. `Matrix` looks its object up by name at each use.
- Release the GIL around a call that can run other objects, such as `outlet_int`: they can wait for a thread that needs it.
- Many `jit_matrix` functions are not exported. Call them with `jit_object_method()`.

## Tests

- `tests/host_harness` runs `api.c` in a fake Max, as part of `make test`.
- `patchers/tests/test_api` and `patchers/tests/test_features` run in Max, with the scripts in `examples/tests`.
