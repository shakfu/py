#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Run the tests of modules/ without pytest, for ctest."""

import importlib
import sys
import traceback
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path[:0] = [str(HERE), str(HERE.parent / "modules")]

failed = count = 0
for name in ("test_clocking", "test_music", "test_sequencer"):
    for key, test in vars(importlib.import_module(name)).copy().items():
        if key.startswith("test_"):
            count += 1
            try:
                test()
            except Exception:
                failed += 1
                print(f"FAIL {name}.{key}")
                traceback.print_exc()
print(f"{count - failed} of {count} passed")
sys.exit(1 if failed or not count else 0)
