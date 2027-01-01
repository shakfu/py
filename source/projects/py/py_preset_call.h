// SPDX-License-Identifier: MIT
// py_preset_call.h: call Max's variadic preset_store() with arguments built at run
// time. Max exports no form that takes atoms. No Max headers, so
// tests/preset_test.c runs on every platform.

#ifndef PY_PRESET_CALL_H
#define PY_PRESET_CALL_H

#include <stdint.h>
#include <string.h>

// preset_store() fills a fixed array of 32 atoms without a check.
#define PRESET_MAX_ATOMS 32

typedef void (*preset_store_fn)(char* fmt, ...);

// Slot i holds what fmt[i] names: an integer, a pointer, or for 'f' the bits
// of a double. fmt has at most PRESET_MAX_ATOMS letters.
static void preset_call(preset_store_fn store, char* fmt, const int64_t* slots)
{
    int64_t m[PRESET_MAX_ATOMS] = {0};  // passed in memory
#define M8(i) m[i], m[i + 1], m[i + 2], m[i + 3], m[i + 4], m[i + 5], m[i + 6], m[i + 7]

#if defined(__x86_64__) && !defined(_WIN32)
    // System V: the first 5 integers after fmt and the first 8 doubles go in
    // registers. The rest go in memory, in order, whatever their type.
    int64_t g[5] = {0};
    double f[8] = {0};
    int ng = 0, nf = 0, nm = 0;
    for (int i = 0; fmt[i]; i++) {
        if (fmt[i] == 'f' && nf < 8) {
            memcpy(&f[nf++], &slots[i], sizeof(double));
        } else if (fmt[i] != 'f' && ng < 5) {
            g[ng++] = slots[i];
        } else {
            m[nm++] = slots[i];
        }
    }
    store(fmt, g[0], g[1], g[2], g[3], g[4], f[0], f[1], f[2], f[3], f[4], f[5], f[6], f[7],
          M8(0), M8(8), M8(16), M8(24));
#else
    // Apple arm64 and Windows: every variadic argument has one 8-byte slot, and
    // a double can be passed as its bits.
    memcpy(m, slots, strlen(fmt) * sizeof(int64_t));
    store(fmt, M8(0), M8(8), M8(16), M8(24));
#endif
#undef M8
}

#endif // PY_PRESET_CALL_H
