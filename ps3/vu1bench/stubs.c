/* Stubs de las funciones de gs.c que referencia vu1.c fuera de VU_VFPU.
 * El banco solo mide el interprete: no dibuja ni usa los caminos nativos. */
#include "rt.h"

char *ps2A, *ps2B;

int gs_debug, gs_skip, gs_native, gs_ge3d = 1, gs_zband, gs_dstale_ok = 1;
int r13_offmask, r13_dbg, r14_dbg, r14_offmask, r10_offmask, rt_frames, rt_prof_fine = 1, rt_zone_on, rt_zone_fine;
u32_ rt_prof_acc[8];
int gs_zhud = 1;
zseg_t zseg_lo[256], zseg_hi[4];
struct g3lastfast g3_lastfast;

#ifndef __PPU__
__attribute__((weak)) void rt_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
}
#endif
void rt_fatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    abort();
}
/* reloj del perfil fino de VU1 (microsegundos, sin signo de 32 bits): lo usa vu1.c si rt_prof_fine != 0 */
#ifdef __PPU__
static inline unsigned long long prof_now_us(void) { unsigned long long t; __asm__ volatile ("mftb %0" : "=r"(t)); return t / 80ull; }   /* timebase ~79,8 MHz */
#else
#include <time.h>
static inline unsigned long long prof_now_us(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (unsigned long long)ts.tv_sec * 1000000ull + (unsigned long long)ts.tv_nsec / 1000ull; }
#endif
int rt_prof(int c) { if (c >= 0 && c < 8) rt_prof_acc[c] = (u32_)prof_now_us(); return 0; }
int rt_zone_pf(int c) { (void)c; return 0; }
int rt_zone_sw(int z) { (void)z; return -1; }
void rt_zone_back(int o) { (void)o; }

int gs_layer_no(void) { return 0; }
void gs_r14_regs(u64_ *o) { (void)o; }
void gs_dstale_setadc(int a0, int a1) { (void)a0; (void)a1; }
void gs_g3_note(int what) { (void)what; }
int gs_mat_direct(const u32_ *tag, int n) { (void)tag; (void)n; return 0; }
int gs_direct_begin(const u32_ *tag, int n, gsd_t *d) { (void)tag; (void)n; (void)d; return 0; }
void gs_direct_end(gsd_t *d, u32_ z, int a, int p) { (void)d; (void)z; (void)a; (void)p; }
int gs_g3_begin(const u32_ *tag, int *t, int *x) { (void)tag; (void)t; (void)x; return 0; }
int gs_g3_draw(void *e, const float *m, u32_ g, float z0, float z1, int zf, int xyzf,
               const float *a, const float *b, const float *c, u32_ mc, const u8_ *f)
{ (void)e; (void)m; (void)g; (void)z0; (void)z1; (void)zf; (void)xyzf; (void)a; (void)b; (void)c; (void)mc; (void)f; return 0; }
void *gs_g3_get(const u32_ *h, int n, int k, int t, const float *cs, const u32_ *ta, int c)
{ (void)h; (void)n; (void)k; (void)t; (void)cs; (void)ta; (void)c; return 0; }
const float *gs_g3_bb(void *e) { (void)e; return 0; }
int gs_g3_dep(void *e) { (void)e; return 0; }
int gs_g3_refused(void *e) { (void)e; return 0; }
void gs_g3_refuse(void *e) { (void)e; }
int gs_g3_xy_ok(const float *a, const float *b) { (void)a; (void)b; return 1; }
int gs_r13_vtx(void *s, const u32_ *h, const float *v, const u32_ *t, u32_ m, int c, u32_ g, u32_ vi, u32_ *col, int chk)
{ (void)s; (void)h; (void)v; (void)t; (void)m; (void)c; (void)g; (void)vi; (void)col; (void)chk; return 0; }
int gs_g3_fast(const u32_ *h, int k, int n, const float *v, const u32_ *t, u32_ m, int c, u32_ g, u32_ vi, u32_ *col)
{ (void)h; (void)k; (void)n; (void)v; (void)t; (void)m; (void)c; (void)g; (void)vi; (void)col; return 0; }
