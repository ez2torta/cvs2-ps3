/* Plataforma PS3 del benchmark 1.8.
 *
 * Sin ficheros, hilos reales ni GS: lo justo para que el bucle de frames del
 * juego corra y podamos medir la logica de la PPU. Las HLE devuelven valores
 * fijos, los mismos que el arranque x86 de la tarea 1.7.
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdarg.h>
#include <stdlib.h>
#include <lv2/process.h>
#include <lv2/sysfs.h>
#include <sys/file.h>
#include <sys/thread.h>
#include <sys/systime.h>
#include "pad.h"
#include "flnative.h"
#include "gs_soft.h"

#include "runtime.h"
#include "plat.h"
#include "pad.h"
#include "adxf.h"
#include "snd.h"
#include "cd.h"
#include "dma.h"

extern uint64_t bench_t0, bench_hz, bench_calls0;
extern int bench_goal;
extern uint64_t plat_frames;

int plat_verbose = 1;
uint32_t plat_last_fn;
uint32_t plat_last_pc;

static inline uint64_t tb_read(void)
{
    uint64_t t;
    __asm__ volatile ("mftb %0" : "=r"(t));
    return t;
}

static void setret(uint64_t v) { r[2] = v; r[3] = 0; }

static void gstr(uint32_t a, char *out, int n)
{
    int i;
    for (i = 0; i + 1 < n; i++) {
        char c = (char)rd8(a + (uint32_t)i);
        out[i] = c;
        if (!c) break;
    }
    out[i] = 0;
}

static int status_first = 1;
static uint64_t status_seq;

void plat_status(const char *msg)
{
    char b[512];
    int n = snprintf(b, sizeof b, "%06llu %s | frames=%llu calls=%llu fn=%08x ra=%08x sp=%08x\n",
                     (unsigned long long)status_seq++, msg,
                     (unsigned long long)plat_frames, (unsigned long long)guest_calls,
                     plat_last_fn, (uint32_t)r[31], (uint32_t)r[29]);
    static int tried_mkdir;
    static volatile int status_lk;
    while (__sync_lock_test_and_set(&status_lk, 1)) usleep(5);       /* lo llaman tambien el hilo del GS */
    if (!tried_mkdir) { sysLv2FsMkdir("/dev_hdd0/tmp", 0777); tried_mkdir = 1; }
    const char *paths[4] = { "/dev_hdd0/game/CVS2BEN01/USRDIR/cvs2_bench.txt",
                             "/dev_hdd0/tmp/cvs2_bench.txt",
                             "/dev_hdd0/cvs2_bench.txt",
                             "/dev_usb000/cvs2_bench.txt" };
    int flags = SYS_O_WRONLY | SYS_O_CREAT | (status_first ? SYS_O_TRUNC : SYS_O_APPEND);
    for (int i = 0; i < 4; i++) {
        s32 fd = -1;
        if (sysLv2FsOpen(paths[i], flags, &fd, 0666, NULL, 0) == 0 && fd >= 0) {
            u64 w = 0;
            sysLv2FsWrite(fd, b, (u64)n, &w);
            sysLv2FsClose(fd);
        }
    }
    status_first = 0;
    printf("[status] %s\n", msg);
    fflush(stdout);
    __sync_lock_release(&status_lk);
}

void plat_watch_wr32(uint32_t a, uint32_t v)
{
    /* DIAG: una linea por (funcion, ra) distinta, con el primer valor escrito y el total */
    static struct { uint32_t fn, ra, a, v, n; } seen[64];
    static int ns;
    uint32_t fn = plat_last_fn, ra = (uint32_t)r[31];
    for (int i = 0; i < ns; i++)
        if (seen[i].fn == fn && seen[i].ra == ra) { seen[i].n++; return; }
    if (ns < 64) {
        seen[ns].fn = fn; seen[ns].ra = ra; seen[ns].a = a; seen[ns].v = v; seen[ns].n = 1; ns++;
        plat_log("watch NUEVO writer fn=%08x ra=%08x a=%08x v=%08x (#%d)\n", fn, ra, a, v, ns);
    }
}

static uint32_t vblank_handler;
void plat_set_intc(int cause, uint32_t handler) { if (cause == 2) vblank_handler = handler; }
void plat_invoke_vblank(void)
{
    if (!vblank_handler) return;
    uint64_t sr[32], shi = hi, slo = lo, shi1 = hi1, slo1 = lo1;
    uint32_t sf[32], sa[2], sfcr = fcr31;
    int scc = cc;
    memcpy(sr, r, sizeof sr); memcpy(sf, fpr, sizeof sf); sa[0] = facc[0]; sa[1] = facc[1];
    uint32_t h = vblank_handler;
    r[4] = 2; r[31] = 0xdeadbeefu;
    guest_call(h);
    memcpy(r, sr, sizeof sr); hi = shi; lo = slo; hi1 = shi1; lo1 = slo1;
    memcpy(fpr, sf, sizeof sf); facc[0] = sa[0]; facc[1] = sa[1]; fcr31 = sfcr; cc = scc;
}
/* plat_log no debe perderse: se vuelca al mismo fichero que plat_status (con
 * tope, para que un bucle de error no llene el disco). */
void plat_log(const char *fmt, ...)
{
    static int n;
    char b[256];
    va_list ap;
    if (n > 4000) return;
    n++;
    va_start(ap, fmt);
    vsnprintf(b, sizeof b, fmt, ap);
    va_end(ap);
    plat_status(b);
}
void plat_fatal(const char *fmt, ...) { (void)fmt; sysProcessExit(1); }
void rt_log(const char *fmt, ...)
{
    char b[400]; va_list ap; int n;
    va_start(ap, fmt); n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
    while (n > 0 && (b[n - 1] == '\n' || b[n - 1] == '\r')) b[--n] = 0;
    if (n > 0) plat_log("%s", b);
}
void rt_boot(const char *fmt, ...) { (void)fmt; }
void rt_log_flush(void) {}
void rt_exit(void) { sysProcessExit(0); }

uint64_t plat_time_us(void)
{
    return bench_hz ? tb_read() * 1000000ull / bench_hz : 0;
}
void plat_sleep_us(uint64_t us) { (void)us; }
void *plat_mem_alloc(size_t n) { return malloc(n); }
void plat_mem_free(void *p) { free(p); }
size_t plat_mem_available(void) { return 64u << 20; }

/* --- ficheros ---------------------------------------------------------
 * Los datos del usuario viven en el USRDIR del paquete:
 *   <root>/PS2/AFS0?.AFS   y   <root>/PS2/disc.iso
 * Se prueban tres rutas: la indicada tal cual, <root>/<path> y
 * <root>/PS2/<nombre base>.  Sin datos devuelve NULL y el benchmark sigue
 * con los stubs de siempre.
 */
struct plat_file { s32 fd; long size; };
static char data_root[160];

static const char *ps3_root(void)
{
    if (!data_root[0])
        snprintf(data_root, sizeof data_root, "%s", "/dev_hdd0/game/CVS2BEN01/USRDIR");
    return data_root;
}

const char *plat_cd_image(void)
{
    static char p[200];
    if (!p[0]) snprintf(p, sizeof p, "%s/PS2/disc.iso", ps3_root());
    return p;
}

/* newlib/fopen no funciona en este entorno (PSL1GHT): se usan las llamadas
 * lv2 directamente, igual que hace probe.c para escribir el log. */
plat_file *plat_file_open(const char *path, int write)
{
    char cand[3][320];
    const char *b;
    int i;
    if (!path || !*path) return NULL;
    snprintf(cand[0], sizeof cand[0], "%s", path);
    snprintf(cand[1], sizeof cand[1], "%s/%s", ps3_root(), path);
    b = strrchr(path, '/');
    b = b ? b + 1 : path;
    snprintf(cand[2], sizeof cand[2], "%s/PS2/%s", ps3_root(), b);
    for (i = 0; i < 3; i++) {
        s32 fd = -1;
        if (sysLv2FsOpen(cand[i], write ? (SYS_O_WRONLY | SYS_O_CREAT | SYS_O_TRUNC) : SYS_O_RDONLY,
                         &fd, 0666, NULL, 0) == 0 && fd >= 0) {
            plat_file *pf = (plat_file *)malloc(sizeof *pf);
            sysFSStat st;
            if (!pf) { sysLv2FsClose(fd); return NULL; }
            pf->fd = fd;
            pf->size = (sysLv2FsFStat(fd, &st) == 0) ? (long)st.st_size : 0;
            return pf;
        }
    }
    { static int nfail;
      if (nfail < 6) { nfail++; plat_log("file_open: no existe '%s' (probado %s | %s)",
                                         path, cand[1], cand[2]); } }
    return NULL;
}
int plat_file_read(plat_file *f, void *buf, int n)
{
    u64 got = 0;
    if (!f || n < 0) return -1;
    { s32 rc = sysLv2FsRead(f->fd, buf, (u64)n, &got);
      if (rc != 0) { static int d; if (d++ < 6) plat_log("file_read: rc=0x%x fd=%d n=%d\n", (unsigned)rc, (int)f->fd, n); return -1; } }
    return (int)got;
}
int plat_file_write(plat_file *f, const void *buf, int n)
{
    u64 put = 0;
    if (!f || n < 0) return -1;
    if (sysLv2FsWrite(f->fd, buf, (u64)n, &put) != 0) return -1;
    return (int)put;
}
long plat_file_seek(plat_file *f, long off, int whence)
{
    u64 pos = 0;
    if (!f) return -1;
    { s32 rc = sysLv2FsLSeek64(f->fd, (u64)(s64)off, whence, &pos);
      if (rc != 0) { static int d; if (d++ < 6) plat_log("file_seek: rc=0x%x fd=%d off=%ld wh=%d\n", (unsigned)rc, (int)f->fd, off, whence); return -1; } }
    return (long)pos;
}
long plat_file_size(plat_file *f) { return f ? f->size : -1; }
void plat_file_close(plat_file *f) { if (f) { sysLv2FsClose(f->fd); free(f); } }

int plat_data_present(void)
{
    plat_file *f = plat_file_open("PS2/AFS00.AFS", 0);
    if (!f) return 0;
    plat_file_close(f);
    return 1;
}

int plat_frame_goal(int def)
{
    int goal = plat_data_present() ? 3000 : def;
    int frames = 0;
    plat_file *f = plat_file_open("cvs2_bench.cfg", 0);
    if (f) {
        char line[128];
        int n = plat_file_read(f, line, (int)sizeof line - 1);
        plat_file_close(f);
        if (n > 0) {
            line[n] = 0;
            if (sscanf(line, "frames=%d", &frames) == 1 && frames > 0) goal = frames;
        }
    }
    return goal;
}

int plat_should_quit(void) { return 0; }
void plat_request_quit(void) {}

static uint32_t vcount;
static struct { uint32_t addr, size; int used; } mblocks[16];

void plat_hle_call(const char *name, uint32_t addr)
{
    if (fl_native_hle(name)) return;
    if (gs_hle_call(name)) return;      /* libgraph: sceGs* sobre el GS por software */
    static const char *seen[600];
    static int nseen;
    int known = 0;
    for (int i = 0; i < nseen; i++) if (!strcmp(seen[i], name)) { known = 1; break; }
    if (!known) {
        char b[200];
        snprintf(b, sizeof b, "hle %s a0=%08x a1=%08x a2=%08x a3=%08x",
                 name, (uint32_t)r[4], (uint32_t)r[5], (uint32_t)r[6], (uint32_t)r[7]);
        if (nseen < 600) seen[nseen++] = name;
        plat_status(b);
    }
    if (!strcmp(name, "sceIoOpen")) {
        char path[160], b[240];
        gstr((uint32_t)r[4], path, sizeof path);
        snprintf(b, sizeof b, "open %s", path);
        plat_status(b);
        setret((uint32_t)-1);
        return;
    }
    (void)addr;
    setret(0);
    if (!strcmp(name, "sceKernelGetThreadId")) { setret(1); return; }
    if (!strcmp(name, "sceKernelCreateThread")) { setret(0x100); return; }
    if (!strcmp(name, "sceKernelStartThread") || !strcmp(name, "sceKernelWaitThreadEnd") ||
        !strcmp(name, "sceKernelDelayThread") || !strcmp(name, "sceKernelSleepThread")) return;
    if (!strcmp(name, "sceKernelCreateSema") || !strcmp(name, "sceKernelCreateEventFlag")) { setret(1); return; }
    if (!strcmp(name, "sceKernelAllocPartitionMemory")) {
        static int next; int i = (next++) & 15;
        mblocks[i].addr = 0x04000000u + (uint32_t)i * 0x01000000u;
        mblocks[i].size = (uint32_t)r[7]; mblocks[i].used = 1;
        setret(0x200u + (uint32_t)i); return;
    }
    if (!strcmp(name, "sceKernelGetBlockHeadAddr")) {
        int i = (int)((uint32_t)r[4] - 0x200);
        setret((i >= 0 && i < 16 && mblocks[i].used) ? mblocks[i].addr : 0x04000000u); return;
    }
    if (!strcmp(name, "sceKernelMaxFreeMemSize")) { setret(32u << 20); return; }
    if (!strcmp(name, "sceKernelTotalFreeMemSize")) { setret(40u << 20); return; }
    if (!strcmp(name, "sceKernelGetThreadStackFreeSize")) { setret(0x20000); return; }
    if (!strcmp(name, "sceKernelGetSystemTimeLow")) { setret((uint32_t)plat_time_us()); return; }
    if (!strcmp(name, "sceKernelGetSystemTimeWide")) { setret(plat_time_us()); return; }
    if (!strcmp(name, "sceKernelDevkitVersion")) { setret(0x06000010); return; }

    if (!strcmp(name, "sceSifRebootIop") || !strcmp(name, "sceSifSyncIop") ||
        !strcmp(name, "sceSifLoadModule") || !strcmp(name, "sceSifLoadModuleBuffer") ||
        !strcmp(name, "sceSifLoadStartModule")) { setret(1); return; }
    if (!strncmp(name, "sceSif", 6)) return;

    /* Con datos del usuario presentes se usan las capas reales; si no, se
     * mantiene el comportamiento de stub de v13/v14.  OJO: la condicion es
     * "hay ficheros en disco", no "hay particiones cargadas" (al principio no
     * hay ninguna, y con adxf_has_data() nunca se llegaria a cargarlas). */
    if (snd_hle(name)) return;          /* musica ADX y efectos (Tamsoft) */
    { static int have_data = -1;
      if (have_data < 0) have_data = plat_data_present();
      if (have_data) {
        static int cd_inited;
        if (!cd_inited) { cd_open(); cd_inited = 1; }
        if (cd_is_open() && cd_hle(name)) return;
        if (!strncmp(name, "sceMc", 5)) {
            if (!strcmp(name, "sceMcInit") || !strcmp(name, "sceMcEnd")) { setret(0); return; }
            if (!strcmp(name, "sceMcSync")) {
                uint32_t pr = (uint32_t)r[6];
                if (pr) wr32(pr, 0xffffffffu);      /* sin tarjeta */
                setret(1);
                return;
            }
            if (!strcmp(name, "sceMcGetInfo")) { setret(0xffffffffu); return; }
            setret(0xffffffffu);
            return;
        }
        if (adxf_hle(name)) return;
      }
    }
    if (!strncmp(name, "sceCd", 5)) return;

    if (!strcmp(name, "ADXT_Create")) { setret(0x00550000u); return; }
    if (!strcmp(name, "ADXF_GetPtStat") || !strcmp(name, "ADXF_GetStat")) { setret(3); return; }
    if (!strcmp(name, "ADXF_OpenAfs") || !strcmp(name, "ADXF_Open")) { setret(0x00551000u); return; }
    if (!strncmp(name, "ADXT_", 5) || !strncmp(name, "ADXF_", 5)) return;

    { static int pad_inited;
      if (!pad_inited) {
#ifndef CVS2_GAME                       /* el juego solo usa el mando real: sin guion de pruebas */
          pad_load("cvs2_input.txt");
#endif
          pad_inited = 1; }
      if (pad_hle(name)) return; }

    if (!strcmp(name, "sceDmaReset")) { setret(0); return; }
    if (!strcmp(name, "sceDmaGetChan")) { setret(dma_get_chan((int)r[4])); return; }
    if (!strcmp(name, "sceDmaSend")) { dma_send((uint32_t)r[4], (uint32_t)r[5]); setret(0); return; }
    if (!strcmp(name, "sceDmaSync")) { setret(0); return; }
    if (!strncmp(name, "sceDma", 6) || !strncmp(name, "sceVif", 6) ||
        !strncmp(name, "sceGif", 6) || !strncmp(name, "sceGs", 5) ||
        !strncmp(name, "sceGe", 5) ||
        !strncmp(name, "scePad", 6) || !strncmp(name, "sceCtrl", 7) ||
        !strncmp(name, "sceAudio", 8) || !strncmp(name, "sceRtc", 6) ||
        !strncmp(name, "sceIO", 5) || !strncmp(name, "sceIo", 5)) return;
    if (!strcmp(name, "sceDisplayGetVcount")) { setret(vcount++); return; }
    if (!strncmp(name, "sceDisplay", 10)) { vcount++; return; }
    if (!strncmp(name, "fl", 2) || !strcmp(name, "printf") || !strcmp(name, "kputchar")) return;
    setret(0);
}

void plat_unimpl(uint32_t addr)
{
    if (vu0_native(addr)) return;       /* sceVu0* */
    setret(0);
    switch (addr) {
    case 0x1043f8: {                       /* sbrk */
        static uint32_t brk = 0x00600000u;
        uint32_t old = brk;
        uint32_t inc = (uint32_t)r[4];
        brk = (brk + inc + 7u) & ~7u;
        if (brk > 0x03d00000u) setret((uint32_t)-1); else setret(old);
        return;
    }
    case 0x118e18: {                       /* memchr */
        const uint8_t *p = M + (uint32_t)r[4];
        size_t k, n = (size_t)r[6]; int c = (int)(r[5] & 0xff);
        for (k = 0; k < n; k++) if (p[k] == c) { setret((uint32_t)r[4] + (uint32_t)k); return; }
        return;
    }
    case 0x118ef8: {                       /* memcmp */
        const uint8_t *a = M + (uint32_t)r[4], *b = M + (uint32_t)r[5];
        size_t k, n = (size_t)r[6];
        for (k = 0; k < n; k++) if (a[k] != b[k]) { setret((uint32_t)(int32_t)(a[k] - b[k])); return; }
        return;
    }
    case 0x119148:                         /* memset */
        memset(M + (uint32_t)r[4], (int)(r[5] & 0xff), (size_t)r[6]);
        setret((uint32_t)r[4]); return;
    case 0x11ac50:                         /* strcat */
        strcat((char *)M + (uint32_t)r[4], (const char *)M + (uint32_t)r[5]);
        setret((uint32_t)r[4]); return;
    case 0x11ad80: {                       /* strchr */
        char *p = strchr((char *)M + (uint32_t)r[4], (int)(r[5] & 0xff));
        setret(p ? (uint32_t)(p - (char *)M) : 0); return;
    }
    case 0x11af10:                         /* strcmp */
        setret((uint32_t)(int32_t)strcmp((char *)M + (uint32_t)r[4], (char *)M + (uint32_t)r[5])); return;
    case 0x11b058:                         /* strcpy */
        strcpy((char *)M + (uint32_t)r[4], (char *)M + (uint32_t)r[5]);
        setret((uint32_t)r[4]); return;
    case 0x11b1d0:                         /* strlen */
        setret((uint32_t)strlen((char *)M + (uint32_t)r[4])); return;
    case 0x11b308:                         /* strncat */
        strncat((char *)M + (uint32_t)r[4], (char *)M + (uint32_t)r[5], (size_t)r[6]);
        setret((uint32_t)r[4]); return;
    case 0x11b4b8:                         /* strncmp */
        setret((uint32_t)(int32_t)strncmp((char *)M + (uint32_t)r[4], (char *)M + (uint32_t)r[5], (size_t)r[6])); return;
    case 0x11b670:                         /* strncpy */
        strncpy((char *)M + (uint32_t)r[4], (char *)M + (uint32_t)r[5], (size_t)r[6]);
        setret((uint32_t)r[4]); return;
    default:
        break;
    }
}
void plat_bad_sp(uint32_t a) { (void)a; }
/* perfil por funcion del guest: el tiempo entre dos entradas a funcion (sin GS/VU1/present) se atribuye a la funcion anterior */
static struct { uint32_t a, calls; uint64_t ticks; } fprof[2048];
static uint64_t fp_t, fp_ex;
extern uint64_t prof_gs, prof_vu1, prof_present;
static void fp_note(uint32_t prev)
{
    uint64_t now, ex, dt;
    uint32_t i, n;
    __asm__ volatile ("mftb %0" : "=r"(now));
    ex = prof_gs + prof_vu1 + prof_present;
    dt = now - fp_t - (ex - fp_ex);
    if (!fp_t || dt > (1ull << 40)) dt = 0;
    fp_t = now; fp_ex = ex;
    i = ((prev >> 2) * 2654435761u) >> 21;
    for (n = 0; n < 2048; n++, i++) {
        i &= 2047;
        if (fprof[i].a == prev || !fprof[i].a) { fprof[i].a = prev; fprof[i].calls++; fprof[i].ticks += dt; return; }
    }
}
static void fp_report(uint64_t frames, double hz)
{
    int k, j, shown = 0;
    char b[200];
    uint64_t tot = 0;
    for (k = 0; k < 2048; k++) tot += fprof[k].ticks;
    snprintf(b, sizeof b, "fprof logica total=%.1f ms/frame (%llu frames)", (double)tot * 1000.0 / (hz * (double)frames), (unsigned long long)frames);
    plat_status(b);
    for (j = 0; j < 22; j++) {
        int best = -1;
        for (k = 0; k < 2048; k++) if (fprof[k].a && (best < 0 || fprof[k].ticks > fprof[best].ticks)) best = k;
        if (best < 0 || !fprof[best].ticks) break;
        snprintf(b, sizeof b, "fprof fn=%08x %.2f ms/f  calls/f=%.0f  %.0f ns/call", fprof[best].a,
                 (double)fprof[best].ticks * 1000.0 / (hz * (double)frames), (double)fprof[best].calls / (double)frames,
                 (double)fprof[best].ticks * 1e9 / (hz * (double)fprof[best].calls));
        plat_status(b);
        fprof[best].ticks = 0; shown++;
    }
    memset(fprof, 0, sizeof fprof);
}
void plat_check_sp(uint32_t a)
{
    { uint32_t prev = plat_last_fn; if (prev) fp_note(prev); }
    plat_last_fn = a;
    if (a == 0x00124290u) {
        static int n;
        if (n++ < 8) {
            char b[200];
            snprintf(b, sizeof b, "flMemset a0=%08x a1=%08x a2=%llx a3=%08x",
                     (uint32_t)r[4], (uint32_t)r[5],
                     (unsigned long long)r[6], (uint32_t)r[7]);
            plat_status(b);
        }
    }
}
void plat_sp_note(uint32_t a, uint64_t v) { (void)a; (void)v; }
void plat_deep(uint32_t a, int d) { (void)a; (void)d; sysProcessExit(2); }
void plat_leak(uint32_t a, uint64_t b, uint64_t c) { (void)a; (void)b; (void)c; }
void plat_ret_pc(uint32_t p) { (void)p; }
void plat_pc(uint32_t p) { (void)p; }

static void watchdog(void *arg)
{
    uint64_t last = 0;
    unsigned stuck_s = 0;
    (void)arg;
    for (;;) {
        char b[384];
        { extern volatile uint32_t plat_trans_n0, plat_trans_n;
        snprintf(b, sizeof b, "alive frames=%llu calls=%llu fn=%08x ra=%08x sp=%08x mscal=%u trans_n0=%u trans_n=%u "
                 "r4=%08x r5=%08x r6=%08x r9=%08x r10=%08x r3=%08x",
                 (unsigned long long)plat_frames, (unsigned long long)guest_calls,
                 plat_last_fn, (uint32_t)r[31], (uint32_t)r[29], dma_stat.vif_mscal,
                 (unsigned)plat_trans_n0, (unsigned)plat_trans_n,
                 (uint32_t)r[4], (uint32_t)r[5], (uint32_t)r[6], (uint32_t)r[9], (uint32_t)r[10], (uint32_t)r[3]); }
        plat_status(b);
        if (plat_frames == last) {
            /* Si el juego se queda dentro de un mismo frame mas de 20 s, se
             * saca el informe parcial (con el punto exacto) en vez de no
             * sacar nada. */
            #ifdef CVS2_GAME
            if (++stuck_s >= 180) {     /* en el juego, la carga puede tardar */
#else
            if (++stuck_s >= 20) {
#endif
                plat_status("stalled");
                { extern void plat_report_partial(void); plat_report_partial(); }
            }
        } else {
            stuck_s = 0;
            last = plat_frames;
        }
        sysUsleep(1000000);
    }
}

void plat_start_watchdog(void)
{
    sys_ppu_thread_t th;
    sysThreadCreate(&th, watchdog, NULL, 1000, 0x4000, 0, "cvs2-wd");
}

static void report(int partial)
{
    uint64_t t1 = tb_read();
    uint64_t dt = t1 - bench_t0;
    double total_us = bench_hz ? (double)dt * 1e6 / (double)bench_hz : 0.0;
    double per_us = plat_frames ? total_us / (double)plat_frames : 0.0;
    double cpf = plat_frames ? (double)(guest_calls - bench_calls0) / (double)plat_frames : 0.0;
    char b[512];
    snprintf(b, sizeof b,
             "%sframes=%llu calls=%llu calls_frame=%.1f total_us=%.0f us_frame=%.1f ms_frame=%.3f fault=%d",
             partial ? "PARCIAL " : "",
             (unsigned long long)plat_frames, (unsigned long long)guest_calls, cpf,
             total_us, per_us, per_us / 1000.0, guest_fault);
    plat_status(b);
    /* Lo que de verdad interesa para VU1: cuantas MSCAL y cuantas palabras. */
    snprintf(b, sizeof b,
             "vu1 mscal=%u mscal_frame=%.2f mpg_uploads=%u mpg_words=%u unpack_v4=%u vif_words=%u",
             dma_stat.vif_mscal,
             plat_frames ? (double)dma_stat.vif_mscal / (double)plat_frames : 0.0,
             dma_stat.vif_mpg, dma_stat.vif_mpg_words,
             dma_stat.vif_unpack[0xc], dma_stat.vif_words);
    plat_status(b);
    { char d[512]; dma_report(d, sizeof d); plat_status(d); }
    snprintf(b, sizeof b, "data adxf=%d cd=%d", adxf_has_data(), cd_is_open());
    plat_status(b);
    if (partial) {
        snprintf(b, sizeof b, "stuck fn=%08x ra=%08x sp=%08x calls=%llu",
                 plat_last_fn, (uint32_t)r[31], (uint32_t)r[29],
                 (unsigned long long)guest_calls);
        plat_status(b);
    }
}

static void report_and_exit(void) { report(0); sysProcessExit(0); }
void plat_report_partial(void) { report(1); sysProcessExit(0); }

void plat_frame(void)
{
    plat_invoke_vblank();
    if (plat_frames == 0) {
        bench_t0 = tb_read();
        bench_calls0 = guest_calls;
    }
    plat_frames++;
    { extern void dma_frame(void); dma_frame(); }
    { /* diag: cadena del mando dentro del guest (como CVS2_PAD_CHAIN en PC) */
      static uint32_t pad_prev; static int npad;
      uint32_t pad_now = rd32(0x54abd8u);
      int fine = (plat_frames >= 176 && plat_frames <= 190) || (plat_frames >= 223 && plat_frames <= 230);
      if (npad < 90 && (fine || (plat_frames % 500) == 0 || pad_now != pad_prev)) {
          npad++;
          plat_log("pad2 f=%llu raw=%08x %08x src0=%08x src1=%08x tab0=%08x k0=%04x h0=%04x",
                   (unsigned long long)plat_frames, rd32(0x45f850u), rd32(0x45f854u),
                   rd32(0x45f6e8u), rd32(0x45f6e8u + 0x34), pad_now, rd16(0x49d5d0u), rd16(0x49d5d0u + 4));
      }
      pad_prev = pad_now; }
    if (plat_frames == 1 || plat_frames == 5 || plat_frames == 10)
        plat_status("frame-progress");
    { static uint64_t fprev; static uint32_t mprev, uprev, sprev;
      if ((plat_frames % 30) == 0 && plat_frames < (uint64_t)bench_goal) {
        char b[240];
        uint64_t dt = tb_read() - bench_t0;
        double us = bench_hz ? (double)dt * 1e6 / (double)bench_hz : 0.0;
        uint64_t nf = plat_frames - fprev;
        uint32_t dm = dma_stat.vif_mscal - mprev;
        uint32_t du = dma_stat.vif_unpack[0xc] - uprev;
        uint32_t ds = dma_stat.sends[1] - sprev;
        snprintf(b, sizeof b,
                 "running frames=%llu calls=%llu us_frame=%.1f mscal=%u d_mscal/frame=%.2f "
                 "d_unpack/frame=%.2f d_vif1/frame=%.2f",
                 (unsigned long long)plat_frames, (unsigned long long)guest_calls,
                 us / (double)plat_frames, dma_stat.vif_mscal,
                 nf ? (double)dm / (double)nf : 0.0,
                 nf ? (double)du / (double)nf : 0.0,
                 nf ? (double)ds / (double)nf : 0.0);
        plat_status(b);
        fprev = plat_frames; mprev = dma_stat.vif_mscal;
        uprev = dma_stat.vif_unpack[0xc]; sprev = dma_stat.sends[1];
      }
    }
#ifdef CVS2_GAME
    { /* perfil cada 120 frames: ms por frame de logica / VU1 / GS (raster) / presentacion */
      extern uint64_t prof_vu1, prof_gs, prof_present;
      static uint64_t t_prev, v_prev, g_prev, p_prev, f_prev, c_prev, cat_prev[8];
      extern uint64_t prof_cat[8];
      if ((plat_frames % 120) == 0) {
        uint64_t now = tb_read();
        if (t_prev) {
            double nf = (double)(plat_frames - f_prev);
            double k = 1000.0 / ((double)bench_hz * nf);
            double tot = (double)(now - t_prev) * k, v = (double)(prof_vu1 - v_prev) * k,
                   g = (double)(prof_gs - g_prev) * k, p = (double)(prof_present - p_prev) * k;
            char b[240];
            extern int dma_gs_threaded(void);
            int th = dma_gs_threaded();
            snprintf(b, sizeof b, "perf f=%llu total=%.1fms (%.1f fps) vu1=%.1f gs=%.1f present=%.1f logica=%.1f%s calls/f=%.0f",
                     (unsigned long long)plat_frames, tot, 1000.0 / tot, v, g, p, th ? 0.0 : tot - v - g - p, th ? " (hilo GS: v+g+p van en paralelo)" : "",
                     (double)(guest_calls - c_prev) / nf);
            plat_status(b);
            snprintf(b, sizeof b, "perf2 snap=%.1f spr_liso=%.1f spr_tex=%.1f tris=%.1f getframe=%.1f autoclear=%.1f (ms/frame)",
                     (double)(prof_cat[0] - cat_prev[0]) * k, (double)(prof_cat[1] - cat_prev[1]) * k, (double)(prof_cat[2] - cat_prev[2]) * k,
                     (double)(prof_cat[3] - cat_prev[3]) * k, (double)(prof_cat[4] - cat_prev[4]) * k, (double)(prof_cat[5] - cat_prev[5]) * k);
            plat_status(b);
            snd_stats(b, sizeof b);
            plat_status(b);
        }
        { static uint64_t fpf; if (plat_frames - fpf >= 1800 && t_prev) { fp_report(plat_frames - fpf, (double)bench_hz); fpf = plat_frames; } else if (!fpf) fpf = plat_frames; }
        for (int q = 0; q < 8; q++) cat_prev[q] = prof_cat[q];
        t_prev = now; v_prev = prof_vu1; g_prev = prof_gs; p_prev = prof_present; f_prev = plat_frames; c_prev = guest_calls;
      }
    }
#endif
    if (plat_frames >= (uint64_t)bench_goal) report_and_exit();
}

void plat_stop(void) { report_and_exit(); }
