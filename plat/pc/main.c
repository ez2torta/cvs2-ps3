/* Arranque del guest en x86 (tarea 1.7).
 *
 * Carga la seccion `main` del ELF de PS2 en la memoria plana del guest, fija
 * $gp/$sp/argv y llama a `main` del juego. No dibuja: gfx es un stub.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <signal.h>
#include <unistd.h>

#include "runtime.h"
#include "plat.h"
#include "gfx.h"
#include "pad.h"
#include "dma.h"

extern uint32_t plat_last_fn;
extern uint64_t plat_frames;
extern uint32_t plat_last_pc;

#ifndef CVS2_ROOT
#define CVS2_ROOT "."
#endif

static uint8_t scratch_mem[0x4000] __attribute__((aligned(64)));
static int alarm_ticks;
/* Cada segundo se comprueba si el juego ha avanzado de frame.  Si lleva
 * `stall` segundos clavado, se vuelca el perfil (que dice donde esta) y se
 * sale: asi un cuelgue siempre deja diagnostico. */
static void on_alarm(int sig)
{
    static unsigned long long last_frames = ~0ull;
    static int stuck, stall = -1;
    (void)sig;
    if (stall < 0) { const char *e = getenv("CVS2_STALL"); stall = e ? atoi(e) : 5; }
    if (plat_frames == last_frames) {
        if (++stuck >= stall) {
            extern void plat_dump(void); extern void plat_prof_dump(void);
            fprintf(stderr, "\n[stall] %d s sin frames fn=%08x pc=%08x ra=%08x sp=%08x calls=%llu\n",
                    stuck, plat_last_fn, plat_last_pc, (uint32_t)r[31], (uint32_t)r[29],
                    (unsigned long long)guest_calls);
            fflush(stderr);
            { char d[512]; dma_report(d, sizeof d); fprintf(stderr, "%s\n", d); }
            plat_dump(); plat_prof_dump();
            _exit(7);
        }
    } else {
        stuck = 0;
        last_frames = plat_frames;
    }
    alarm_ticks++;
    if (getenv("CVS2_ALARM")) {
        fprintf(stderr, "[alarm %d] frames=%llu fn=%08x ra=%08x sp=%08x calls=%llu\n",
                alarm_ticks, (unsigned long long)plat_frames, plat_last_fn, (uint32_t)r[31],
                (uint32_t)r[29], (unsigned long long)guest_calls);
        fflush(stderr);
    }
    alarm(1);
}

static uint32_t eld32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static uint16_t eld16(const uint8_t *p) { return (uint16_t)(p[0] | (p[1] << 8)); }

typedef struct { const uint8_t *d; uint32_t shoff, shentsize, shnum, shstrndx; } Elf;

static int elf_open(Elf *e, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END); long n = ftell(f); fseek(f, 0, SEEK_SET);
    uint8_t *d = malloc((size_t)n);
    if (!d || fread(d, 1, (size_t)n, f) != (size_t)n) { fclose(f); free(d); return -1; }
    fclose(f);
    if (n < 0x34 || d[0] != 0x7f || d[1] != 'E' || d[2] != 'L' || d[3] != 'F' || d[4] != 1) return -1;
    e->d = d;
    e->shoff = eld32(d + 0x20);
    e->shentsize = eld16(d + 0x2e);
    e->shnum = eld16(d + 0x30);
    e->shstrndx = eld16(d + 0x32);
    return 0;
}

static const char *sh_name(const Elf *e, uint32_t off)
{
    uint32_t str = e->shoff + e->shstrndx * e->shentsize;
    uint32_t base = eld32(e->d + str + 0x10);
    return (const char *)(e->d + base + off);
}

static int elf_find_main(const Elf *e, uint32_t *base, const uint8_t **data, uint32_t *size)
{
    for (uint32_t i = 0; i < e->shnum; i++) {
        const uint8_t *h = e->d + e->shoff + i * e->shentsize;
        const char *nm = sh_name(e, eld32(h));
        if (!strcmp(nm, "main")) {
            *base = eld32(h + 0x0c);
            *data = e->d + eld32(h + 0x10);
            *size = eld32(h + 0x14);
            return 0;
        }
    }
    return -1;
}

static uint32_t elf_symbol(const Elf *e, const char *want)
{
    uint32_t symtab = 0, strtab = 0, nsym = 0, symentsz = 0;
    for (uint32_t i = 0; i < e->shnum; i++) {
        const uint8_t *h = e->d + e->shoff + i * e->shentsize;
        const char *nm = sh_name(e, eld32(h));
        if (!strcmp(nm, ".symtab")) {
            symtab = eld32(h + 0x10); nsym = eld32(h + 0x14); symentsz = eld32(h + 0x24);
            strtab = eld32(e->d + e->shoff + eld32(h + 0x18) * e->shentsize + 0x10);
        }
    }
    if (!symtab || !strtab) return 0;
    for (uint32_t i = 0; i < nsym; i++) {
        const uint8_t *s = e->d + symtab + i * symentsz;
        const char *nm = (const char *)(e->d + strtab + eld32(s));
        if (!strcmp(nm, want)) return eld32(s + 4);
    }
    return 0;
}

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : CVS2_ROOT "/upstream/fs/SLUS_202.46";
    Elf e;
    if (elf_open(&e, path) < 0) { fprintf(stderr, "no puedo leer el ELF %s\n", path); return 1; }
    uint32_t base, size;
    const uint8_t *data;
    if (elf_find_main(&e, &base, &data, &size) < 0) { fprintf(stderr, "sin seccion main\n"); return 1; }
    uint32_t entry = elf_symbol(&e, "main");
    if (!entry) entry = 0x1450e0;      /* ps2_main: main de Slus_202.46 */

    M = calloc(1, GUEST_SIZE);
    if (!M) { fprintf(stderr, "sin memoria para el guest\n"); return 1; }
    /* sin CVS2_INPUT se usa el guion por defecto (L, X: responde "Yes" a la pantalla de memory card) */
    if (!getenv("CVS2_NOSCRIPT")) pad_load(getenv("CVS2_INPUT"));   /* CVS2_NOSCRIPT=1: solo teclado (SDL) */
    { const char *v = getenv("CVS2_VBLANK_FN"); extern uint32_t plat_vblank_fn;
      plat_vblank_fn = v ? (uint32_t)strtoul(v, 0, 16) : 0; }
    { const char *w = getenv("CVS2_WATCH"); plat_watch_addr = w ? (uint32_t)strtoul(w, 0, 16) : 0;
      const char *s = getenv("CVS2_WATCH_SIZE"); plat_watch_size = s ? (uint32_t)strtoul(s, 0, 0) : 4; }
    SCRATCH = getenv("CVS2_SCRATCH_OLD") ? M : scratch_mem;
    if (SCRATCH == scratch_mem) memset(SCRATCH, 0, 0x4000);
    if (base + size > GUEST_SIZE) { fprintf(stderr, "imagen demasiado grande\n"); return 1; }
    memcpy(M + base, data, size);
    /* paginas de hardware del EE/GS: sin emulacion, se dejan en estado idle */
    memset(M + 0x04180000, 0, 0x30000);
    wr64(0x041a1000u, 8);                   /* pagina falsa PSP del GS */
    wr64(0x12001000u, 8);                   /* GS CSR real del EE: bit 3 = idle */

    if (!gfx_stub_init(640, 448, "CvS2 x86")) return 1;

    for (int i = 0; i < 32; i++) r[i] = 0;
    hi = lo = hi1 = lo1 = 0;
    for (int i = 0; i < 32; i++) fpr[i] = 0;
    facc[0] = facc[1] = fcr31 = 0;
    cc = 0;

    r[28] = 0x003f7c70u;               /* $gp del guest (GP_OLD) */
    r[29] = 0x09f00000u;               /* pila del guest */
    const char *arg0 = "cdrom0:\\SLUS_202.46;1";
    uint32_t as = 0x09e00000u, ap = 0x09e01000u;
    strcpy((char *)M + as, arg0);
    wr32(ap, as);
    wr32(ap + 4, 0);
    r[4] = 1;
    r[5] = ap;
    r[31] = 0xdeadbeef;

    fprintf(stderr, "[boot] ELF %s base=%08x size=%08x main=%08x\n", path, base, size, entry);
    fprintf(stderr, "[boot] gp=%08x sp=%08x\n", (uint32_t)r[28], (uint32_t)r[29]);
    if (strstr(arg0, "SLUS")) { /* argv listo */ }
    { const char *e = getenv("CVS2_MAX_CALLS"); if (e) plat_max_calls = strtoull(e, NULL, 0); }
    signal(SIGALRM, on_alarm);
    { const char *e = getenv("CVS2_ALARM"); alarm(e ? (unsigned)atoi(e) : 1); }
    guest_call(entry);
    fprintf(stderr, "[boot] main devolvio (fallo=%d)\n", guest_fault);
    return 0;
}

/* gfx nulo: en 2.2 se sustituye por el rasterizador por software */
int gfx_stub_init(int w, int h, const char *title)
{
    fprintf(stderr, "[gfx] stub %dx%d (%s)\n", w, h, title ? title : "");
    return 1;
}
void gfx_shutdown(void) {}
void gfx_begin_frame(void) {}
void gfx_end_frame(void) {}
void gfx_set_state(const gfx_state *s) { (void)s; }
void gfx_set_texture(const gfx_texture *t) { (void)t; }
void gfx_draw_tris(const gfx_vertex *v, int n) { (void)v; (void)n; }
void gfx_clear(uint32_t rgba, float depth) { (void)rgba; (void)depth; }
void gfx_flip(void) {}
int gfx_should_quit(void) { return 0; }
int gfx_init(int w, int h, const char *t) { return gfx_stub_init(w, h, t); }
