/* Nucleo del banco VU1: lo usan el ejecutable x86 y el paquete de PS3.
 *
 * Mide dos caminos sobre el mismo microcodigo:
 *   vu1i  interprete de upstream/src/vu1.c (sin caminos nativos)
 *   vu1n  traduccion nativa de vurec.py (C escalar, el mismo traductor que
 *         usa el build de PSP con VU_VFPU)
 * y verifica una vez que ambos dejan el mismo estado (gs_debug & 128).
 */
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#include "rt.h"

extern struct vu1_stats vu1_st;
extern u32_ vu1_mem[0x1000];
extern int vu1_native;
extern int r14_offmask;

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

/* carga el microcodigo en segmentos de 256 instrucciones (limite de vu1_mpg)
 * y hace que PSP2PS2A() devuelva exactamente `src` para que prog_resolve()
 * encuentre la traduccion nativa. */
static void load_blob(const struct vu1_blob *b, uint32_t src)
{
    ps2A = (char *)b->w - (src - PS2_CODE_END);
    for (int a = 0; a < b->n; a += 256) {
        int cnt = b->n - a;
        if (cnt > 256) cnt = 256;
        vu1_mpg(a, b->w + a * 2, cnt);
    }
}

static uint64_t measure(const struct vu1_blob *b, int runs, int native,
                        const char *tag, void (*out)(const char *))
{
    vu1_native = native;
    /* src distinto para el interprete: fuerza prog_dirty=1 y deja cur_prog=0
     * (con vu1_native=0 prog_resolve devuelve 0). */
    uint32_t src = native ? b->src : (b->src ^ 0x40000u);
    load_blob(b, src);
    uint64_t i0 = (uint64_t)vu1_st.instr;
    uint64_t t0 = now_ns();
    for (int k = 0; k < runs; k++) vu1_mscal(0);
    uint64_t t1 = now_ns();
    uint64_t di = (uint64_t)vu1_st.instr - i0;
    double ns = (double)(t1 - t0);
    char line[256];
    snprintf(line, sizeof line, "%s %-20s n=%3d runs=%d instr=%llu instr/run=%.1f"
             " ns/instr=%.2f ns/run=%.0f", tag, b->name, b->n, runs,
             (unsigned long long)di, (double)di / runs,
             di ? ns / (double)di : 0.0, ns / runs);
    if (out) out(line); else printf("%s\n", line);
    return di;
}

void vu1bench_run(int runs, void (*out)(const char *))
{
    if (runs < 1) runs = 1;
    vu1_init();
    /* sin el atajo de inicializacion r14: queremos el programa completo */
    r14_offmask |= 2;
    char line[256];
    snprintf(line, sizeof line, "vu1bench: %d programas, %d ejecuciones", NVU1BLOBS, runs);
    if (out) out(line); else printf("%s\n", line);
    for (int p = 0; p < NVU1BLOBS; p++) {
        const struct vu1_blob *b = &vu1_blobs[p];
        fill_mem(0x1234u + (uint32_t)p);
        uint64_t ii = measure(b, runs, 0, "vu1i", out);
        if (!b->native) {
            snprintf(line, sizeof line, "vu1n %-20s sin traduccion nativa", b->name);
            if (out) out(line); else printf("%s\n", line);
            continue;
        }
        uint64_t ni = measure(b, runs, 1, "vu1n", out);
        if (!ii || !ni) {
            snprintf(line, sizeof line, "vu1  %-20s AVISO: instr=0 (i=%llu n=%llu)",
                     b->name, (unsigned long long)ii, (unsigned long long)ni);
            if (out) out(line); else printf("%s\n", line);
        }
    }
    /* verificacion nativa contra el interprete (una ejecucion por programa) */
    vu1_native = 1;
    gs_debug |= 128;
    for (int p = 0; p < NVU1BLOBS; p++) {
        const struct vu1_blob *b = &vu1_blobs[p];
        if (!b->native) continue;
        fill_mem(0x5678u + (uint32_t)p);
        load_blob(b, b->src);
        vu1_mscal(0);
    }
    gs_debug &= ~128;
    vu1_report();
}
