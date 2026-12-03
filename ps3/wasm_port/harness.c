/*
 * harness.c  Runs cvs2.wasm (through wasm2c) headless: the game's image for the ROM, a script of presses, frames
 * saved raw. The coroutines the game keeps are ucontext's, each with a slice of the wasm shadow stack of its own.
 */
#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <setjmp.h>
#ifdef __PPU__
#include <setjmp.h>
#include <sys/thread.h>
#include <sys/sem.h>
#include <sys/process.h>
#include <sys/systime.h>
#else
#include <ucontext.h>
#include <execinfo.h>
#endif

#include "cvs2.h"
#include "rdx.h"

struct w2c_env { int unused; };
struct w2c_wasi__snapshot__preview1 { int unused; };

static w2c_cvs2 inst;
static struct w2c_env env_i;
static struct w2c_wasi__snapshot__preview1 wasi_i;
static FILE* rom;
static uint32_t rom_size;
static uint64_t rom_reads;
#ifdef __PPU__
static double rom_clock_ms(void) { unsigned long long t; __asm__ volatile("mftb %0" : "=r"(t)); return (double)t / 79800.0; }
#else
static double rom_clock_ms(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6; }
#endif
volatile uint32_t sv_n; volatile double sv_ms; volatile uint64_t rom_bytes; volatile double rom_ms_acc, rom_ms_max;
/* trace counters, read by the heartbeat thread of the app (trace.txt) */
volatile uint32_t tr_create, tr_restart, tr_switch, tr_last_to, tr_rom_off, tr_rom_size;

/* memory.grow refused (WASM_RT_GROW_FAILED_HANDLER): the module asked for more than the fixed memory (CVS2_FIXEDMEM) */
volatile uint32_t grow_fails;
void cvs2_grow_failed(void) { grow_fails++; }

#define MEM (inst.w2c_memory.data)

/* ---- coroutines ---- */
#ifdef __PPU__
/* a coroutine is a PPU thread that waits on a semaphore of its own: one runs at a time */
typedef struct coro {
    sys_ppu_thread_t th;
    sys_sem_t sem;
    uint32_t wbase, wsize, wsp;
    uint32_t fn, arg;
    int started, restart, dead;
    jmp_buf home;
} coro;
#define MAXC 64
static coro* tab[MAXC];
static coro main_coro;
static coro* cur = &main_coro;
#define CSTACK (1u << 20)

static uint32_t id_of(coro* c) {
    int i;
    for (i = 0; i < MAXC; i++) if (tab[i] == c) return i + 1;
    for (i = 0; i < MAXC; i++) if (tab[i] == NULL) { tab[i] = c; return i + 1; }
    fprintf(stderr, "too many coroutines\n"); exit(1);
}
static coro* of_id(uint32_t id) { return tab[id - 1]; }

static void thread_main(void* p) {
    coro* c = p;
    sysSemWait(c->sem, 0);              /* until the first switch to it */
    if (c->dead) sysThreadExit(0);
    setjmp(c->home);
    c->restart = 0;
    w2c_cvs2_coro_entry(&inst, c->fn, c->arg);
    fprintf(stderr, "a coroutine returned\n");
    exit(1);
}
static void create_thread(coro* c) {
    sys_sem_attr_t at;
    memset(&at, 0, sizeof at);
    at.attr_protocol = SYS_SEM_ATTR_PROTOCOL;
    at.attr_pshared = SYS_SEM_ATTR_PSHARED;
    sysSemCreate(&c->sem, &at, 0, 1);
    if (sysThreadCreate(&c->th, thread_main, c, 1000, CSTACK, THREAD_JOINABLE, "coro") != 0) {
        fprintf(stderr, "thread create failed\n"); exit(1);
    }
}
u32 w2c_env_coro_self(struct w2c_env* i) { (void)i; return id_of(cur); }
u32 w2c_env_coro_create(struct w2c_env* i, u32 fn, u32 arg, u32 stack) {
    coro* c = calloc(1, sizeof *c);
    (void)i;
    tr_create++;
    c->wsize = stack ? stack : 65536;
    c->wbase = w2c_cvs2_malloc(&inst, c->wsize);
    c->wsp = c->wbase + c->wsize;
    c->fn = fn, c->arg = arg;
    create_thread(c);
    return id_of(c);
}
void w2c_env_coro_restart(struct w2c_env* i, u32 id, u32 fn, u32 arg) {
    coro* c = of_id(id);
    (void)i;
    tr_restart++;
    c->fn = fn, c->arg = arg;
    c->wsp = c->wbase + c->wsize;
    c->restart = 1;                     /* seen when it is next switched to, if it already ran */
}
void w2c_env_coro_delete(struct w2c_env* i, u32 id) {
    coro* c = of_id(id);
    (void)i;
    tab[id - 1] = NULL;
    c->dead = 1;
    sysSemPost(c->sem, 1);
    sysThreadJoin(c->th, NULL);
    sysSemDestroy(c->sem);
    w2c_cvs2_free(&inst, c->wbase);
    free(c);
}
void w2c_env_coro_switch(struct w2c_env* i, u32 id) {
    coro* to = of_id(id), *from = cur;
    (void)i;
    tr_switch++; tr_last_to = id;
    from->wsp = inst.w2c_0x5F_stack_pointer;
    inst.w2c_0x5F_stack_pointer = to->wsp;
    cur = to;
    from->started = 1;
    sysSemPost(to->sem, 1);
    sysSemWait(from->sem, 0);
    /* resumed: it is `from` again */
    if (from->dead) sysThreadExit(0);
    if (from->restart && from != &main_coro) longjmp(from->home, 1);
}
#else
typedef struct coro {
    ucontext_t ctx;
    void* cstack;
    uint32_t wbase, wsize, wsp;     /* the wasm shadow stack: its low end, size, and the pointer when switched out */
    uint32_t fn, arg;
    int live;
} coro;
#define MAXC 64
static coro* tab[MAXC];
static coro main_coro;
static coro* cur = &main_coro;
#define CSTACK (8u << 20)

static uint32_t id_of(coro* c) {
    int i;
    for (i = 0; i < MAXC; i++) if (tab[i] == c) return i + 1;
    for (i = 0; i < MAXC; i++) if (tab[i] == NULL) { tab[i] = c; return i + 1; }
    fprintf(stderr, "too many coroutines\n"); exit(1);
}
static coro* of_id(uint32_t id) { return tab[id - 1]; }

static void trampoline(void) {
    coro* c = cur;
    w2c_cvs2_coro_entry(&inst, c->fn, c->arg);
    fprintf(stderr, "a coroutine returned\n");
    exit(1);
}
static void prepare(coro* c) {
    getcontext(&c->ctx);
    c->ctx.uc_stack.ss_sp = c->cstack;
    c->ctx.uc_stack.ss_size = CSTACK;
    c->ctx.uc_link = NULL;
    makecontext(&c->ctx, trampoline, 0);
    c->wsp = c->wbase + c->wsize;
}
u32 w2c_env_coro_self(struct w2c_env* i) {
    (void)i;
    return id_of(cur);
}
u32 w2c_env_coro_create(struct w2c_env* i, u32 fn, u32 arg, u32 stack) {
    coro* c = calloc(1, sizeof *c);
    (void)i;
    c->cstack = malloc(CSTACK);
    c->wsize = stack ? stack : 65536;
    c->wbase = w2c_cvs2_malloc(&inst, c->wsize);
    c->fn = fn, c->arg = arg;
    prepare(c);
    return id_of(c);
}
void w2c_env_coro_restart(struct w2c_env* i, u32 id, u32 fn, u32 arg) {
    coro* c = of_id(id);
    (void)i;
    c->fn = fn, c->arg = arg;
    prepare(c);
}
void w2c_env_coro_delete(struct w2c_env* i, u32 id) {
    coro* c = of_id(id);
    (void)i;
    tab[id - 1] = NULL;
    w2c_cvs2_free(&inst, c->wbase);
    free(c->cstack);
    free(c);
}
void w2c_env_coro_switch(struct w2c_env* i, u32 id) {
    coro* to = of_id(id), *from = cur;
    (void)i;
    from->wsp = inst.w2c_0x5F_stack_pointer;
    inst.w2c_0x5F_stack_pointer = to->wsp;
    cur = to;
    swapcontext(&from->ctx, &to->ctx);
}

#endif

/* ---- traps: say which, and where the wasm stack was ---- */
void cvs2_trap(wasm_rt_trap_t code) {
    fprintf(stderr, "TRAP %d (%s) sp=%u\n", (int)code, wasm_rt_strerror(code), inst.w2c_0x5F_stack_pointer);
#ifndef __PPU__
    { void* bt[40]; int n = backtrace(bt, 40); backtrace_symbols_fd(bt, n, 2); }
#endif
    abort();
}

/* ---- jump points: snd_drv.c's setjmp/longjmp, done here (the frames between are plain C) ---- */
typedef struct { jmp_buf jb; int id; uint32_t sp; } tryf;
static tryf tstack[16];
static int tdepth;
u32 w2c_env_host_try(struct w2c_env* i, u32 id, u32 fn, u32 arg) {
    tryf* t = &tstack[tdepth++];
    wasm_rt_funcref_t* e;
    (void)i;
    t->id = (int)id;
    t->sp = inst.w2c_0x5F_stack_pointer;
    if (setjmp(t->jb) == 0) {
        e = &inst.w2c_0x5F_indirect_function_table.data[fn];
        ((void (*)(void*, u32))e->func)(e->module_instance, arg);
        tdepth--;
        return 0;
    }
    inst.w2c_0x5F_stack_pointer = t->sp;
    return 1;
}
void w2c_env_host_throw(struct w2c_env* i, u32 id) {
    int k;
    (void)i;
    for (k = tdepth - 1; k >= 0; k--) {
        if (tstack[k].id == (int)id) {
            tdepth = k;
            longjmp(tstack[k].jb, 1);
        }
    }
    fprintf(stderr, "host_throw(%u) with no try\n", id);
    abort();
}

/* ---- the host ---- */
u32 w2c_env_host_rom_read(struct w2c_env* i, u32 offset, u32 dst, u32 size) {
    (void)i;
    rom_reads++; tr_rom_off = offset; tr_rom_size = size;
#ifndef __PPU__
    if (getenv("CVS2_ROMLOG")) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); fprintf(stderr, "rom %llu off=%u size=%u t=%.1f ms\n", (unsigned long long)rom_reads, offset, size, ts.tv_sec * 1e3 + ts.tv_nsec / 1e6); }
#endif
    if ((uint64_t)offset + size > rom_size) return 0;
    if (dst + (uint64_t)size > inst.w2c_memory.size) return 0;
    {
        double a = rom_clock_ms(), ms; int ok;
        fseek(rom, offset, SEEK_SET);
        ok = fread(MEM + dst, 1, size, rom) == size;
        ms = rom_clock_ms() - a;
        rom_bytes += size; rom_ms_acc += ms; if (ms > rom_ms_max) rom_ms_max = ms;
        return ok;
    }
}
/* the board's saves (eeprom.bin, backup.bin): files in the save folder, written through a temporary one */
#ifdef CVS2_APP
#define SAVEDIR "/dev_hdd0/game/CVS2NAT01/USRDIR/"
#else
#define SAVEDIR "./"
#endif
u32 w2c_env_host_save_read(struct w2c_env* i, u32 name, u32 p, u32 size) {
    char path[300];
    FILE* f;
    int ok;
    (void)i;
    snprintf(path, sizeof path, SAVEDIR "%s", (const char*)MEM + name);
    f = fopen(path, "rb");
    if (!f) return 0;
    ok = fread(MEM + p, 1, size, f) == size;
    fclose(f);
    return ok;
}
u32 w2c_env_host_save_write(struct w2c_env* i, u32 name, u32 p, u32 size) {
    char path[300], tmp[310];
    FILE* f;
    int ok;
    (void)i;
    double t0 = rom_clock_ms();
    snprintf(path, sizeof path, SAVEDIR "%s", (const char*)MEM + name);
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    f = fopen(tmp, "wb");
    if (!f) return 0;
    ok = fwrite(MEM + p, 1, size, f) == size;
    ok = fclose(f) == 0 && ok;
    if (ok) { remove(path); rename(tmp, path); } else remove(tmp);
    sv_n++; sv_ms += rom_clock_ms() - t0;
    return ok;
}
u32 w2c_env_host_rom_size(struct w2c_env* i) { (void)i; return rom_size; }
/* the meshes the library hands to a back end that turns and lights models (rd_gpu_tl): the app's RSX keeps them in its
   memory; the PC's null back end only gives ids */
#ifdef CVS2_APP
#include "rd_rsx.h"
u32 w2c_env_host_gpu_mesh_make(struct w2c_env* i, u32 m) { (void)i; return (u32)rdg_mesh_make(MEM, m); }
void w2c_env_host_gpu_mesh_free(struct w2c_env* i, u32 id) { (void)i; rdg_mesh_free((int)id); }
u32 w2c_env_host_gpu_mesh_room(struct w2c_env* i) { (void)i; return rdg_mesh_room(); }
#else
static u32 pc_mesh_next;
u32 w2c_env_host_gpu_mesh_make(struct w2c_env* i, u32 m) { (void)i; (void)m; return pc_mesh_next++ & 4095; }
void w2c_env_host_gpu_mesh_free(struct w2c_env* i, u32 id) { (void)i; (void)id; }
u32 w2c_env_host_gpu_mesh_room(struct w2c_env* i) { (void)i; return 1u << 26; }
#endif
u32 w2c_env_syRtcGetDate(struct w2c_env* i, u32 p) { (void)i; (void)p; return 0; }

/* the module's memory is little-endian on every host (patch_w2c.py): its words read and written as such */
static u32 mem_rd32(u32 a) { return (u32)MEM[a] | (u32)MEM[a + 1] << 8 | (u32)MEM[a + 2] << 16 | (u32)MEM[a + 3] << 24; }
static void mem_wr32(u32 a, u32 v) { MEM[a] = (uint8_t)v; MEM[a + 1] = (uint8_t)(v >> 8); MEM[a + 2] = (uint8_t)(v >> 16); MEM[a + 3] = (uint8_t)(v >> 24); }
#ifdef CVS2_APP
static void say(const char* s);     /* app_ps3.c: the console's log (cvs2_rsx.txt) */
#endif

/* the game's host_log and printf. On the PPU this read the iovecs' words without swapping them: any message pointed
   far outside the memory (docs/PLAN-OPTIM-PPU.md, step 0). In the app each line goes to the log too */
u32 w2c_wasi__snapshot__preview1_fd_write(struct w2c_wasi__snapshot__preview1* i, u32 fd, u32 iov, u32 n, u32 nw) {
    u32 total = 0, k;
#ifdef CVS2_APP
    static char line[512];
    static u32 len;
#endif
    (void)i;
    for (k = 0; k < n; k++) {
        u32 p = mem_rd32(iov + 8 * k), l = mem_rd32(iov + 8 * k + 4);
        if ((uint64_t)p + l > inst.w2c_memory.size) break;
        fwrite(MEM + p, 1, l, fd == 1 ? stdout : stderr);
#ifdef CVS2_APP
        {
            u32 j;
            for (j = 0; j < l; j++) {
                char c = (char)MEM[p + j];
                if (c == '\n' || len == sizeof line - 1) { line[len] = 0; say(line); len = 0; if (c == '\n') continue; }
                line[len++] = c;
            }
        }
#endif
        total += l;
    }
    mem_wr32(nw, total);
    return 0;
}
void w2c_wasi__snapshot__preview1_proc_exit(struct w2c_wasi__snapshot__preview1* i, u32 code) {
    (void)i;
    fprintf(stderr, "proc_exit(%u)\n", code);
    exit((int)code);
}
u32 w2c_wasi__snapshot__preview1_clock_time_get(struct w2c_wasi__snapshot__preview1* i, u32 id, u64 prec, u32 out) {
    uint64_t t = 0;
    (void)i; (void)id; (void)prec;
    memcpy(MEM + out, &t, 8);
    return 0;
}
u32 w2c_wasi__snapshot__preview1_args_sizes_get(struct w2c_wasi__snapshot__preview1* i, u32 a, u32 b) {
    uint32_t z = 0;
    (void)i;
    memcpy(MEM + a, &z, 4); memcpy(MEM + b, &z, 4);
    return 0;
}
u32 w2c_wasi__snapshot__preview1_environ_sizes_get(struct w2c_wasi__snapshot__preview1* i, u32 a, u32 b) {
    return w2c_wasi__snapshot__preview1_args_sizes_get(i, a, b);
}

/* ---- input script: CVS2_PRESS=n:key,... (the native build's own) ---- */
static const struct { const char* name; uint32_t bit; } keys[] = {
    { "start", 0x8000 }, { "service", 0x4000 }, { "up", 0x2000 }, { "down", 0x1000 }, { "left", 0x0800 },
    { "right", 0x0400 }, { "b1", 0x0200 }, { "b2", 0x0100 }, { "b3", 0x0080 }, { "b4", 0x0040 }, { "b5", 0x0020 },
    { "b6", 0x0010 },
};
static uint32_t pressed(int side, unsigned frame, int* coin) {
    const char* p = getenv("CVS2_PRESS");
    uint32_t bits = 0;
    while (p != NULL && *p != 0) {
        char name[16];
        unsigned at;
        if (sscanf(p, "%u:%15[a-z0-9]", &at, name) == 2) {
            if (frame == at && strcmp(name, "coin") == 0) *coin = 1;
            if (frame >= at && frame < at + 5) {
                const char* key = side == 0 ? name : name[0] == 'p' && name[1] == '2' ? name + 2 : "";
                size_t k;
                for (k = 0; k < sizeof keys / sizeof keys[0]; k++) if (strcmp(key, keys[k].name) == 0) bits |= keys[k].bit;
            }
        }
        p = strchr(p, ',');
        p = p != NULL ? p + 1 : NULL;
    }
    return bits;
}
static int wanted(unsigned frame) {
    const char* p = getenv("CVS2_SHOT");
    while (p != NULL && *p != 0) {
        if ((unsigned)atoi(p) == frame) return 1;
        p = strchr(p, ',');
        p = p != NULL ? p + 1 : NULL;
    }
    return 0;
}

#ifdef __PPU__
#ifdef CVS2_APP
#include "app_ps3.c"
#else
#define TB_HZ 79800000.0
static FILE* logf;
#define LOG(...) do { fprintf(stdout, __VA_ARGS__); if (logf) { fprintf(logf, __VA_ARGS__); fflush(logf); } } while (0)
static uint64_t now_tb(void) { return __builtin_ppc_get_timebase(); }
SYS_PROCESS_PARAM(1001, 0x100000)

static volatile int hb2_stop;
static void hb2_run(void* arg) {
    uint32_t n = 0;
    (void)arg;
    while (!hb2_stop) {
        FILE* f;
        sysUsleep(5000000);
        if (hb2_stop) break;
        f = fopen("/dev_hdd0/tmp/cvs2_w2c_trace.txt", "a");
        if (f) {
            fprintf(f, "t=%us rom_reads=%u (ultima off=%u size=%u) coro: crear=%u reiniciar=%u switch=%u (a id %u)\n", (unsigned)(++n * 5),
                    (unsigned)rom_reads, (unsigned)tr_rom_off, (unsigned)tr_rom_size, (unsigned)tr_create, (unsigned)tr_restart,
                    (unsigned)tr_switch, (unsigned)tr_last_to);
            fclose(f);
        }
    }
    sysThreadExit(0);
}
int main(void) {
    static const char* roms[] = { "/dev_usb000/SNKGD_SL.BIN", "/dev_usb001/SNKGD_SL.BIN",
        "/dev_hdd0/game/CVS2NAT01/USRDIR/SNKGD_SL.BIN", "/dev_hdd0/tmp/SNKGD_SL.BIN", "/dev_hdd0/SNKGD_SL.BIN" };
    unsigned frames = 3700, f, k;
    double t_init, total = 0, mx = 0, blk = 0;
    int coin = 0;
    uint64_t t0;
    static char press[512] = "1000:start";
    for (k = 1500; k <= 2580; k += 120) { char b[32]; snprintf(b, sizeof b, ",%u:b1", k); strcat(press, b); }
    setenv("CVS2_PRESS", press, 1);
    logf = fopen("/dev_hdd0/tmp/cvs2_w2c.txt", "w");
    LOG("cvs2 wasm2c on the PPU\n");
    for (k = 0; k < sizeof roms / sizeof roms[0] && rom == NULL; k++) rom = fopen(roms[k], "rb");
    if (rom == NULL) { LOG("SNKGD_SL.BIN not found (usb or /dev_hdd0/game/CVS2NAT01/USRDIR)\n"); return 1; }
    fseek(rom, 0, SEEK_END); rom_size = (uint32_t)ftell(rom);
    {
        sys_sem_attr_t at;
        memset(&at, 0, sizeof at);
        at.attr_protocol = SYS_SEM_ATTR_PROTOCOL;
        at.attr_pshared = SYS_SEM_ATTR_PSHARED;
        sysSemCreate(&main_coro.sem, &at, 0, 1);
    }
    t0 = now_tb();
    LOG("rom %u bytes; instanciando el modulo\n", rom_size);
    wasm_rt_init();
    wasm2c_cvs2_instantiate(&inst, &env_i, &wasi_i);
    LOG("instanciado (memoria %u bytes); _initialize\n", (unsigned)inst.w2c_memory.size);
    w2c_cvs2_0x5Finitialize(&inst);
    LOG("_initialize listo; cvs2_init\n");
    main_coro.wsp = inst.w2c_0x5F_stack_pointer;
    { static sys_ppu_thread_t hbt; sysThreadCreate(&hbt, hb2_run, NULL, 900, 0x4000, THREAD_JOINABLE, "hb"); }
    if (w2c_cvs2_cvs2_init(&inst) != 0) { LOG("cvs2_init failed\n"); return 2; }
    hb2_stop = 1;
    t_init = (now_tb() - t0) / TB_HZ;
    LOG("init %.2f s, rom %u bytes\n", t_init, rom_size);
    {
        double win = 0;
        for (f = 0; f < frames; f++) {
            uint64_t a;
            double ms;
            uint32_t p1 = pressed(0, f, &coin), p2 = pressed(1, f, &coin);
            w2c_cvs2_cvs2_input(&inst, p1, p2, coin, 0);
            a = now_tb();
            w2c_cvs2_cvs2_frame(&inst, 0);
            ms = (now_tb() - a) * 1000.0 / TB_HZ;
            total += ms; win += ms;
            if (ms > mx) mx = ms;
            if (f % 300 == 299) { LOG("frames %u..%u: %.3f ms/frame avg (max so far %.2f)\n", f - 299, f, win / 300, mx); win = 0; }
        }
    }
    LOG("done: %u frames, %.3f ms/frame avg, %.2f ms worst; rom reads %llu\n", frames, total / frames, mx, (unsigned long long)rom_reads);
    (void)blk;
    if (logf) fclose(logf);
    return 0;
}
#endif
#else
void rdx_view(const RDX_FRAME* f, uint32_t* out);
static FILE* wavf; static uint32_t wav_n;
static const unsigned char wavh[44] = { 'R','I','F','F',0,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,1,0,2,0,0,0,0,0,0,0,0,0,4,0,16,0,'d','a','t','a',0,0,0,0 };
static int use_rdx;
static RDX_FRAME rdxf;
/* two bump arenas by frame parity, as on the console (a malloc per texture, never freed, filled the PC's memory) */
#define RDX_ARENA (48u << 20)
static uint8_t* rdx_arena[2]; static size_t rdx_pos[2];
static void* rdx_alloc(int arena, size_t bytes, uint32_t* off) {
    size_t n = (bytes + 127) & ~(size_t)127;
    if (!rdx_arena[arena]) rdx_arena[arena] = malloc(RDX_ARENA);
    if (!rdx_arena[arena] || rdx_pos[arena] + n > RDX_ARENA) return NULL;
    *off = (uint32_t)rdx_pos[arena];
    rdx_pos[arena] += n;
    return rdx_arena[arena] + rdx_pos[arena] - n;
}
static void rdx_flush(int arena) { rdx_pos[arena] = 0; }
static double rdx_now(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec * 1e3 + ts.tv_nsec / 1e6; }
/* a profile of the game's frames (CVS2_PROF=first:last): the interrupted address, 1000 times a second, put to the function
   that holds it (dladdr: the binary is linked -rdynamic, and the module's functions are not static). CVS2_FTIME=n: the
   game's ms a frame, each n frames */
#include <signal.h>
#include <sys/time.h>
#include <dlfcn.h>
#include <ucontext.h>
#define PROF_MAX (1u << 21)
static void* prof_pc[PROF_MAX];
static volatile unsigned prof_n;
static volatile int prof_on;
static void prof_handler(int sig, siginfo_t* si, void* uc) {
    (void)sig; (void)si;
    if (prof_on && prof_n < PROF_MAX) prof_pc[prof_n++] = (void*)((ucontext_t*)uc)->uc_mcontext.gregs[REG_RIP];
}
static void prof_start(void) {
    struct sigaction sa;
    struct itimerval it;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = prof_handler; sa.sa_flags = SA_SIGINFO | SA_RESTART;
    sigaction(SIGALRM, &sa, NULL);
    it.it_interval.tv_sec = 0; it.it_interval.tv_usec = 50; it.it_value = it.it_interval;
    setitimer(ITIMER_REAL, &it, NULL);
}
typedef struct { const char* name; unsigned n; } PROF_ROW;
static int prof_cmp(const void* a, const void* b) { return (int)((const PROF_ROW*)b)->n - (int)((const PROF_ROW*)a)->n; }
static void prof_report(void) {
    PROF_ROW* rows = calloc(prof_n + 1, sizeof *rows);
    unsigned i, j, nr = 0, top;
    for (i = 0; i < prof_n; i++) {
        Dl_info di;
        const char* nm = dladdr(prof_pc[i], &di) && di.dli_sname ? di.dli_sname : "?";
        for (j = 0; j < nr; j++) if (rows[j].name == nm || strcmp(rows[j].name, nm) == 0) break;
        if (j == nr) { rows[nr].name = nm; rows[nr].n = 0; nr++; }
        rows[j].n++;
    }
    qsort(rows, nr, sizeof *rows, prof_cmp);
    fprintf(stderr, "perfil: %u muestras\n", prof_n);
    for (top = 0; top < nr && top < 45; top++) fprintf(stderr, "  %5.1f%%  %s\n", 100.0 * rows[top].n / prof_n, rows[top].name);
    free(rows);
}
static const RDX_HOST rdx_host = { rdx_alloc, rdx_flush, rdx_now };
#include "lab.inc.c"
int main(int argc, char** argv) {
    unsigned frames = argc > 2 ? (unsigned)atoi(argv[2]) : 100, f;
    const char* rompath = argc > 1 ? argv[1] : "arcade/SNKGD_SL.BIN";
    rom = fopen(rompath, "rb");
    if (rom == NULL) { perror(rompath); return 1; }
    fseek(rom, 0, SEEK_END); rom_size = (uint32_t)ftell(rom);
    wasm_rt_init();
    wasm2c_cvs2_instantiate(&inst, &env_i, &wasi_i);
    main_coro.wsp = inst.w2c_0x5F_stack_pointer;
    w2c_cvs2_0x5Finitialize(&inst);
    main_coro.wsp = inst.w2c_0x5F_stack_pointer;
    {
        u32 r = w2c_cvs2_cvs2_init(&inst);
        fprintf(stderr, "cvs2_init -> %d\n", (int)r);
        if (r != 0) return 2;
    }
    if (getenv("CVS2_LAB")) return lab_main(argc, argv);
    if (getenv("CVS2_RDX")) {
        u32 lp = w2c_cvs2_malloc(&inst, 4 * L_WORDS);
        uint32_t lay[L_WORDS];
        w2c_cvs2_cvs2_rd_layout(&inst, lp);
        memcpy(lay, MEM + lp, sizeof lay);
        use_rdx = 1;
        rdx_init(&rdx_host, lay);
    }
    if (getenv("CVS2_WAV")) wavf = fopen(getenv("CVS2_WAV"), "wb"), fwrite(wavh, 1, 44, wavf);
    if (getenv("CVS2_CULL_EARLY")) w2c_cvs2_cvs2_set_cull_early(&inst, atoi(getenv("CVS2_CULL_EARLY")));
    if (getenv("CVS2_GPU_TL")) w2c_cvs2_cvs2_set_gpu_tl(&inst, atoi(getenv("CVS2_GPU_TL")));
    unsigned prof_a = ~0u, prof_b = 0, ftime_n = getenv("CVS2_FTIME") ? (unsigned)atoi(getenv("CVS2_FTIME")) : 0;
    double ft_acc = 0, ft_max = 0;
    if (getenv("CVS2_PROF")) { sscanf(getenv("CVS2_PROF"), "%u:%u", &prof_a, &prof_b); prof_start(); }
    for (f = 0; f < frames; f++) {
        int coin = 0;
        uint32_t p1 = pressed(0, f, &coin), p2 = pressed(1, f, &coin);
        int shot = wanted(f);
        w2c_cvs2_cvs2_input(&inst, p1, p2, coin, 0);
        prof_on = f >= prof_a && f <= prof_b;
        { struct timespec t0, t1; double ms;
          clock_gettime(CLOCK_MONOTONIC, &t0);
          w2c_cvs2_cvs2_frame(&inst, shot | (use_rdx ? 2 : 0));
          clock_gettime(CLOCK_MONOTONIC, &t1);
          ms = (t1.tv_sec - t0.tv_sec) * 1e3 + (t1.tv_nsec - t0.tv_nsec) / 1e6;
          ft_acc += ms; if (ms > ft_max) ft_max = ms;
          if (ftime_n && f % ftime_n == ftime_n - 1) { fprintf(stderr, "ftime %u: %.3f ms (max %.2f)\n", f + 1, ft_acc / ftime_n, ft_max); ft_acc = ft_max = 0; } }
        prof_on = 0;
        if (wavf) {
            u32 n = w2c_cvs2_cvs2_snd_frame(&inst), p = w2c_cvs2_cvs2_snd_ptr(&inst);
            if (p && n) { fwrite(MEM + p, 4, n, wavf); wav_n += n; }
        }
        if (use_rdx) {
            char b[1024];
            rdx_build(MEM, &rdxf, (int)(f & 1));
            if (f % 300 == 0 || shot) fprintf(stderr, "%s\n", rdx_summary(&rdxf, b, sizeof b));
            if (shot && getenv("CVS2_RDXVIEW")) {
                static uint32_t img[640 * 480];
                char nm[64];
                FILE* o;
                rdx_view(&rdxf, img);
                snprintf(nm, sizeof nm, "rdxview_%u.raw", f);
                o = fopen(nm, "wb");
                fwrite(img, 4, 640 * 480, o);
                fclose(o);
            }
            w2c_cvs2_cvs2_rd_begin(&inst);
        }
        if (shot) {
            char name[64];
            u32 fb = w2c_cvs2_cvs2_fb(&inst);
            uint64_t h = 1469598103934665603ull;
            size_t k;
            FILE* o;
            snprintf(name, sizeof name, "wshot_%u.raw", f);
            o = fopen(name, "wb");
            fwrite(MEM + fb, 4, 640 * 480, o);
            fclose(o);
            for (k = 0; k < 640u * 480u * 4u; k++) h = (h ^ MEM[fb + k]) * 1099511628211ull;
            fprintf(stderr, "frame %u hash %016llx\n", f, (unsigned long long)h);
        }
        if (f % 300 == 0) fprintf(stderr, "frame %u (rom reads %llu)\n", f, (unsigned long long)rom_reads);
    }
    if (wavf) {
        uint32_t d = wav_n * 4, r = d + 36, sr = 44100, br = 44100 * 4;
        fseek(wavf, 4, SEEK_SET); fwrite(&r, 4, 1, wavf);
        fseek(wavf, 24, SEEK_SET); fwrite(&sr, 4, 1, wavf); fwrite(&br, 4, 1, wavf);
        fseek(wavf, 40, SEEK_SET); fwrite(&d, 4, 1, wavf);
        fclose(wavf);
    }
    if (getenv("CVS2_GPU_TL")) {
        u32 lp = w2c_cvs2_malloc(&inst, 32);
        uint32_t o[6];
        int k;
        w2c_cvs2_cvs2_gpu_stats(&inst, lp);
        for (k = 0; k < 6; k++) o[k] = (uint32_t)MEM[lp + 4 * k] | (uint32_t)MEM[lp + 4 * k + 1] << 8 | (uint32_t)MEM[lp + 4 * k + 2] << 16 | (uint32_t)MEM[lp + 4 * k + 3] << 24;
        fprintf(stderr, "gpu_tl: %u mallas hechas, %u liberadas, %u grupos en %u frames (max %u por frame), %u triangulos de grupos\n", o[0], o[1], o[2], o[5], o[4], o[3]);
    }
    if (prof_n) prof_report();
    fprintf(stderr, "memoria wasm al final: %llu bytes (%llu paginas), crecimientos rechazados %u\n",
            (unsigned long long)inst.w2c_memory.size, (unsigned long long)inst.w2c_memory.pages, (unsigned)grow_fails);
    return 0;
}
#endif
