/* Banco del interprete VU1 (tarea 2.3).
 *
 * Carga los microprogramas reales del juego (generados por
 * scripts/gen_vu1_code.py) y ejecuta vu1_mscal() con datos sinteticos.  Mide
 * instrucciones VU1 y ns/instruccion; no dibuja ni usa los caminos nativos.
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "rt.h"

extern struct vu1_stats vu1_st;
extern u32_ vu1_mem[0x1000];
void vu1_report(void);
void vu1_dump(int from, int n);

#include "vu1code.inc"

static uint64_t now_ns(void)
{
#ifdef __PPU__
    uint64_t t;
    __asm__ volatile ("mftb %0" : "=r"(t));
    return t;                       /* el llamante divide por la frecuencia */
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

static void scan(void)
{
    for (int p = 0; p < NVU1BLOBS; p++) {
        const struct vu1_blob *b = &vu1_blobs[p];
        if (b->n < 200) continue;
        fill_mem(0x1234u + (uint32_t)p);
        int n0 = b->n < 256 ? b->n : 256;
        vu1_mpg(0, b->w, n0);
        if (b->n > 256) vu1_mpg(256, b->w + 512, b->n - 256);
        uint64_t best = 0; int bestpc = -1;
        for (int pc = 0; pc < b->n; pc++) {
            uint64_t i0 = (uint64_t)vu1_st.instr;
            vu1_mscal(pc);
            uint64_t d = (uint64_t)vu1_st.instr - i0;
            if (d > best) { best = d; bestpc = pc; }
        }
        printf("%-20s n=%3d mejor pc=%3d instr=%llu\n", b->name, b->n, bestpc, (unsigned long long)best);
    }
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "scan")) { scan(); return 0; }
    int runs = argc > 1 ? atoi(argv[1]) : 200;
    if (runs < 1) runs = 1;

    vu1_init();
    printf("vu1bench: %d programas, %d ejecuciones por programa\n", NVU1BLOBS, runs);
    for (int p = 0; p < NVU1BLOBS; p++) {
        const struct vu1_blob *b = &vu1_blobs[p];
        fill_mem(0x1234u + (uint32_t)p);
        memset(vu1_mem, 0, 0);      /* el programa parte de datos limpios */
        fill_mem(0x1234u + (uint32_t)p);

        int n0 = b->n < 256 ? b->n : 256;
        vu1_mpg(0, b->w, n0);
        if (b->n > 256) vu1_mpg(256, b->w + 512, b->n - 256);

        uint64_t i0 = (uint64_t)vu1_st.instr;
        uint64_t t0 = now_ns();
        for (int k = 0; k < runs; k++) {
            vu1_mscal(0);
        }
        uint64_t t1 = now_ns();
        uint64_t di = (uint64_t)vu1_st.instr - i0;
        double ns = (double)(t1 - t0);
        printf("%-20s n=%3d runs=%d instr=%llu instr/run=%.1f ns/instr=%.2f ns/run=%.0f\n",
               b->name, b->n, runs, (unsigned long long)di,
               (double)di / runs, di ? ns / (double)di : 0.0, ns / runs);
    }
    return 0;
}
