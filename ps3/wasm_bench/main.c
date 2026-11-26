/* Arnes del microbenchmark wasm2c. Mide cada nucleo nativo y por wasm2c (con y sin comprobacion de limites), compara
 * sumas de control y escribe el informe. Se construye para PS3 (PPU) y para x86 (referencia). */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#ifdef __PPC64__
#include <lv2/process.h>
#include <lv2/sysfs.h>
#include <sys/systime.h>
#include <sys/file.h>
#else
#include <time.h>
#endif
#ifndef VARIANT
#define VARIANT "chk"
#endif
#include "wasm-rt.h"
#include "kernels_w2c.h"
#include "kernelsn_w2c.h"

extern void k_setup(void);
extern uint32_t k_lz(uint32_t), k_trig(uint32_t), k_xform(uint32_t), k_walk(uint32_t);

static char report[8192];
static size_t rl;
static void out(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void out(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    rl += (size_t)vsnprintf(report + rl, sizeof report - rl, fmt, ap);
    va_end(ap);
    va_start(ap, fmt); vprintf(fmt, ap); va_end(ap);
}

static double now_ns(void)
{
#ifdef __PPC64__
    uint64_t t; __asm__ volatile ("mftb %0" : "=r"(t));
    static double hz;
    if (!hz) hz = (double)sysGetTimebaseFrequency();
    return (double)t * 1e9 / hz;
#else
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e9 + (double)ts.tv_nsec;
#endif
}

typedef uint32_t (*kfn)(uint32_t);
static w2c_kernels W;
static w2c_kernelsn WN;
static uint32_t w_lz(uint32_t r)    { return w2c_kernels_k_lz(&W, r); }
static uint32_t w_trig(uint32_t r)  { return w2c_kernels_k_trig(&W, r); }
static uint32_t w_xform(uint32_t r) { return w2c_kernels_k_xform(&W, r); }
static uint32_t w_walk(uint32_t r)  { return w2c_kernels_k_walk(&W, r); }
static uint32_t n_lz(uint32_t r)    { return w2c_kernelsn_k_lz(&WN, r); }
static uint32_t n_trig(uint32_t r)  { return w2c_kernelsn_k_trig(&WN, r); }
static uint32_t n_xform(uint32_t r) { return w2c_kernelsn_k_xform(&WN, r); }
static uint32_t n_walk(uint32_t r)  { return w2c_kernelsn_k_walk(&WN, r); }

/* repeticiones hasta pasar de ~0,25 s, luego mediana de 5 */
static double time_per_rep(kfn f, uint32_t *reps_out, uint32_t *sum)
{
    uint32_t reps = 1;
    for (;;) {
        double t0 = now_ns(); *sum = f(reps); double dt = now_ns() - t0;
        if (dt > 2.5e8 || reps > (1u << 26)) break;
        reps *= 2;
    }
    double s[5];
    for (int i = 0; i < 5; i++) { double t0 = now_ns(); (void)f(reps); s[i] = (now_ns() - t0) / reps; }
    for (int i = 0; i < 5; i++) for (int j = i + 1; j < 5; j++) if (s[j] < s[i]) { double t = s[i]; s[i] = s[j]; s[j] = t; }
    *reps_out = reps;
    return s[2];
}

int main(void)
{
#ifdef __PPC64__
    sysLv2FsMkdir("/dev_hdd0/tmp", 0777);
#endif
    wasm_rt_init();
    wasm2c_kernels_instantiate(&W);
    wasm2c_kernelsn_instantiate(&WN);
    out("[wbench] %s, unidad = ns por repeticion del nucleo\n",
#ifdef __PPC64__
        "PS3 PPU"
#else
        "x86 host"
#endif
    );
    k_setup();
    w2c_kernels_k_setup(&W);
    w2c_kernelsn_k_setup(&WN);
    static const struct { const char *name; kfn nat; kfn w2c; kfn w2cn; const char *unit; } K[] = {
        { "lz (real, 4096 B)",       k_lz, w_lz, n_lz,    "4096 B" },
        { "trig (real nl_math)",     k_trig, w_trig, n_trig,  "atan2+sin+cos" },
        { "xform (1024 vtx, sint.)", k_xform, w_xform, n_xform, "1024 vtx" },
        { "walk (512 nodos, sint.)", k_walk, w_walk, n_walk,  "512 nodos" },
    };
    for (unsigned i = 0; i < sizeof K / sizeof K[0]; i++) {
        uint32_t rn, rw, sn, sw;
        sn = K[i].nat(50); sw = K[i].w2c(50);     /* misma secuencia de llamadas sobre estado recien creado */
        uint32_t cn = sn, cw = sw, cx = K[i].w2cn(50);
        double tn = time_per_rep(K[i].nat, &rn, &sn);
        double tw = time_per_rep(K[i].w2c, &rw, &sw);
        double tx = time_per_rep(K[i].w2cn, &rw, &sw);
        out("%-26s nativo %9.1f ns | wasm2c %9.1f ns x%.2f | sin limites %9.1f ns x%.2f | suma %s\n", K[i].name, tn, tw,
            tw / tn, tx, tx / tn, (cn == cw && cn == cx ? "IGUAL" : "DISTINTA"));
    }
#ifdef __PPC64__
    {
        s32 fd = -1; u64 w = 0;
        if (sysLv2FsOpen("/dev_hdd0/game/CVS2WB001/USRDIR/wbench.txt", SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fd, 0666, NULL, 0) == 0 && fd >= 0) {
            sysLv2FsWrite(fd, report, rl, &w); sysLv2FsClose(fd);
        }
        if (sysLv2FsOpen("/dev_hdd0/tmp/wbench.txt", SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC, &fd, 0666, NULL, 0) == 0 && fd >= 0) {
            sysLv2FsWrite(fd, report, rl, &w); sysLv2FsClose(fd);
        }
        fflush(stdout);
        sysProcessExit(0);
    }
#endif
    return 0;
}
