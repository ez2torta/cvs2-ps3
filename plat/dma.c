/* Colas DMA del EE: recorrido de etiquetas y separacion VIF1/GIF.
 *
 * Ver include/dma.h.  Esta primera version no dibuja ni ejecuta la VU1:
 * recorre las mismas cadenas que recorreria el runtime de PSP y cuenta el
 * trabajo (etiquetas, palabras VIF, paquetes GIF) para saber que hay que
 * portar en 2.1/2.3.  Los ganchos vif_* y gif_* son donde entrara el
 * interprete.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "runtime.h"
#include "dma.h"
#include "plat.h"
#include "gs_soft.h"

/* VU1 + VIF1 (upstream/src/vu1.c, compilado con ps3/vu1bench) */
void vu1_mpg(int addr, const uint32_t *data, int ninstr);
void vu1_mscal(int addr);
void vu1_vifcode(int cmd, int imm);
void vu1_stmask(uint32_t m);
void vu1_strow(const uint32_t *p);
void vu1_stcol(const uint32_t *p);
void vu1_unpack(int cmd, int imm, int num, const uint32_t *data);
int  vu1_unpack_words(int cmd, int num);

/* 1 = los paquetes alimentan a VU1 y al GS por software; 0 = solo se cuentan */
int dma_gs_on;

/* perfil por entrada de MSCAL: veces, ticks (PPU) / ns (PC) e instrucciones VU1; se vuelca cada 600 frames */
struct vu1_stats { int runs, instr, xgkick, badop, bail; };
extern struct vu1_stats vu1_st;
#define MSC_N 2048
static struct { uint32_t n; uint64_t ticks, instr; } msc[MSC_N];
static uint64_t msc_clock(void)
{
#ifdef __PPU__
    uint64_t t; __asm__ volatile ("mftb %0" : "=r"(t)); return t;
#else
    struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
#endif
}
static void msc_report(uint64_t frame)
{
    int top[8] = {0}, i, k; uint64_t tot = 0, totn = 0, toti = 0;
    for (i = 0; i < MSC_N; i++) { tot += msc[i].ticks; totn += msc[i].n; toti += msc[i].instr; }
    for (k = 0; k < 8; k++) { int b = -1; for (i = 0; i < MSC_N; i++) { int d = 0, j; for (j = 0; j < k; j++) if (top[j] == i) d = 1; if (!d && msc[i].ticks && (b < 0 || msc[i].ticks > msc[b].ticks)) b = i; } if (b < 0) break; top[k] = b; }
    plat_log("vu1prof: f=%llu mscal=%llu instr=%llu ticks=%llu", (unsigned long long)frame, (unsigned long long)totn, (unsigned long long)toti, (unsigned long long)tot);
    for (k = 0; k < 8 && msc[top[k]].ticks; k++)
        plat_log("  [%03x] n=%u instr=%llu %.0f%%", top[k], msc[top[k]].n, (unsigned long long)msc[top[k]].instr, tot ? 100.0 * (double)msc[top[k]].ticks / (double)tot : 0.0);
    memset(msc, 0, sizeof msc);
}

/* perfilador: ticks del timebase (solo PPU) acumulados por categoria */
uint64_t prof_vu1, prof_gs, prof_present;
static inline uint64_t prof_tb(void)
{
#ifdef __PPU__
    uint64_t t; __asm__ volatile ("mftb %0" : "=r"(t)); return t;
#else
    return 0;
#endif
}

#define SCRATCH_BASE 0x70000000u
#define SCRATCH_SIZE 0x00004000u

struct dma_stats dma_stat;

static FILE *dump_f;
static uint32_t dump_words;

void dma_dump_enable(const char *path)
{
    dump_f = fopen(path, "wb");
    dump_words = 0;
}
void dma_dump_close(void)
{
    if (dump_f) { fclose(dump_f); dump_f = 0; }
}

static inline void dump32(uint32_t v)
{
    if (!dump_f) return;
    fwrite(&v, 4, 1, dump_f);
    dump_words++;
}

/* direccion de etiqueta/dato -> direccion lineal del guest */
static inline uint32_t dma_map(uint32_t a)
{
    /* El frontend reubica la scratchpad del EE en 0x00010000.  La cadena se
       lanza con el alias uncached (bit 31), como en el runtime de PSP. */
    if (a & 0x80000000u) return 0x00010000u + (a & 0x3ff0u);
    /* direccion fisica del guest (64 MB); no usar 0x1fffffff: en PS3
       0x10000000+ cae en la pagina de hardware, no en RAM. */
    return a & 0x0fffffffu;
}

/* ------------------------------------------------------------- VIF1 ---- */
static struct {
    int cmd, num, imm, left;
    uint32_t buf[1032];
    int bufn;
} vif;

static int vif_unpack_words(int cmd, int num)
{
    if (dma_gs_on && cmd >= 0x60) return vu1_unpack_words(cmd, num);   /* tiene en cuenta CYCLE */
    if (!num) num = 0x100;                 /* 0 = 256 en VIF */
    switch (cmd) {
    case 0x60: return (num * 4 + 3) / 4;   /* S_32   */
    case 0x61: return (num * 2 + 3) / 4;   /* S_16   */
    case 0x62: return (num + 3) / 4;       /* S_8    */
    case 0x64: return num * 2;             /* V2_32  */
    case 0x65: return (num * 3 + 3) / 4;   /* V2_16  */
    case 0x66: return (num + 3) / 4;       /* V2_8   */
    case 0x68: return num * 3;             /* V3_32  */
    case 0x69: return (num * 5 + 3) / 4;   /* V3_16  */
    case 0x6a: return (num * 3 + 3) / 4;   /* V3_8   */
    case 0x6c: return num * 4;             /* V4_32  */
    case 0x6d: return num * 2;             /* V4_16  */
    case 0x6e: return num;                 /* V4_8   */
    case 0x6b: return (num + 3) / 4;       /* V4_5   */
    case 0x67: return (num * 2 + 3) / 4;   /* V4_4   */
    default:   return num;
    }
}

uint32_t vif_src_end;
static void vif_payload(const uint32_t *p, int n)
{
    switch (vif.cmd) {
    case 0x20: dma_stat.vif_stmask++; if (dma_gs_on) vu1_stmask(p[0]); break;
    case 0x30: dma_stat.vif_strow++; if (dma_gs_on) vu1_strow(p); break;
    case 0x31: dma_stat.vif_stcol++; if (dma_gs_on) vu1_stcol(p); break;
    case 0x4a: dma_stat.vif_mpg++; dma_stat.vif_mpg_words += (uint32_t)n;
               for (int i = 0; i < n; i++) dump32(p[i]);
               if (dma_gs_on) { static int pl; if (getenv("CVS2_VIFLOG") && pl++ < 20) fprintf(stderr, "VIF MPG imm=%04x n=%d\n", vif.imm, n); {   /* vu1.c identifica cada microprograma por su direccion de origen en la memoria del juego (PSP2PS2A): se la damos
                  * ajustando ps2A para que el buffer temporal "este" donde estaba en la RAM del guest. Sin esto nunca hay coincidencia
                  * y todo se interpreta. gs_debug 0x2000000 desactiva el modo diferido (guardaria un puntero al buffer temporal). */
                 extern char *ps2A; extern int gs_debug, vu1_native; static int vinit;
                 uint32_t gsrc = vif_src_end - (uint32_t)n * 4u;
                 if (!vinit) { const char *e = getenv("CVS2_VU1_NATIVE"); vinit = 1; gs_debug |= 0x2000000; if (e && *e == '0') vu1_native = 0; }
                 ps2A = (char *)((uintptr_t)p - (uintptr_t)(gsrc - 0x36b048u));
                 vu1_mpg(vif.imm, p, n / 2); } }
               break;
    case 0x50:
    case 0x51: dma_stat.vif_direct += (uint32_t)n / 4; if (dma_gs_on) gsw_gif_words(2, p, n & ~3); break;
    default:
        if (vif.cmd >= 0x60) {
            dma_stat.vif_unpack[vif.cmd & 15]++;
            if (dma_gs_on) {
                extern uint64_t plat_frames; static int ul; if (getenv("CVS2_VIFLOG") && plat_frames >= 900 && ul++ < 40) fprintf(stderr, "VIF UNPACK src=%08x..%08x cmd=%02x imm=%04x num=%d n=%d [%08x %08x %08x %08x]\n", vif_src_end - (uint32_t)n * 4u, vif_src_end, vif.cmd, vif.imm, vif.num, n, p[0], n > 1 ? p[1] : 0, n > 2 ? p[2] : 0, n > 3 ? p[3] : 0);
                vu1_unpack(vif.cmd, vif.imm, vif.num, p);
            }
        }
        else dma_stat.vif_other++;
        break;
    }
}

/* mete palabras VIF ya leidas del guest; el estado persiste entre etiquetas */
static void vif_word(uint32_t w)
{
    if (vif.left > 0) {
        if (vif.bufn < (int)(sizeof vif.buf / sizeof vif.buf[0])) vif.buf[vif.bufn++] = w;
        vif.left--;
        if ((vif.cmd == 0x50 || vif.cmd == 0x51) && vif.left && vif.bufn >= 1024) {
            /* DIRECT largo (subidas de textura): se envia al GS por trozos de 256 qwords */
            dma_stat.vif_direct += (uint32_t)vif.bufn / 4;
            if (dma_gs_on) gsw_gif_words(2, vif.buf, vif.bufn);
            vif.bufn = 0;
        }
        if (!vif.left) { vif_payload(vif.buf, vif.bufn); vif.bufn = 0; }
        return;
    }
    if (!w) return;
    vif.cmd = (w >> 24) & 0x7f;
    vif.num = (w >> 16) & 0xff;
    vif.imm = w & 0xffff;
    if (vif.cmd >= 0x60) {
        vif.left = vif_unpack_words(vif.cmd, vif.num);
        vif.bufn = 0;
        if (!vif.left) { dma_stat.vif_unpack[vif.cmd & 15]++; }
    } else switch (vif.cmd) {
    case 0x20: vif.left = 1; vif.bufn = 0; break;
    case 0x30:
    case 0x31: vif.left = 4; vif.bufn = 0; break;
    case 0x4a: vif.left = (vif.num ? vif.num : 256) * 2; vif.bufn = 0; break;
    case 0x50:
    case 0x51: vif.left = (vif.imm ? vif.imm : 65536) * 4; if (vif.left > 262144) vif.left = 262144; vif.bufn = 0; break;
    case 0x01: case 0x02: case 0x03: case 0x04: case 0x05:
        if (dma_gs_on) { extern uint64_t plat_frames; static int vl; if (getenv("CVS2_VIFLOG") && plat_frames >= 900 && vl++ < 30) fprintf(stderr, "VIF CODE %02x imm=%04x\n", vif.cmd, vif.imm); vu1_vifcode(vif.cmd, vif.imm); }
        break;
    case 0x14:
    case 0x15:
    case 0x17: dma_stat.vif_mscal++;
        if (dma_gs_on) {
            extern uint64_t plat_frames; static int ml; if (getenv("CVS2_VIFLOG") && plat_frames >= 900 && ml++ < 40) fprintf(stderr, "VIF MSCAL cmd=%02x imm=%04x\n", vif.cmd, vif.imm);
            { uint64_t t0 = prof_tb(), g0 = prof_gs;
              { uint64_t m0 = msc_clock(); int i0 = vu1_st.instr; extern uint64_t plat_frames; static uint64_t lastrep;
                vu1_mscal(vif.cmd == 0x17 ? -1 : vif.imm);
                { int e = vif.cmd == 0x17 ? 0 : (vif.imm & (MSC_N - 1)); msc[e].n++; msc[e].ticks += msc_clock() - m0; msc[e].instr += (uint32_t)(vu1_st.instr - i0); }
                if (plat_frames >= lastrep + 900) { extern void vu1_report(void); lastrep = plat_frames; vu1_report(); } }
              prof_vu1 += prof_tb() - t0 - (prof_gs - g0); }   /* sin el GS que dispara XGKICK */
        }
        break;
    default: break;
    }
}

/* src = palabras ya copiadas del guest; addr = su direccion de origen (la usa vif_src_end) */
static void vif_feed_mem(uint32_t addr, const uint32_t *src, int nwords)
{
    int i = 0;
    const int cap = (int)(sizeof vif.buf / sizeof vif.buf[0]);
    while (i < nwords) {
        if (vif.left > 0) {
            /* dentro de una carga util (UNPACK/DIRECT/MPG...): se acumulan las palabras de una vez, sin pasar por la
             * maquina de estados palabra a palabra. Mismo comportamiento que vif_word (descarta lo que no cabe en vif.buf). */
            const int direct = (vif.cmd == 0x50 || vif.cmd == 0x51);
            int take = vif.left < nwords - i ? vif.left : nwords - i, k;
            if (direct && take > 1024 - vif.bufn) take = 1024 - vif.bufn;
            if (take < 1) take = 1;
            for (k = 0; k < take; k++) {
                uint32_t w = src[i + k];
                if (vif.bufn < cap) vif.buf[vif.bufn++] = w;
            }
            vif.left -= take; i += take;
            vif_src_end = addr + (uint32_t)i * 4u;
            if (direct && vif.left && vif.bufn >= 1024) {
                dma_stat.vif_direct += (uint32_t)vif.bufn / 4;
                if (dma_gs_on) gsw_gif_words(2, vif.buf, vif.bufn);
                vif.bufn = 0;
            }
            if (!vif.left) { vif_payload(vif.buf, vif.bufn); vif.bufn = 0; }
            continue;
        }
        vif_src_end = addr + (uint32_t)i * 4u + 4u;
        vif_word(src[i]);
        i++;
    }
    dma_stat.vif_words += (uint32_t)nwords;
}

/* ---------------------------------------------------- hilo del GS ------ */
/* El hilo del juego (EE) copia a una cola los paquetes VIF1/PATH3 y el fin de cada frame; otro hilo
 * ejecuta VIF1 + VU1 + GS (+ RSX y el flip).  Todo lo que toca el GS pasa por aqui, asi que el orden
 * se conserva.  Sin hilo (PC por defecto) cada paquete se ejecuta en el acto con el mismo codigo. */
enum { Q_VIF = 1, Q_GIF3 = 2, Q_FRAME = 3, Q_PAD = 15 };
#define QW   (1u << 20)                         /* palabras de 32 bits (4 MB) */
#define QCH  8192                               /* maximo de palabras de carga util por paquete */
static uint32_t gq[QW];
static volatile uint32_t qhead, qtail;
static volatile int qframes, qstarted, qdead;
static int gs_threaded = -1;
extern uint64_t gs_fno;

#ifdef __PPU__
#include <sys/thread.h>
#include <unistd.h>
#define QBAR() __asm__ volatile("lwsync" ::: "memory")
static void q_idle(void) { usleep(30); }
static void q_spawn(void (*fn)(void *))
{
    sys_ppu_thread_t t;
    if (sysThreadCreate(&t, fn, NULL, 1000, 0x200000, 0, (char *)"cvs2-gs") != 0) gs_threaded = 0;
}
static void q_exit(void) { sysThreadExit(0); }
#else
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#define QBAR() __sync_synchronize()
static void q_idle(void) { usleep(30); }
static void *q_tramp(void *a) { ((void (*)(void *))a)(NULL); return NULL; }
static void q_spawn(void (*fn)(void *))
{
    pthread_t t;
    if (pthread_create(&t, NULL, q_tramp, (void *)fn) != 0) gs_threaded = 0;
}
static void q_exit(void) {}
#endif

static void gs_exec(int type, uint32_t fno, uint32_t gaddr, const uint32_t *p, int n)
{
    gs_fno = fno;
    switch (type) {
    case Q_VIF:   vif_feed_mem(gaddr, p, n); break;
    case Q_GIF3:  if (dma_gs_on) gsw_gif_words(3, p, n); break;
    case Q_FRAME: gsw_frame(); break;
    default: break;
    }
}

static void gs_worker(void *unused)
{
    (void)unused;
    for (;;) {
        uint32_t t = qtail, h0, total;
        while (qhead == t) q_idle();
        QBAR();
        h0 = gq[t & (QW - 1)];
        {   int type = (int)(h0 >> 28), n = (int)(h0 & 0x0fffffffu);
            uint32_t idx = t & (QW - 1);
            if (type == Q_PAD) total = (uint32_t)n;
            else {
                total = 3u + (uint32_t)n;
                gs_exec(type, gq[idx + 1], gq[idx + 2], &gq[idx + 3], n);
                if (type == Q_FRAME) __sync_fetch_and_sub(&qframes, 1);
            }
        }
        QBAR();
        qtail = t + total;
    }
    q_exit();
}

/* reserva `total` palabras contiguas; devuelve el indice de escritura */
static uint32_t q_reserve(uint32_t total)
{
    uint32_t h = qhead, idx = h & (QW - 1);
    if (idx + total > QW) {                       /* no cabe antes del final: relleno y vuelta al principio */
        uint32_t pad = QW - idx;
        while (QW - (qhead - qtail) < pad) q_idle();
        gq[idx] = (uint32_t)Q_PAD << 28 | pad;
        QBAR(); qhead = h + pad;
        h = qhead; idx = 0;
    }
    while (QW - (qhead - qtail) < total) q_idle();
    return idx;
}

static void gs_post(int type, uint32_t gaddr, const uint32_t *host, uint32_t gsrc, int n)
{
    extern uint64_t plat_frames;
    if (gs_threaded < 0) {
#ifdef __PPU__
        gs_threaded = 1;
#else
        const char *e = getenv("CVS2_GSTHREAD"); gs_threaded = e && *e == '1';
#endif
        if (getenv("CVS2_GSTHREAD") && *getenv("CVS2_GSTHREAD") == '0') gs_threaded = 0;
    }
    if (!gs_threaded) {
        static uint32_t tmp[QCH];
        const uint32_t *p = host;
        if (!host && n) { for (int i = 0; i < n; i++) tmp[i] = rd32(gsrc + (uint32_t)i * 4u); p = tmp; }
        gs_exec(type, (uint32_t)plat_frames, gaddr, p, n);
        return;
    }
    if (!qstarted) { qstarted = 1; q_spawn(gs_worker); if (!gs_threaded) { qstarted = 0; gs_post(type, gaddr, host, gsrc, n); return; } }
    if (type == Q_FRAME) { while (qframes >= 2) q_idle(); __sync_fetch_and_add(&qframes, 1); }
    {   uint32_t idx = q_reserve(3u + (uint32_t)n), h = qhead;
        gq[idx] = (uint32_t)type << 28 | (uint32_t)n;
        gq[idx + 1] = (uint32_t)plat_frames;
        gq[idx + 2] = gaddr;
        if (host) memcpy(&gq[idx + 3], host, (size_t)n * 4u);
        else for (int i = 0; i < n; i++) gq[idx + 3 + (uint32_t)i] = rd32(gsrc + (uint32_t)i * 4u);
        QBAR();
        qhead = h + 3u + (uint32_t)n;
    }
}

static void vif_feed(uint32_t addr, int nwords)
{
    while (nwords > 0) {
        int c = nwords > QCH ? QCH : nwords;
        gs_post(Q_VIF, addr, NULL, addr, c);
        addr += (uint32_t)c * 4u; nwords -= c;
    }
}

/* PATH3 desde el guest (gif_parse) o desde un bufer propio (HLE de gs_hle.c) */
void dma_gif3(const uint32_t *w, int nwords)
{
    while (nwords > 0) {
        int c = nwords > 1024 ? 1024 : nwords;
        gs_post(Q_GIF3, 0, w, 0, c);
        w += c; nwords -= c;
    }
}
int dma_gs_threaded(void) { return gs_threaded > 0; }
void dma_frame(void) { gs_post(Q_FRAME, 0, NULL, 0, 0); }

/* --------------------------------------------------------------- GIF --- */
/* Recorre paquetes GIF de una transferencia de `qwords` palabras de 128 bits.
   Cada paquete se autodescribe (NLOOP/FLG/NREG); se acota al espacio que la
   etiqueta DMA transfiere de verdad. */
static void gif_parse(uint32_t addr, int qwords)
{
    if (dma_gs_on) {                       /* PATH3 al GS por software, en trozos */
        uint32_t a = addr;
        int left = qwords;
        while (left > 0) {
            int c = left > 256 ? 256 : left;
            gs_post(Q_GIF3, 0, NULL, a, c * 4);
            a += (uint32_t)c * 16u; left -= c;
        }
    }
    while (qwords > 0) {
        uint32_t w0 = rd32(addr), w1 = rd32(addr + 4);
        int nloop = (int)(w0 & 0x7fff), eop = (int)((w0 >> 15) & 1);
        int flg = (int)((w1 >> 26) & 3), nreg = (int)((w1 >> 28) & 15);
        if (!nreg) nreg = 16;
        int n = 1 + (flg == 0 ? nloop * nreg : flg == 1 ? (nloop * nreg + 1) / 2 : nloop);
        if (n > qwords) n = qwords;
        if (n < 1) n = 1;
        dma_stat.gif_packets++;
        if (flg == 0) dma_stat.gif_regs += (uint32_t)nloop;
        else if (flg == 2) dma_stat.gif_image += (uint32_t)nloop;
        else if (flg == 1) dma_stat.gif_packed += (uint32_t)nloop;
        else dma_stat.gif_other += (uint32_t)nloop;
        dma_stat.gif_words += (uint32_t)n;
        if (dump_f) {
            for (int i = 0; i < n * 4; i++) dump32(rd32(addr + (uint32_t)i * 4u));
        }
        addr += (uint32_t)n * 16u;
        qwords -= n;
        if (eop) break;
    }
}

/* ----------------------------------------------------------- cadenas --- */
/* Bloque falso de registros DMA.  Upstream lo pone en ps2_hw_ee+0x8000;
   aqui 0x10008000 cae en la pagina de hardware (o en RAM en x86) y el juego
   solo escribe/lee CHCR y los punteros de cola. */
#define DMA_FAKE_BASE 0x10008000u

uint32_t dma_get_chan(int ch)
{
    return DMA_FAKE_BASE + ((uint32_t)(ch & 15) << 12);
}

int dma_chan_of(uint32_t h)
{
    if (h < DMA_FAKE_BASE || h >= DMA_FAKE_BASE + 16u * 0x1000u) return -1;
    return (int)((h - DMA_FAKE_BASE) >> 12);
}

static void dma_walk(int ch, uint32_t tag, int tte)
{
    uint32_t addr = dma_map(tag);
    if (getenv("CVS2_DMA_DEBUG") && dma_stat.sends[ch] <= 6) {
        fprintf(stderr, "[dma] ch%d send tag=%08x -> %08x words:", ch, tag, addr);
        for (int k = 0; k < 8; k++) fprintf(stderr, " %08x", rd32(addr + (uint32_t)k * 4u));
        fprintf(stderr, "\n        low10000:");
        for (int k = 0; k < 8; k++) fprintf(stderr, " %08x", rd32(0x10000u + (uint32_t)k * 4u));
        fprintf(stderr, "\n        scratch:");
        for (int k = 0; k < 8; k++) fprintf(stderr, " %08x", rd32(0x70000000u + (uint32_t)k * 4u));
        fprintf(stderr, "\n");
    }
    uint32_t stack[8];
    int sp = 0;
    uint32_t fed = 0;
    static int walkdbg;
    for (int guard = 0; guard < 4096; guard++) {
        uint32_t t0 = rd32(addr), t1 = rd32(addr + 4);
        /* El frontend reubica la scratchpad en 0x0001xxxx; el runtime de PSP
           reconstruye la etiqueta original (0x7xxxxxxx) con esta regla. */
        if ((t0 & 0x7fff0000u) == 0x00010000u) t0 = (t0 & 0x8000ffffu) | 0x70000000u;
        uint32_t qwc = t0 & 0xffffu;
        int id = (int)((t0 >> 28) & 7);
        uint32_t data = addr + 16, next = 0, a = t1;
        int end = 0;
        dump32(t0); dump32(t1); dump32(rd32(addr + 8)); dump32(rd32(addr + 12));

        switch (id) {
        case 0: data = dma_map(a); end = 1; break;            /* REFE */
        case 1: next = data + qwc * 16u; break;               /* CNT  */
        case 2: next = dma_map(a); break;                     /* REF  */
        case 3:
        case 4: data = dma_map(a); next = addr + 16; break;   /* REFS/REFL */
        case 5: if (sp < 8) stack[sp++] = addr + 16; next = dma_map(a); break;
        case 6: next = sp ? stack[--sp] : 0; end = !sp; break;
        case 7: end = 1; break;
        }
        if (walkdbg < 40) {
            char b[160];
            snprintf(b, sizeof b, "walk[%d] a=%08x t0=%08x t1=%08x qwc=%u id=%d next=%08x",
                     walkdbg, addr, t0, t1, qwc, id, next);
#ifndef __PPU__
            fprintf(stderr, "%s\n", b);
#else
            plat_status(b);
#endif
            walkdbg++;
        }
        dma_stat.tags[ch]++;
        dma_stat.bytes[ch] += qwc * 16u;
        fed += qwc * 16u + 16u;
        if (fed > (1u << 20)) { dma_stat.bad_tags++; break; }

        if (data >= GUEST_SIZE) { dma_stat.bad_tags++; break; }
        if (ch == 1) {
            if (tte) vif_feed(addr + 8, 2);       /* VIF1: palabras 2-3 de la etiqueta */
            if (qwc) vif_feed(data, (int)qwc * 4);
        } else if (ch == 2) {
            if (qwc) gif_parse(data, (int)qwc);
        }
        if (end || !next) break;
        if (next >= GUEST_SIZE) { dma_stat.bad_tags++; break; }
        addr = next;
    }
    if (dump_f) fflush(dump_f);
}

void dma_send(uint32_t handle, uint32_t tag)
{
    int ch = dma_chan_of(handle);
    if (ch < 0) { dma_stat.bad_tags++; return; }
    dma_stat.sends[ch]++;
    dma_walk(ch, tag, 0);
}

/* flPS2DmaAddQueue: el juego encola cadenas VIF1 que se ejecutan al hacer
   flPS2DmaWait.  Es el camino de dibujo real (el de PSP lo hace nativo). */
#define NPEND 512
static uint32_t pend[NPEND];
static int npend;

void dma_add_queue(uint32_t entry, uint32_t control)
{
    (void)control;
    if (npend == NPEND) dma_flush();
    pend[npend++] = entry;
}

void dma_flush(void)
{
    static int dbg;
    for (int i = 0; i < npend; i++) {
        uint32_t e = pend[i], ea = e & 0x0fffffffu;
        if ((e >> 28) == 2) ea = rd32(ea);      /* registro de material -> cadena */
        if (dbg < 8) {
            uint32_t a = dma_map(ea);
            char b[200];
            snprintf(b, sizeof b, "dma[%d] entry=%08x ea=%08x w=%08x %08x %08x %08x %08x %08x %08x %08x",
                     dbg, e, ea, rd32(a), rd32(a+4), rd32(a+8), rd32(a+12),
                     rd32(a+16), rd32(a+20), rd32(a+24), rd32(a+28));
            plat_status(b);
#ifndef __PPU__
            fprintf(stderr, "%s\n", b);
#endif
            dbg++;
        }
        dma_stat.sends[1]++;
        dma_walk(1, ea, 1);
    }
    { static int nf; if (nf < 4) { char b[80]; snprintf(b, sizeof b, "flush-end n=%d", npend); plat_status(b); nf++; } }
    npend = 0;
}

void dma_reset_stats(void) { memset(&dma_stat, 0, sizeof dma_stat); }

void dma_report(char *out, int n)
{
    snprintf(out, (size_t)n,
             "dma: ch1 sends=%u tags=%u bytes=%u vif_words=%u mpg=%u/%uw mscal=%u "
             "unpack(v4_32=%u v3_32=%u v2_32=%u v4_16=%u v3_16=%u v4_8=%u otros=%u) direct=%u "
             "| ch2 sends=%u tags=%u bytes=%u gif_pk=%u regs=%u img=%u packed=%u words=%u bad=%u",
             dma_stat.sends[1], dma_stat.tags[1], dma_stat.bytes[1], dma_stat.vif_words,
             dma_stat.vif_mpg, dma_stat.vif_mpg_words, dma_stat.vif_mscal,
             dma_stat.vif_unpack[0xc], dma_stat.vif_unpack[8], dma_stat.vif_unpack[4],
             dma_stat.vif_unpack[0xd], dma_stat.vif_unpack[9], dma_stat.vif_unpack[0xe],
             dma_stat.vif_other, dma_stat.vif_direct,
             dma_stat.sends[2], dma_stat.tags[2], dma_stat.bytes[2],
             dma_stat.gif_packets, dma_stat.gif_regs, dma_stat.gif_image,
             dma_stat.gif_packed, dma_stat.gif_words, dma_stat.bad_tags);
}

/* DIAG (scripts/diag_trans.sh): contador n de flTransSS, visible en el watchdog */
volatile uint32_t plat_trans_n0, plat_trans_n;

/* depuracion: volcado de qwords guest que terminan en `end` */
void dma_dump_before(uint32_t end, int qw)
{
    for (int i = qw; i > 0; i--) {
        uint32_t a = end - (uint32_t)i * 16u;
        fprintf(stderr, "  [%08x] %08x %08x %08x %08x\n", a, rd32(a), rd32(a + 4), rd32(a + 8), rd32(a + 12));
    }
}

uint32_t dma_peek(uint32_t a) { return rd32(a); }
