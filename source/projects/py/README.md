# py: Python3 Max/MSP External

A powerful Python integration for Max/MSP that embeds a Python3 interpreter directly into Max, enabling seamless two-way communication between Max and Python.

## Table of Contents

- [Quick Start](#quick-start)
- [What is py?](#what-is-py)
- [Key Features](#key-features)
- [Installation](#installation)
  - [Pre-built Externals](#pre-built-externals)
  - [Building from Source](#building-from-source)
- [Basic Usage](#basic-usage)
- [Writing a Max Object in Python](#writing-a-max-object-in-python)
- [Function Caching and Memoization](#function-caching-and-memoization)
- [Architecture](#architecture)
- [Advanced Features](#advanced-features)
  - [API Module](#api-module)
  - [Editor Integration](#editor-integration)
- [Build Variants](#build-variants)
- [Deployment](#deployment)
- [Packaging and Distribution](#packaging-and-distribution)
- [Troubleshooting](#troubleshooting)
- [Development](#development)

## Quick Start

### Using Pre-built Externals

1. Download the latest release from [releases](https://github.com/shakfu/py-js/releases)
2. Copy `py.mxo` to your Max externals folder
3. Create a new Max patch and add a `py` object
4. Try this simple example:

```text
[py]
|
[print]
```

Send these messages to the `py` object:

- `eval 2 + 2` → outputs `4`
- `exec x = [1, 2, 3, 4]` → creates a list variable
- `eval len(x)` → outputs `4`
- `call sum x` → outputs `10`

### Building from Source

```bash
git clone --recursive https://github.com/shakfu/py-js.git
cd py-js
make setup  # Initialize and create Max package symlinks
make        # Build py.mxo and pyjs.mxo linked to system Python
```

## What is py?

The `py` external embeds a Python3 interpreter into Max/MSP, providing:

- **Full Python Environment**: Access to Python's standard library and third-party packages
- **Bidirectional Communication**: Send data between Max and Python seamlessly
- **Max API Access**: Script Max objects directly from Python using the built-in `api` module
- **Multiple Deployment Options**: From development builds to standalone applications

## Key Features

- **Per-object Python namespaces** - Each `py` object has its own isolated Python environment
- **Standard Python operations** - `eval`, `exec`, `import` with full Python syntax support
- **Max-friendly syntax** - `call`, `pipe`, `fold` methods for easier Max integration
- **Function caching** - Compile and cache Python functions for improved performance
- **Automatic memoization** - Recursive functions automatically optimized with LRU caching
- **Built-in editor support** - Code editor, REPL, and external editor integration
- **Inter-object communication** - Send messages between Max objects from Python
- **Portable deployment** - Self-contained externals for packages and standalones

## Installation

### Pre-built Externals

Download codesigned and notarized externals from [releases](https://github.com/shakfu/py-js/releases). These work immediately without compilation.

### Building from Source

**Requirements:**

- macOS: Xcode, Python 3.10-3.15, Cython (`pip install cython`)
- Windows: Visual Studio, Python 3.10-3.15 from python.org

**Quick Build (linked to system Python):**

```bash
git clone --recursive https://github.com/shakfu/py-js.git
cd py-js
make setup  # Initialize submodules and create symlinks
make        # Build externals
```

## Basic Usage

### Core Methods

| Method | Description | Example |
|--------|-------------|---------|
| `eval <expr>` | Evaluate Python expression | `eval 2 + 2` |
| `exec <stmt>` | Execute Python statement | `exec x = [1,2,3]` |
| `execfile <path>` | Execute Python file | `execfile script.py` |
| `reload` | Run your imported `.py` files again after an edit | `reload` |
| `import <module>` | Import Python module | `import math` |
| `call <func> <args>` | Call Python function | `call len x` |
| `pipe <data> <funcs>` | Pipe data through functions | `pipe 5 abs str len` |
| `cache <code>` | Cache Python function | `cache def fib(n): ...` |
| `cachefile <path>` | Cache function from file | `cachefile fib.py` |
| `clear_cache` | Clear all cached functions | `clear_cache` |
| `set_function <name>` | Set active function for int/float | `set_function square` |
| `int <value>` | Call the `@fn` function, or the active cached one | `int 10` |
| `list <numbers>` | The same, with several arguments | `1 2 3` |

### Simple Examples

**Basic arithmetic:**

```text
[eval 10 * 3.14159( → [30.14159]
```

**Working with lists:**

```text
[exec numbers = list(range(10))(
[call sum numbers( → [45]
```

**Using Python libraries:**

```text
[import random(
[eval random.randint(1, 10)( → [7]
```

## Calling a Function with Numbers

`@fn <name>` sends incoming ints, floats and lists of numbers to a function in the object's namespace. The name is looked up at each call, so a new definition takes effect at once. Lists that contain symbols are still run as code.

```text
[py @fn add]
[exec "def add(a, b): return a + b"(
[10 20( -> 30
```

Without `@fn`, numbers go to the active cached function (next section). `set_function` clears `@fn`.

## Time Limit

`@max_execution_time <ms>` stops code that runs longer. It raises `CodeTimeout`, which `except Exception` does not catch. 0, the default, is no limit. The limit covers messages, the editor, `py_repl`, and `api.Clock` and `api.TimeObject` callbacks, and includes the time of objects that the code sends to. It cannot interrupt one long call in C, such as a large NumPy operation.

## Timing

| To | Use |
|-|-|
| send a message at an exact time | `api.schedule` |
| play steps with exact output times | the module `clocking` |
| call a function after some ms | `api.Clock` |
| call a function after a musical duration | `api.TimeObject` |

See [Timing](../../../docs/api.md#timing) in the `api` guide. Two more modules come with `py`: `sequencer` (patterns of notes, chords and rests) and `music` (scales, chords and note names). Their docstrings describe the options:

```python
import api, clocking, sequencer

outlet = api.get_outlet()
pattern = sequencer.Pattern([60, None, 63, [67, 70]])
metro = clocking.Metro(lambda n, time: pattern.play(n, time, metro, outlet), bpm=120)
metro.start()               # metro.stop() stops it
```

From the patch, `sched` calls a function once after some ms. The time must be a float, and a new `sched` replaces one that waits:

```text
[sched 1000. my_function arg1 arg2]
```

## Presets

`@onpreset <code>` runs when a connected `[preset]` stores. The code calls `api.preset_store` with the message that recall sends back:

```python
def save():
    api.preset_store("exec", f"x = {x!r}")
```

```text
[py @onpreset save()]
```

## Writing a Max Object in Python

`[py_ext script.py]` is an object that a Python class defines. The script is in Max's search path:

```python
import api

@api.external
class Scale:
    def __init__(self):
        self.inlets = 2         # 1 to 16, default 1
        self.outlets = 1
        self.factor = 1.0

    def float(self, f):
        if self.inlet == 1:     # the right inlet
            self.factor = f
        else:
            self._outlets[0].float(f * self.factor)
```

- A message calls the method of its name: `bang()`, `int(n)`, `float(f)`, `list(*items)`, and any other, as `reset()`. `anything(name, *args)` gets the messages without a method. Without it they are an error. An `int` does not call `float`.
- The object itself handles `reload`, `load <file>` and its attributes. Methods whose names start with `_` cannot be called from Max.
- `self._outlets[i]` has `bang`, `int`, `float`, `list` and `anything(name, *args)`. It exists after `__init__`.
- A class named `External` needs no decorator.
- Each object has its own namespace. Modules, also those beside the script, are shared: import one to share data.

**Reload.** `reload`, a save in the editor (double-click), or with `@autowatch 1` a save in any editor, runs the script again and makes a new instance. The state of the last one is lost. Inlets and outlets are added and removed at the right, so the others keep their patch cords. If the script does not load, the last instance stays.

**State.** All three methods are optional:

| Method | For |
|-|-|
| `preset()` | `[preset]` is storing: call `api.preset_store("set", self.value)`, and recall sends `set <value>` |
| `getvalue()` | `[pattr]` reads the value: a number, a string or a list of at most 255 |
| `setvalue(*values)` | `[pattr]` sets it |

Call `api.value_changed()` when the script changes its value, so that `[pattr]` reads it.

**Threads.** The script runs on the main thread. Messages from the scheduler wait for it, so for exact timing use `api.schedule` or the module `clocking`. `@max_execution_time` stops a script that runs too long.

`py.mxo` contains `py_ext`. Max finds it with `init/py-objectmappings.txt`, which it reads when it starts; a standalone needs this file too. Examples are in `examples/py_ext`.

## Function Caching and Memoization

The `py` external includes a function caching system that compiles and stores Python functions for efficient repeated execution. Functions cached using the `cache` handler are automatically validated, compiled to bytecode, and optimized.

### Basic Caching

Cache a function for repeated calls:

```text
[cache def square(x): return x * x]
[int 5] → [25]
[int 10] → [100]
```

### Calling Cached Functions

Cached functions can be called using three methods:

**Via numeric handlers:**
```text
[int 42]        # Calls active cached function with integer argument
[float 3.14]    # Calls active cached function with float argument
```

The numeric handlers call the "active" function, which is:
- The most recently cached function (via `cache` or `cachefile`)
- Or a function explicitly set via `set_function`

**Via call handler:**
```text
[call square 7]         # Calls specific cached function by name
[call fib 20]           # Works with any cached function
```

**Multiple arguments:**
```text
[cache def add(a, b): return a + b]
[call add 10 20] → [30]
```

**Switching between cached functions:**
```text
[cachefile algorithms.py]    # Caches multiple functions
[set_function square]        # Set square as active function
[int 5] → [25]              # Calls square(5)
[set_function cube]          # Switch to cube
[int 5] → [125]             # Calls cube(5)
```

### Automatic Memoization

All cached functions are automatically optimized with LRU (Least Recently Used) caching. This prevents redundant computation, particularly beneficial for recursive algorithms:

```text
[cache def fib(n):
    if n <= 1:
        return n
    return fib(n-1) + fib(n-2)]

[int 10] → [55]      # First call computes recursively
[int 50] → [12586269025]  # Returns instantly via memoization
```

Without memoization, `fib(50)` would require millions of recursive calls. With memoization, it completes in under 1ms after the first computation.

### Memoization Details

- **Cache size**: 128 entries per function (LRU eviction policy)
- **Overhead**: Minimal one-time cost during compilation
- **Scope**: Applies to all cached functions automatically
- **Multi-parameter support**: Functions with multiple arguments are memoized correctly
- **Memory**: Approximately 10KB per cached function

### Nested Functions

The caching system supports functions with nested helper functions:

```text
[cache def fibonacci_optimized(n):
    from functools import lru_cache
    @lru_cache(maxsize=None)
    def helper(n):
        if n <= 1: return n
        return helper(n-1) + helper(n-2)
    return helper(n)]
```

Only top-level function definitions are counted for validation. Nested functions are permitted.

### Cache File Loading

Load and cache all functions from external Python files:

```text
[cachefile algorithms.py]
[call fibonacci 100]
[call factorial 20]
```

The file can contain multiple top-level function definitions. All functions will be cached and available for calling by name.

### Clearing the Cache

Remove all cached functions and reset statistics:

```text
[clear_cache]
```

This clears all cached functions while preserving configuration settings. The cache is automatically reinitialized after clearing. Useful for:
- Reloading modified function definitions
- Freeing memory from unused cached functions
- Resetting statistics during development

**Workflow example:**

```text
# Cache functions from file
[cachefile my_functions.py]
[call process_data 100] → [result]

# Edit my_functions.py externally...

# Reload the modified file
[clear_cache]
[cachefile my_functions.py]
[call process_data 100] → [new result]
```

### Limitations

- Extremely deep recursion may still hit Python's stack limit (typically around 1000 frames)
- Functions with side effects will be memoized based on arguments only
- Cache does not persist between Max sessions

## Architecture

The `py` external consists of three integrated components:

### 1. C External (`py.c`)

- Embeds Python3 interpreter using Python C-API
- Handles Max/MSP object lifecycle and message routing
- Provides security framework and memory management
- **Size**: ~1,600 lines of handwritten C code

### 2. Python Prelude (`py_prelude.py`)

- Pure Python utility functions available in every `py` instance
- Provides Max-friendly function calling syntax
- Includes functional programming utilities (`pipe`, `fold`, `compose`)
- **Auto-generated**: `scripts/py2c.py` converts it and `py_prelude_legacy.py` into `py_prelude.h`
- **Two versions**: `py_prelude_legacy.py` (`eval`, default) and `py_prelude.py` (name lookup, with `-DRESTRICTED_PYTHON=ON`)

### 3. API Module (`api.pyx`)

- Cython wrapper for Max C-API functionality
- Enables Python scripts to control Max objects directly
- Provides classes for `Buffer`, `Table`, `Patcher`, `Matrix`, etc.
- **Size**: ~3,700 lines of Cython code → ~148,000 lines of generated C

## Advanced Features

### API Module

The built-in `api` module provides Python access to Max C-API functionality. [docs/api.md](../../../docs/api.md) is the guide.

```python
import api
import numpy as np
from scipy import signal

# Work with Max buffer~ objects
def process_buffer(name: str, sample_file: str) -> np.array:
    buf = api.create_buffer(name, sample_file)
    xs = np.array(buf.get_samples())

    # Apply signal processing
    t = np.linspace(0, 1, buf.n_samples, endpoint=False)
    processed = signal.sawtooth(2 * np.pi * 5 * t)
    buf.set_samples(processed.astype(np.float32))

    api.post(f"Processed {buf.n_samples} samples in buffer {name}")
    return processed
```

**Available API Classes:**

- `Buffer` - Max buffer~ objects
- `Table` - Max table objects
- `Matrix` - Jitter matrix objects with NumPy integration
- `Patcher` - Max patcher scripting
- `Dictionary` - Max dictionary objects
- `Database` - Max database functionality

The guide also covers the [samples of a `buffer~`](../../../docs/api.md#samples-buffer), [objects that Max can delete](../../../docs/api.md#two-rules) and [patcher scripting](../../../docs/api.md#patcher-scripting).

### Editor Integration

**Built-in Code Editor:**

- Double-click `py` object to open the `py_code` editor, with Save, Load, Revert and Run buttons; without `py_code`, Max's text editor opens
- `read <file>` - Load file into editor
- `load <file>` - Load and execute file
- `run` - Execute current editor content

**REPL Options:**

- `py_repl.maxpat` - Basic single-line REPL
- `py_repl_plus.maxpat` - REPL with embedded `py` object
- `py_multiedit.maxpat` - Multi-line editor with REPL

**External Editor Support:**

- `py_extedit.maxpat` - File watcher for external editors
- Remote console via UDP (experimental)

## Build Variants

Choose the appropriate build variant based on your deployment needs:

### Development Builds (Linked to System Python)

**Advantages:** Access to all installed Python packages, smallest external size
**Disadvantages:** Not portable, requires Python installation on target machine

```bash
make              # Basic build linked to system Python
make projects     # Build all externals using cmake
```

### Self-contained Builds (Portable)

**For Packages and Standalones:**

| Build Command | Type | Size (MB) | Description |
|---------------|------|-----------|-------------|
| `make static-ext` | Static | 14.4 | Python statically linked, most portable |
| `make shared-ext` | Shared | 19.1 | Python as shared library, full features |
| `make framework-pkg` | Framework | 21.2 | Python framework in package support folder |

**Tiny Variants (Reduced Features):**

```bash
make static-tiny-ext    # 10.2 MB - Minimal Python, static linking
make shared-tiny-ext    # 10.6 MB - Minimal Python, shared library
```

### Platform-Specific Instructions

#### macOS

```bash
git clone --recursive https://github.com/shakfu/py-js.git
cd py-js
make setup                # Initialize submodules and symlinks
pip install cython       # Required for API module compilation
make static-ext           # Build portable external
```

#### Windows

```bash
git clone --recursive https://github.com/shakfu/py-js
cd py-js
# Build basic external
mkdir build && cd build
cmake .. -DBUILD_TARGETS=py
cmake --build . --config Release

# Build portable external
python source\scripts\buildpy.py -t windows-pkg
cmake .. -DBUILD_TARGETS=py -DBUILD_VARIANT=windows-pkg
cmake --build . --config Release
```

## Deployment

### Deployment Options

| Scenario | Python Location | Portability | Use Case |
|----------|----------------|-------------|----------|
| **System Linked** | System installation | No | Development, existing Python setup |
| **Package Embedded** | Max package `support/` folder | Yes | Distributable Max packages |
| **External Embedded** | Inside `.mxo` bundle | Yes | Standalone applications |

### Using in Max Standalones

1. **Build or download** self-contained externals
2. **Include externals** in your standalone build
3. **Test functionality** before distribution

**For `py.mxo`:**

- Max automatically includes the external during standalone build
- Test with included example patches: `py_test_standalone_info_py.maxpat`

**For `pyjs.mxo`:**

- May require manual copying to standalone bundle
- Use provided script: `source/projects/py/scripts/fix-pyjs-standalone.sh`

## Packaging and Distribution

### Code Signing and Notarization

For distribution on macOS, externals must be signed and notarized:

```bash
# Sign all externals
make sign

# Create distributable DMG
make dmg

# Complete release process (sign, notarize, package)
make release
```

**Requirements for Notarization:**

- Apple Developer Account ($100/year)
- App-specific password
- Developer ID certificate

**Setup credentials:**

```bash
xcrun notarytool store-credentials "keychain-profile" \
  --apple-id "your-apple-id" \
  --team-id "team-id" \
  --password "app-specific-password"

export DEV_ID="Your Name"
export KEYCHAIN_PROFILE="keychain-profile"
```

### Build Testing

Test all build variants on your system:

```bash
make test                 # Test all variants
make test-shared-pkg      # Test specific variant
```

## Troubleshooting

### Common Issues

**Python Module Reload Problems:**

- **Symptom:** An edited module still runs its old code
- **Cause:** Python imports a module once, and runs until Max quits, even without a `py` object
- **Solution:** Send `reload`. It runs every imported `.py` file again, for all `py` objects, except those of Python, `site-packages` and `py.mxo`. Names taken with `from module import name` in a `py` object keep the old value until you import them again. Results of cached functions need `clear_cache`. Compiled modules need a Max restart.

**Standalone Build Issues:**

- **Symptom:** `pyjs.mxo` missing from standalone bundle
- **Solution:** Use provided script `scripts/fix-pyjs-standalone.sh`

**iCloud Sync Problems:**

- **Symptom:** Codesigning failures during development
- **Cause:** iCloud creates hidden files that interfere with signing
- **Solution:** Move project outside iCloud-synced directories, run `xattr -cr .`

**Build Failures:**

- **Symptom:** CMake or compilation errors
- **Solution:** Ensure all dependencies installed, check Python version compatibility (3.8-3.13)

### Compatibility Notes

**Python Versions:** 3.8.20, 3.9.22, 3.10.17, 3.11.12, 3.12.10, 3.13.3, 3.15.2 tested
**Max Versions:** Max 8 and Max 9 supported
**Platforms:** macOS (mature), Windows (experimental)

### Feature Stability

- **Core features** (`eval`, `exec`, `import`) - Stable
- **Extra features** (`call`, `pipe`, `fold`) - Mostly stable
- **API module** - Experimental, requires Max restart between patches

### Getting Help

- **Examples:** Check `examples/tests/` and `patchers/` directories
- **Issues:** Report bugs at [GitHub Issues](https://github.com/shakfu/py-js/issues)
- **Documentation:** Additional help files in `.maxhelp` patches

## Development

### Build System Architecture

The project uses a multi-layered build system:

1. **Makefile** - High-level interface for common tasks
2. **CMake** - Standard Max SDK build process for development
3. **Builder** - Custom Python build system for complex packaging

### Advanced Build Options

**Custom Python Builder:**

```bash
cd source/projects/py
python3 -m builder --help  # See all options
```

**Specify Python Version:**

```bash
make shared-ext PYTHON_VERSION=3.11.12
```

**Test All Build Variants:**

```bash
make test                    # Test all variants
make test-static-ext         # Test specific variant
```

### Development Workflow

1. **Setup development environment:**

   ```bash
   git clone --recursive https://github.com/shakfu/py-js.git
   cd py-js
   make setup
   pip install cython
   ```

2. **Iterative development:**

   ```bash
   make                     # Initial build
   # Make code changes
   cd build && cmake --build .  # Incremental build
   ```

3. **Test changes:**

   ```bash
   # Open Max patches in patchers/ directory
   # Test with example patches in examples/tests/
   ```

### Code Style

Automatic formatting with clang-format:

```bash
brew install clang-format
# Format applied automatically during build
```

### Project Structure

```text
py-js/
├── source/projects/py/       # Main external source
│   ├── py.c                  # Core C implementation
│   ├── py_prelude.py         # Python utilities
│   ├── api.pyx               # Cython Max API wrapper
│   └── builder/              # Custom build system
├── examples/                 # Example patches and scripts
├── patchers/                # Max patches and helpers
└── externals/               # Built external outputs
```

### Contributing

1. **Focus Areas:**
   - Windows platform support
   - API module stability improvements
   - Documentation and examples
   - Performance optimizations

2. **Testing:**
   - Test with multiple Python versions (3.8-3.13)
   - Verify both development and portable builds
   - Test standalone deployment scenarios

3. **Known Limitations:**
   - Windows builds still experimental

### Architecture Details

**Message Flow:**

```text
Max Message → py.c → Python C-API → Python Code → Results → Max
```

**Python Integration:**

- Each `py` object has isolated namespace
- Shared global registry for inter-object communication
- Security framework prevents dangerous operations
- Memory management handles Python/Max boundary

**API Module Integration:**

- Cython wrapper exposes Max C-API to Python
- Buffer protocol enables NumPy integration
- Direct Max object manipulation from Python scripts
