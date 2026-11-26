/* Plataforma x86 del port (tarea 1.7).
 *
 * - HLE: envoltorio generico que lee los argumentos de los registros del
 *   guest y devuelve en r[2]. Las funciones que ya conocemos se implementan
 *   aqui; las demas se registran y devuelven 0 para poder avanzar en el
 *   arranque. La lista de nombres registrados es el trabajo pendiente.
 * - Ficheros: mapea rutas del guest (cdrom0:, ms0:, host0:) al arbol
 *   upstream/fs del repo.
 * - Hilos/semaforos: modelo cooperativo minimo (start no ejecuta aun).
 */
#include <stdio.h>
#include <stdlib.h>
#include <stdarg.h>
#include <string.h>
#include <time.h>
#include <ctype.h>
#include <unistd.h>

#include "runtime.h"
#include "flnative.h"
#include "gs_soft.h"
#include "plat.h"
#include <execinfo.h>
#include "dma.h"
#include "adxf.h"
#include "snd.h"
#include "pad.h"
#include "cd.h"
#include "adxf.h"

#ifndef CVS2_ROOT
#define CVS2_ROOT "."
#endif

int plat_verbose = 1;
extern uint32_t plat_last_fn;

typedef struct { char name[32]; uint32_t entry, arg; int used; } pth_t;
static pth_t threads[64];
static int nth;

typedef struct { FILE *f; int used; } pfile_t;
static pfile_t files[64];

typedef struct { uint32_t addr, size; int used; } pmem_t;
static pmem_t memblocks[32];

static uint64_t vcount;
static uint64_t fake_time_us;

/* ------------------------------------------------------------------ log */
void plat_status(const char *msg) { (void)msg; }
void plat_start_watchdog(void) {}

void plat_log(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stdout, fmt, ap);
    va_end(ap);
    fflush(stdout);
}
void plat_fatal(const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fflush(stderr);
    exit(1);
}
void rt_log(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); vfprintf(stdout, fmt, ap); va_end(ap); fflush(stdout);
}
void rt_boot(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt); fputs("[boot] ", stdout); vfprintf(stdout, fmt, ap); va_end(ap); fflush(stdout);
}
void rt_log_flush(void) { fflush(stdout); }
void rt_exit(void) { fflush(stdout); }

/* --------------------------------------------------------------- tiempo */
uint64_t plat_time_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000u + (uint64_t)ts.tv_nsec / 1000u;
}
void plat_sleep_us(uint64_t us) { (void)us; }

void *plat_mem_alloc(size_t n) { return calloc(1, n); }
void plat_mem_free(void *p) { free(p); }
size_t plat_mem_available(void) { return 32u << 20; }

/* -------------------------------------------------------------- ficheros */
static const char *guest_str(uint32_t a)
{
    if (!a || a >= GUEST_SIZE) return "";
    return (const char *)(M + a);
}

static void map_path(const char *in, char *out, size_t n)
{
    char b[512];
    size_t k = 0;
    const char *p = strchr(in, ':');
    if (p) in = p + 1;
    while (*in == '/' || *in == '\\') in++;
    for (; *in && k + 1 < sizeof b; in++) b[k++] = (*in == '\\') ? '/' : *in;
    b[k] = 0;
    if (b[0] == '/') { snprintf(out, n, "%s", b); return; }
    if (strstr(b, "SLUS_202.46"))
        snprintf(out, n, "%s/upstream/fs/SLUS_202.46", CVS2_ROOT);
    else if (strstr(b, "PS2/"))
        snprintf(out, n, "%s/upstream/fs/%s", CVS2_ROOT, strstr(b, "PS2/"));
    else if (strstr(b, ".AFS"))
        snprintf(out, n, "%s/upstream/fs/PS2/%s", CVS2_ROOT, strrchr(b, '/') ? strrchr(b, '/') + 1 : b);
    else
        snprintf(out, n, "%s/upstream/fs/%s", CVS2_ROOT, b);
}

const char *plat_cd_image(void) { return getenv("CVS2_ISO"); }
int plat_data_present(void) { return adxf_has_data(); }
int plat_frame_goal(int def) { return def; }

plat_file *plat_file_open(const char *path, int write)
{
    char p[600];
    map_path(path, p, sizeof p);
    FILE *f = fopen(p, write ? "wb" : "rb");
    if (!f && plat_verbose) fprintf(stderr, "[file] no existe %s (%s)\n", path, p);
    return (plat_file *)f;
}
int plat_file_read(plat_file *f, void *buf, int n) { return f ? (int)fread(buf, 1, n, (FILE *)f) : -1; }
int plat_file_write(plat_file *f, const void *buf, int n) { return f ? (int)fwrite(buf, 1, n, (FILE *)f) : -1; }
long plat_file_seek(plat_file *f, long off, int whence)
{
    if (!f) return -1;
    fseek((FILE *)f, off, whence == 0 ? SEEK_SET : whence == 1 ? SEEK_CUR : SEEK_END);
    return ftell((FILE *)f);
}
long plat_file_size(plat_file *f)
{
    if (!f) return -1;
    long o = ftell((FILE *)f); fseek((FILE *)f, 0, SEEK_END); long n = ftell((FILE *)f); fseek((FILE *)f, o, SEEK_SET); return n;
}
void plat_file_close(plat_file *f) { if (f) fclose((FILE *)f); }

/* --------------------------------------------------------------- hilos */
plat_thread plat_thread_create(const char *name, void (*fn)(void *), void *arg)
{
    if (nth >= 64) return -1;
    snprintf(threads[nth].name, sizeof threads[nth].name, "%s", name ? name : "?");
    threads[nth].entry = (uint32_t)(uintptr_t)fn;
    threads[nth].arg = (uint32_t)(uintptr_t)arg;
    threads[nth].used = 1;
    return nth++;
}
int plat_thread_start(plat_thread t) { (void)t; return 0; }
int plat_thread_join(plat_thread t) { (void)t; return 0; }
void plat_thread_exit(void) {}
int plat_thread_id(void) { return 1; }
plat_sema plat_sema_create(int initial) { (void)initial; return 1; }
int plat_sema_wait(plat_sema s) { (void)s; return 0; }
int plat_sema_signal(plat_sema s) { (void)s; return 0; }
int plat_should_quit(void) { return 0; }
void plat_request_quit(void) {}

/* --------------------------------------------------------------- HLE */
static void setret(uint64_t v) { r[2] = v; r[3] = 0; }

static int gfd(uint32_t id) { return (int)id; }

static void hle_file(void)
{
    /* placeholder para futuras ampliaciones */
}

static void hle_printf(void)
{
    const char *fmt = guest_str((uint32_t)r[4]);
    /* los argumentos no se pueden formatear sin conocer la firma: se imprime
     * el texto tal cual y los cuatro primeros argumentos en hexadecimal. */
    if (plat_verbose) fprintf(stdout, "[guest] %s (a1=%llx a2=%llx a3=%llx)\n",
                              fmt, (unsigned long long)r[5], (unsigned long long)r[6], (unsigned long long)r[7]);
}

void plat_watch_wr32(uint32_t a, uint32_t v)
{
    { static int nbt; if (getenv("CVS2_WATCH_BT") && nbt < 3 && v == (uint32_t)strtoul(getenv("CVS2_WATCH_BT"), 0, 16)) { void *bt[16]; nbt++; int n = backtrace(bt, 16); fprintf(stderr, "[watch] backtrace:\n"); backtrace_symbols_fd(bt, n, 2); } }
    fprintf(stderr, "[watch] wr32 %08x = %08x fn=%08x ra=%08x\n", a, v, plat_last_fn, (uint32_t)r[31]);
}

void plat_hle_call(const char *name, uint32_t addr)
{
    if (fl_native_hle(name)) return;
    if (gs_hle_call(name)) return;      /* libgraph: sceGs* sobre el GS por software */
    static const char *seen[512];
    static int nseen;
    if (plat_verbose) {
        int i, known = 0;
        for (i = 0; i < nseen; i++) if (!strcmp(seen[i], name)) { known = 1; break; }
        if (!known) {
            if (nseen < 512) seen[nseen++] = name;
            fprintf(stderr, "[hle] %-28s %08x ra=%08x a0=%llx a1=%llx a2=%llx a3=%llx\n",
                    name, addr, (uint32_t)r[31], (unsigned long long)r[4], (unsigned long long)r[5],
                    (unsigned long long)r[6], (unsigned long long)r[7]);
        }
    }
    setret(0);

    /* Memory card (libmc).  Por defecto no hay tarjeta: el juego tiene un
     * camino propio para "sin tarjeta" y asi sale de la pantalla de
     * comprobacion del auto-load.  CVS2_MC=card simula una tarjeta. */
    if (!strncmp(name, "sceMc", 5)) {
        static int mc_mode = -1;                 /* 0 = sin tarjeta, 1 = con */
        if (mc_mode < 0) mc_mode = getenv("CVS2_MC") != NULL;
        if (getenv("CVS2_PAD_DEBUG"))
            fprintf(stderr, "[mc] %s a0=%llx a1=%llx a2=%llx\n", name,
                    (unsigned long long)r[4], (unsigned long long)r[5],
                    (unsigned long long)r[6]);
        if (!strcmp(name, "sceMcInit") || !strcmp(name, "sceMcEnd")) { setret(0); return; }
        if (!strcmp(name, "sceMcSync")) {
            uint32_t pr = (uint32_t)r[6];
            if (pr) wr32(pr, mc_mode ? 0 : 0xffffffffu);
            setret(1);
            return;
        }
        if (!strcmp(name, "sceMcGetInfo")) {
            if (!mc_mode) { setret(0xffffffffu); return; }
            if (r[6]) wr32((uint32_t)r[6], 0);      /* type */
            if (r[7]) wr32((uint32_t)r[7], 0x2000);  /* free */
            if (r[8]) wr32((uint32_t)r[8], 0);       /* format */
            setret(0);
            return;
        }
        setret(mc_mode ? 0 : 0xffffffffu);
        return;
    }

    if (!strcmp(name, "sceDmaReset")) { setret(0); return; }
    if (!strcmp(name, "sceDmaGetChan")) {
        static int off = -1;
        if (off < 0) off = getenv("CVS2_NO_DMA") != 0;
        setret(off ? 0 : dma_get_chan((int)r[4])); return;
    }
    if (!strcmp(name, "sceDmaSend")) {
        static int off = -1;
        if (off < 0) off = getenv("CVS2_NO_DMA") != 0;
        if (!off) dma_send((uint32_t)r[4], (uint32_t)r[5]);
        setret(0); return;
    }
    if (!strcmp(name, "sceDmaSync")) { setret(0); return; }
    if (!strcmp(name, "sceKernelGetThreadId")) { setret(1); return; }
    if (!strcmp(name, "sceKernelCreateThread")) {
        int id = 0x100 + nth;
        if (nth < 64) {
            snprintf(threads[nth].name, sizeof threads[nth].name, "%s", guest_str((uint32_t)r[4]));
            threads[nth].entry = (uint32_t)r[5];
            threads[nth].used = 1;
            nth++;
        }
        setret(id);
        return;
    }
    if (!strcmp(name, "sceKernelStartThread")) { setret(0); return; }
    if (!strcmp(name, "sceKernelWaitThreadEnd")) { setret(0); return; }
    if (!strcmp(name, "sceKernelDeleteThread")) { setret(0); return; }
    if (!strcmp(name, "sceKernelExitThread") || !strcmp(name, "sceKernelExitDeleteThread")) { return; }
    if (!strcmp(name, "sceKernelDelayThread") || !strcmp(name, "sceKernelDelayThread200")) { return; }
    if (!strcmp(name, "sceKernelSleepThread") || !strcmp(name, "sceKernelSleepThreadCB")) { return; }
    if (!strcmp(name, "sceKernelGetThreadStackFreeSize")) { setret(0x20000); return; }
    if (!strcmp(name, "sceKernelCreateSema") || !strcmp(name, "sceKernelCreateEventFlag") ||
        !strcmp(name, "sceKernelCreateMbx") || !strcmp(name, "sceKernelCreateMsgPipe") ||
        !strcmp(name, "sceKernelCreateVpl") || !strcmp(name, "sceKernelCreateFpl")) { setret(1); return; }
    if (!strcmp(name, "sceKernelWaitSema") || !strcmp(name, "sceKernelSignalSema") ||
        !strcmp(name, "sceKernelWaitEventFlag") || !strcmp(name, "sceKernelSetEventFlag") ||
        !strcmp(name, "sceKernelClearEventFlag") || !strcmp(name, "sceKernelDeleteSema") ||
        !strcmp(name, "sceKernelDeleteEventFlag")) { setret(0); return; }
    if (!strcmp(name, "sceKernelGetSystemTimeLow")) { setret((uint32_t)plat_time_us()); return; }
    if (!strcmp(name, "sceKernelGetSystemTimeWide")) { setret(plat_time_us()); return; }
    if (!strcmp(name, "sceKernelDevkitVersion")) { setret(0x06000010); return; }
    if (!strcmp(name, "sceKernelMaxFreeMemSize")) { setret(32u << 20); return; }
    if (!strcmp(name, "sceKernelTotalFreeMemSize")) { setret(40u << 20); return; }
    if (!strcmp(name, "sceKernelAllocPartitionMemory")) {
        static int next;
        int i = (next++) & 31;
        memblocks[i].addr = 0x05000000u + (uint32_t)i * 0x01000000u;
        memblocks[i].size = (uint32_t)r[7];
        memblocks[i].used = 1;
        setret(0x200 + i);
        return;
    }
    if (!strcmp(name, "sceKernelGetBlockHeadAddr")) {
        int i = (int)((uint32_t)r[4] - 0x200);
        setret((i >= 0 && i < 32 && memblocks[i].used) ? memblocks[i].addr : 0x05000000u);
        return;
    }
    if (!strcmp(name, "sceKernelGetThreadmanIdList") || !strcmp(name, "sceKernelGetModuleIdList")) { setret(0); return; }

    if (!strcmp(name, "scePowerSetClockFrequency")) { setret(0); return; }
    if (!strcmp(name, "scePowerGetCpuClockFrequency")) { setret(333); return; }
    if (!strcmp(name, "scePowerGetBusClockFrequency")) { setret(166); return; }

    if (!strcmp(name, "sceIoOpen")) {
        char p[512]; snprintf(p, sizeof p, "%s", guest_str((uint32_t)r[4]));
        char q[600]; map_path(p, q, sizeof q);
        FILE *f = fopen(q, "rb");
        int id = -1;
        if (f) { for (int i = 0; i < 64; i++) if (!files[i].used) { files[i].f = f; files[i].used = 1; id = 3 + i; break; } }
        else if (plat_verbose) fprintf(stderr, "[file] open fallo %s (%s)\n", p, q);
        setret((uint32_t)id);
        return;
    }
    if (!strcmp(name, "sceIoClose")) { int fd = gfd((uint32_t)r[4]) - 3; if (fd >= 0 && fd < 64 && files[fd].used) { fclose(files[fd].f); files[fd].used = 0; } setret(0); return; }
    if (!strcmp(name, "sceIoRead")) {
        int fd = gfd((uint32_t)r[4]) - 3;
        if (fd < 0 || fd >= 64 || !files[fd].used) { setret((uint32_t)-1); return; }
        setret((uint32_t)fread(M + (uint32_t)r[5], 1, (size_t)r[6], files[fd].f));
        return;
    }
    if (!strcmp(name, "sceIoWrite")) {
        int fd = gfd((uint32_t)r[4]) - 3;
        if (fd < 0 || fd >= 64 || !files[fd].used) { setret((uint32_t)-1); return; }
        setret((uint32_t)fwrite(M + (uint32_t)r[5], 1, (size_t)r[6], files[fd].f));
        return;
    }
    if (!strcmp(name, "sceIoLseek") || !strcmp(name, "sceIoLseek32")) {
        int fd = gfd((uint32_t)r[4]) - 3;
        if (fd < 0 || fd >= 64 || !files[fd].used) { setret((uint32_t)-1); return; }
        int wh = (int)r[6]; fseek(files[fd].f, (long)(int32_t)r[5], wh == 0 ? SEEK_SET : wh == 1 ? SEEK_CUR : SEEK_END);
        setret((uint32_t)ftell(files[fd].f));
        return;
    }
    if (!strcmp(name, "sceIoGetstat") || !strcmp(name, "sceIoDopen") || !strcmp(name, "sceIoDread") ||
        !strcmp(name, "sceIoDclose") || !strcmp(name, "sceIoRemove") || !strcmp(name, "sceIoMkdir")) { setret(0); return; }

    if (!strcmp(name, "sceSifInitRpc") || !strcmp(name, "sceSifBindRpc") || !strcmp(name, "sceSifCallRpc") ||
        !strcmp(name, "sceSifCheckStatRpc") || !strcmp(name, "sceSifGetOtherData") ||
        !strcmp(name, "sceSifSetRpcQueue") || !strcmp(name, "sceSifRegisterRpc") ||
        !strcmp(name, "sceSifRemoveRpc") || !strcmp(name, "sceSifRemoveRpcQueue")) { setret(0); return; }
    if (!strcmp(name, "sceSifRebootIop") || !strcmp(name, "sceSifSyncIop")) { setret(1); return; }
    if (!strcmp(name, "sceSifLoadModule") || !strcmp(name, "sceSifLoadModuleBuffer") ||
        !strcmp(name, "sceSifLoadStartModule")) { setret(1); return; }
    if (cd_hle(name)) return;
    if (!strcmp(name, "sceCdInit") || !strcmp(name, "sceCdMmode") || !strcmp(name, "sceCdSync") ||
        !strcmp(name, "sceCdDiskReady")) { setret(0); return; }

    if (!strncmp(name, "sceDma", 6) || !strncmp(name, "sceVif", 6) || !strncmp(name, "sceGif", 6) ||
        !strncmp(name, "sceGs", 5) || !strncmp(name, "sceGe", 5)) { setret(0); return; }
    if (!strcmp(name, "sceDisplaySetFrameBuf") || !strcmp(name, "sceDisplayWaitVblankStart") ||
        !strcmp(name, "sceDisplayWaitVblank") || !strcmp(name, "sceDisplaySetMode")) { vcount++; setret(0); return; }
    if (!strcmp(name, "sceDisplayGetVcount")) { setret(vcount++); return; }
    if (!strncmp(name, "sceCtrl", 7)) {
        if (!strcmp(name, "sceCtrlReadBufferPositive") && r[4] && r[4] + 64 < GUEST_SIZE) memset(M + r[4], 0, 64);
        setret(0); return;
    }
    if (pad_hle(name)) return;
    if (!strncmp(name, "sceAudio", 8)) { setret(0); return; }
    if (!strncmp(name, "sceRtc", 6)) { setret(0); return; }

    if (!strcmp(name, "printf")) { hle_printf(); return; }
    if (!strcmp(name, "kputchar")) { fputc((int)(r[4] & 0xff), stdout); return; }
    if (!strcmp(name, "VSync") || !strcmp(name, "VSync2")) { vcount++; return; }

    if (snd_hle(name)) return;          /* musica ADX y efectos (Tamsoft) */
    if (adxf_hle(name)) return;

    if (!strcmp(name, "ADXT_Create")) { setret(0x00550000u); return; }
    if (!strcmp(name, "ADXT_GetStat")) { setret(0); return; }
    if (!strcmp(name, "ADXF_GetPtStat") || !strcmp(name, "ADXF_GetStat")) { setret(3); return; }
    if (!strcmp(name, "ADXF_OpenAfs") || !strcmp(name, "ADXF_Open")) { setret(0x00551000u); return; }
    if (!strncmp(name, "ADXT_", 5) || !strncmp(name, "ADXF_", 5) ||
        !strncmp(name, "ADXM_", 5) || !strncmp(name, "tmsndPack", 9)) { setret(0); return; }

    if (!strncmp(name, "fl", 2)) { setret(0); return; }
    hle_file();
    setret(0);
}

static uint32_t last_ret_pc;
uint32_t plat_last_pc;
uint32_t plat_last_fn;
void plat_pc(uint32_t pc)
{
    plat_last_pc = pc;
}
void plat_ret_pc(uint32_t pc) { last_ret_pc = pc; }

void plat_leak(uint32_t addr, uint64_t before, uint64_t after)
{
    static long n, limit = -1;
    if (limit < 0) { const char *e = getenv("CVS2_LEAK"); limit = e ? atol(e) : 20; }
    if (n++ < limit)
        fprintf(stderr, "[leak] %08x sp %08llx -> %08llx (delta %lld) ra=%08x\n",
                addr, (unsigned long long)before, (unsigned long long)after,
                (long long)(after - before), last_ret_pc);
    fflush(stderr);
}

static uint32_t vblank_handler;
uint32_t plat_vblank_fn;

void plat_set_intc(int cause, uint32_t handler)
{
    if (cause == 2) vblank_handler = handler;
}

void plat_invoke_vblank(void)
{
    uint32_t h = vblank_handler ? vblank_handler : plat_vblank_fn;
    if (!h) return;
    uint64_t sr[32], shi = hi, slo = lo, shi1 = hi1, slo1 = lo1;
    uint32_t sf[32], sa[2], sfcr = fcr31;
    int scc = cc;
    memcpy(sr, r, sizeof sr); memcpy(sf, fpr, sizeof sf); sa[0] = facc[0]; sa[1] = facc[1];
    r[4] = 2; r[31] = 0xdeadbeefu;
    guest_call(h);
    memcpy(r, sr, sizeof sr); hi = shi; lo = slo; hi1 = shi1; lo1 = slo1;
    memcpy(fpr, sf, sizeof sf); facc[0] = sa[0]; facc[1] = sa[1]; fcr31 = sfcr; cc = scc;
}

uint64_t plat_frames;
void plat_frame(void)
{
    /* se presenta lo dibujado ANTES del vblank: el manejador del juego encola el clear/flip del frame siguiente */
    plat_frames++;
    { static long stopf = -1; if (stopf < 0) { const char *e = getenv("CVS2_STOP_FRAME"); stopf = e ? atol(e) : 0; }
      if (stopf > 0 && (long)plat_frames >= stopf) { setenv("CVS2_EXIT_CLEAN", "1", 1); plat_stop(); } }
    { extern void dma_frame(void); dma_frame(); }
    plat_invoke_vblank();
    if (plat_verbose && (plat_frames % 60) == 1)
        fprintf(stderr, "[frame] %llu calls=%llu fn=%08x ra=%08x\n", (unsigned long long)plat_frames,
                (unsigned long long)guest_calls, plat_last_fn, (uint32_t)r[31]);
    static uint32_t pad_prev;
    static int chain_on = -1;
    if (chain_on < 0) chain_on = getenv("CVS2_PAD_CHAIN") != NULL;
    if (chain_on) {
        uint32_t pad_now = rd32(0x54abd8u);
        if ((plat_frames % 20) == 0 || pad_now != pad_prev) {
            fprintf(stderr, "[pad2] f=%llu src0=%08x src1=%08x tab0=%08x tab1=%08x "
                            "k0=%04x h0=%04x k1=%04x\n",
                    (unsigned long long)plat_frames,
                    rd32(0x45f6e8u), rd32(0x45f6e8u + 0x34),
                    rd32(0x54abd8u), rd32(0x54abd8u + 0x88),
                    rd16(0x49d5d0u), rd16(0x49d5d0u + 4), rd16(0x49d5d0u + 0x14));
            pad_prev = pad_now;
        }
    }
    { static long dump_frame = -1;
      if (dump_frame < 0) { const char *e = getenv("CVS2_DUMP_FRAME"); dump_frame = e ? atol(e) : 0; }
      if (dump_frame && (long)plat_frames == dump_frame) { extern void plat_dump(void); plat_dump(); }
    }
    if (plat_verbose && ((plat_frames % 600) == 120)) {
        char b[512];
        dma_report(b, sizeof b);
        fprintf(stderr, "[%s]\n", b);
    }
}

void plat_dump(void)
{
    /* CVS2_DUMP="addr[:len][,addr[:len]]..." en hexadecimal */
    char buf[512], *tok, *save = NULL;
    const char *d = getenv("CVS2_DUMP");
    if (!d) return;
    snprintf(buf, sizeof buf, "%s", d);
    for (tok = strtok_r(buf, ",", &save); tok; tok = strtok_r(NULL, ",", &save)) {
        char *e;
        unsigned long a = strtoul(tok, &e, 16);
        unsigned long n = (*e == ':') ? strtoul(e + 1, NULL, 0) : 16;
        unsigned long i;
        fprintf(stderr, "[dump] %08lx:", a);
        for (i = 0; i < n; i++) {
            if (i && (i % 16) == 0) fprintf(stderr, "\n[dump] %08lx:", a + i);
            fprintf(stderr, " %02x", rd8((uint32_t)(a + i)));
        }
        fprintf(stderr, "\n");
    }
}

void plat_stop(void)
{
    plat_dump();
    { extern void plat_prof_dump(void); plat_prof_dump(); }
    fprintf(stderr, "\n[stop] frames=%llu calls=%llu fn=%08x pc=%08x ra=%08x sp=%08llx\n",
            (unsigned long long)plat_frames, (unsigned long long)guest_calls, plat_last_fn, plat_last_pc,
            (uint32_t)r[31], (unsigned long long)r[29]);
    fflush(stderr);
    { if (getenv("CVS2_EXIT_CLEAN")) exit(0); _exit(0); };
}

void plat_deep(uint32_t addr, int depth)
{
    fprintf(stderr, "\n[deep] depth=%d fn=%08x ra=%08x a0=%llx sp=%08llx\n",
            depth, addr, (uint32_t)r[31], (unsigned long long)r[4], (unsigned long long)r[29]);
    fflush(stderr);
    _exit(6);
}

/* Anillo con las ultimas entradas de funcion: al acercarse el desbordamiento
 * de pila se vuelca para ver el ciclo de recursion (CVS2_SP_TRACE=1). */
#define SPR_N 64
static uint32_t spr_buf[SPR_N];
static uint64_t spr_sp[SPR_N];
static unsigned spr_pos;
static int spr_dumped;

static void spr_dump(void)
{
    unsigned i;
    fprintf(stderr, "\n[sp-trace] ultimas %d entradas (de la mas vieja a la mas nueva):\n", SPR_N);
    for (i = 0; i < SPR_N; i++) {
        unsigned k = (spr_pos + i) & (SPR_N - 1);
        fprintf(stderr, "  %08x sp=%08llx\n", spr_buf[k], (unsigned long long)spr_sp[k]);
    }
    fprintf(stderr, "\n");
    fflush(stderr);
}

void plat_sp_note(uint32_t pc, uint64_t sp)
{
    static uint64_t minsp = 0x09f00000ull;
    if (sp < minsp) {
        if (sp + 0x100000ull < minsp) {
            fprintf(stderr, "[sp-min] pc=%08x sp=%08llx ra=%08x\n", pc,
                    (unsigned long long)sp, (uint32_t)r[31]);
            fflush(stderr);
            minsp = sp;
        }
    }
    if (!spr_dumped && sp < 0x08a00000ull) { spr_dumped = 1; spr_dump(); }
    if (sp < 0x08000000ull || sp > 0x0a000000ull) {
        fprintf(stderr, "\n[sp-write] pc=%08x sp=%08llx ra=%08x\n", pc,
                (unsigned long long)sp, (uint32_t)r[31]);
        fflush(stderr);
        _exit(5);
    }
}

/* Perfil de funciones: cuenta entradas por direccion (CVS2_PROF=1). */
#define PROF_N 16384
static uint32_t prof_key[PROF_N];
static uint64_t prof_cnt[PROF_N];

static void prof_add(uint32_t a)
{
    uint32_t i = (a * 2654435761u) & (PROF_N - 1);
    while (prof_key[i] && prof_key[i] != a) i = (i + 1) & (PROF_N - 1);
    prof_key[i] = a;
    prof_cnt[i]++;
}

void plat_prof_dump(void)
{
    int k, i;
    fprintf(stderr, "\n[prof] top funciones por numero de entradas\n");
    for (k = 0; k < 400; k++) {
        uint32_t best = 0;
        uint64_t bc = 0;
        for (i = 0; i < PROF_N; i++) if (prof_cnt[i] > bc) { bc = prof_cnt[i]; best = prof_key[i]; }
        if (!bc) break;
        fprintf(stderr, "[prof] %10llu %08x\n", (unsigned long long)bc, best);
        for (i = 0; i < PROF_N; i++) if (prof_key[i] == best) { prof_cnt[i] = 0; break; }
    }
}

void plat_check_sp(uint32_t addr)
{
    plat_last_fn = addr;
    { static int on = -1;
      if (on < 0) on = getenv("CVS2_SP_TRACE") != NULL;
      if (on) { unsigned k = spr_pos & (SPR_N - 1); spr_buf[k] = addr; spr_sp[k] = r[29]; spr_pos++; }
    }
    { static int prof_on = -1;
      if (prof_on < 0) prof_on = getenv("CVS2_PROF") != NULL;
      if (prof_on) prof_add(addr);
    }
    { static uint32_t trace_fn; static int inited;
      static long trace_max = -1;
      if (!inited) { const char *t = getenv("CVS2_TRACE_FN"); trace_fn = t ? (uint32_t)strtoul(t, 0, 16) : 0;
                     t = getenv("CVS2_TRACE_MAX"); trace_max = t ? atol(t) : 40; inited = 1; }
      static long trace_n;
      if (trace_fn && addr == trace_fn && trace_n++ < trace_max)
          fprintf(stderr, "[trace] fn=%08x a0=%llx a1=%llx a2=%llx a3=%llx ra=%08x sp=%08x\n",
                  addr, (unsigned long long)r[4], (unsigned long long)r[5],
                  (unsigned long long)r[6], (unsigned long long)r[7], (uint32_t)r[31], (uint32_t)r[29]);
    }
    if (r[29] < 0x08000000ull || r[29] > 0x0a000000ull) {
        fprintf(stderr, "\n[sp-entry] %08x sp=%08llx ra=%08x\n", addr,
                (unsigned long long)r[29], (uint32_t)r[31]);
        fflush(stderr);
        _exit(4);
    }
}

void plat_bad_sp(uint32_t addr)
{
    fprintf(stderr, "\n[sp] tras %08x sp=%08llx ra=%08x\n", addr,
            (unsigned long long)r[29], (uint32_t)r[31]);
    fflush(stderr);
    _exit(3);
}

void plat_unimpl(uint32_t addr)
{
    if (vu0_native(addr)) return;       /* sceVu0* */
    static unsigned n;
    if (plat_verbose && n < 40)
        fprintf(stderr, "[unimpl] %08x ra=%08x a0=%llx a1=%llx a2=%llx\n",
                addr, (uint32_t)r[31], (unsigned long long)r[4],
                (unsigned long long)r[5], (unsigned long long)r[6]);
    n++;
    setret(0);

    /* libc y sbrk: upstream las deja como stub porque usan MMI o syscalls.
     * En x86 se resuelven con la libc del host sobre la memoria del guest. */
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
        size_t k, nn = (size_t)r[6]; int c = (int)(r[5] & 0xff);
        for (k = 0; k < nn; k++) if (p[k] == c) { setret((uint32_t)r[4] + (uint32_t)k); return; }
        setret(0); return;
    }
    case 0x118ef8: {                       /* memcmp */
        const uint8_t *a = M + (uint32_t)r[4], *b = M + (uint32_t)r[5];
        size_t k, nn = (size_t)r[6];
        for (k = 0; k < nn; k++) if (a[k] != b[k]) { setret((uint32_t)(int32_t)(a[k] - b[k])); return; }
        setret(0); return;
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
    /* llamadas al sistema del EE y stubs de VU0/GS: se devuelve 0 */
    setret(0);
}


