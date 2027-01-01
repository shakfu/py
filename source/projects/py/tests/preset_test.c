// SPDX-License-Identifier: MIT
// preset_test.c: py_preset_call.h against a variadic function that reads its
// arguments as Max's preset_store() does.

#include "../py_preset_call.h"

#include <stdarg.h>
#include <stdio.h>

static int64_t got[PRESET_MAX_ATOMS];

static void store(char* fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    for (int i = 0; fmt[i]; i++) {
        if (fmt[i] == 'f') {
            double d = va_arg(ap, double);
            memcpy(&got[i], &d, sizeof(d));
        } else if (fmt[i] == 'l') {
            got[i] = va_arg(ap, int);
        } else {
            got[i] = (int64_t)(intptr_t)va_arg(ap, void*);
        }
    }
    va_end(ap);
}

int main(void)
{
    unsigned seed = 1;
    // Every length, with random mixes of types.
    for (int run = 0; run < 20000; run++) {
        char fmt[PRESET_MAX_ATOMS + 1] = {0};
        int64_t slots[PRESET_MAX_ATOMS] = {0};
        int n = run % (PRESET_MAX_ATOMS + 1);
        for (int i = 0; i < n; i++) {
            seed = seed * 1103515245u + 12345u;
            unsigned r = seed >> 16;
            fmt[i] = "olsf"[(r >> 4) % (run % 3 ? 4 : 3 + run % 2)];
            if (fmt[i] == 'f') {
                double d = r / -7.0;
                memcpy(&slots[i], &d, sizeof(d));
            } else {
                slots[i] = fmt[i] == 'l' ? -(int64_t)r : ((int64_t)r << 24) + i;
            }
        }
        preset_call(store, fmt, slots);
        if (memcmp(got, slots, n * sizeof(int64_t)) != 0) {
            fprintf(stderr, "wrong arguments for \"%s\"\n", fmt);
            return 1;
        }
    }
    printf("preset_test: ok\n");
    return 0;
}
