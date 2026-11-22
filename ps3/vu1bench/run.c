/* Nucleo del banco VU1: lo usan el ejecutable x86 y el paquete de PS3. */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "rt.h"

extern struct vu1_stats vu1_st;
extern u32_ vu1_mem[0x1000];

#include "vu1code.inc"

static uint64_t now_ns(void)
{
#ifdef __PPU__
    uint64_t t;
    extern uint64_t bench_hz;
    __asm__ volatile ("mftb %0" : "=r"(t));
    return bench_hz ? t * 1000000000ull / bench_hz : t;
#else
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#endif
}

static void fill_mem(uint32_t seed)
{
    union { float f; uint32_t u; } x;
    for (int i = 0; i < 0x1000; i++) {
        seed = seed * 1664525u + 1013904223u;
        if ((i & 3) == 3) x.f = 1.0f;
        else x.f = (float)((int)(seed >> 16) % 2000 - 1000) * 0.01f;
        vu1_mem[i] = x.u;
    }
}


void vu1bench_run(int runs, void (*out)(const char *))
{
    if (runs < 1) runs = 1;
    if (!out) out = 0;
    vu1_init();
    char line[256];
    snprintf(line, sizeof line, "vu1bench: %d programas, %d ejecuciones", NVU1BLOBS, runs);
    if (out) out(line); else printf("%s\n", line);
    for (int p = 0; p < NVU1BLOBS; p++) {
        const struct vu1_blob *b = &vu1_blobs[p];
        fill_mem(0x1234u + (uint32_t)p);
        int n0 = b->n < 256 ? b->n : 256;
        vu1_mpg(0, b->w, n0);
        if (b->n > 256) vu1_mpg(256, b->w + 512, b->n - 256);
        uint64_t i0 = (uint64_t)vu1_st.instr;
        uint64_t t0 = now_ns();
        for (int k = 0; k < runs; k++) vu1_mscal(0);
        uint64_t t1 = now_ns();
        uint64_t di = (uint64_t)vu1_st.instr - i0;
        double ns = (double)(t1 - t0);
        snprintf(line, sizeof line, "vu1 %-20s n=%3d runs=%d instr=%llu instr/run=%.1f ns/instr=%.2f ns/run=%.0f",
                 b->name, b->n, runs, (unsigned long long)di, (double)di / runs,
                 di ? ns / (double)di : 0.0, ns / runs);
        if (out) out(line); else printf("%s\n", line);
    }
}
