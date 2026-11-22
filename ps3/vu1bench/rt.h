/* Shim minimo de rt.h para el banco de VU1 (tarea 2.3).
 * Copia los tipos y macros que usa upstream/src/vu1.c sin depender de PSP. */
#ifndef CVS2_VU1BENCH_RT_H
#define CVS2_VU1BENCH_RT_H

#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <stdarg.h>
#include <math.h>

typedef unsigned char u8_;
typedef unsigned short u16_;
typedef unsigned int u32_;
typedef unsigned long long u64_;
typedef short s16_;
typedef long long s64_;

extern char *ps2A, *ps2B;
#define PS2_CODE_END 0x36b048u
#define PS2_SPLIT    0x3efc70u
#define PS2A(a) ((u32_)(unsigned long)(ps2A + ((a) - PS2_CODE_END)))
#define PS2B(a) ((u32_)(unsigned long)(ps2B + ((a) - PS2_SPLIT)))
#define PSP2PS2A(p) ((u32_)(unsigned long)(p) - (u32_)(unsigned long)ps2A + PS2_CODE_END)
#define ps2_hw_ee ((char *)0)
#define ps2_hw_gs ((char *)0)

void rt_log(const char *fmt, ...);
void rt_fatal(const char *fmt, ...);
extern int rt_frames, rt_prof_fine, rt_zone_on, rt_zone_fine;
int rt_prof(int c);
extern u32_ rt_prof_acc[8];
int rt_zone_pf(int c);
int rt_zone_sw(int z);
void rt_zone_back(int o);
#define rt_proff(c) 0
#define rt_zonef(z) (-1)
#define rt_zone(z) (-1)

static inline u32_ zmap_old(u32_ z) { return z; }
static inline u32_ zmap(u32_ z) { return z; }
static inline float gsf(u32_ b) { union { u32_ i; float f; } u; u.i = b; return u.f; }
static inline u32_ dbl8(u32_ c) { return c; }

typedef struct { float u, v; u32_ c; float x, y, z; } pv_t;
typedef struct { u32_ z0; u16_ f; u16_ sh; } zseg_t;
extern int gs_zhud;
extern zseg_t zseg_lo[256], zseg_hi[4];
typedef struct g3ent g3ent_t;
typedef struct { pv_t *base, *v; u16_ *ix; int i0, i1, cnt, idx, type, tris, textured, xyzf, xo, yo, n; float sx, sy, tw, th; } gsd_t;

struct vu1_stats { int runs, instr, xgkick, badop, bail; };
extern int gs_skip, gs_native, gs_ge3d, gs_zband, gs_dstale_ok, r13_offmask, r13_dbg;
extern int gs_debug;
extern u32_ vu1_mem[0x1000];
void vu1_init(void);
void vu1_mpg(int addr, const u32_ *data, int ninstr);
void vu1_mscal(int addr);
void vu1_vifcode(int cmd, int imm);
void vu1_stmask(u32_ m);
void vu1_strow(const u32_ *p);
void vu1_stcol(const u32_ *p);
int vu1_unpack_words(int cmd, int num);
void vu1_unpack(int cmd, int imm, int num, const u32_ *data);
int vu1_top(void);
void vu1_report(void);

int gs_direct_begin(const u32_ *tag, int n, gsd_t *d);
void gs_direct_end(gsd_t *d, u32_ last_z, int last_adc, int prev_adc);
int gs_g3_begin(const u32_ *tag, int *textured, int *xyzf);
int gs_g3_draw(void *e, const float *mscr, u32_ gen, float z0, float z1, int zflat, int xyzf,
               const float *smin, const float *smax, const float *tm, u32_ matc, const u8_ *fl);
void *gs_g3_get(const u32_ *hd, int n, int kind, int textured, const float *cscale, const u32_ *tail, int cut);
const float *gs_g3_bb(void *e);
int gs_g3_dep(void *e);
int gs_g3_refused(void *e);
void gs_g3_refuse(void *e);
int gs_g3_xy_ok(const float *smin, const float *smax);
void gs_g3_note(int what);
void gs_dstale_setadc(int a0, int a1);
int gs_mat_direct(const u32_ *tag, int n);
void gs_path1(const u32_ *mem, int addr);
int gs_layer_no(void);
void gs_r14_regs(u64_ *o);
int gs_r13_vtx(void *s, const u32_ *hd, const float *vfp, const u32_ *tailsrc, u32_ tailmatc,
               int cut, u32_ gen, u32_ vi15, u32_ *colp, int chk);
int gs_g3_fast(const u32_ *hd, int kind, int n, const float *vfp, const u32_ *tailsrc,
               u32_ tailmatc, int cut, u32_ gen, u32_ vi15, u32_ *colp);
struct g3lastfast { const u32_ *hd; void *e; u16_ prim; u8_ xyzf; };
typedef struct r13step { const u32_ *p; g3ent_t *e; void *prog; u16_ prim, n; u8_ xyzf, num, pad[2]; } r13step_t;
extern struct g3lastfast g3_lastfast;

#endif
