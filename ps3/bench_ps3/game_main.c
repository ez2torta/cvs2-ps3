/* Version jugable en PS3 (PPU): el juego real con el backend C, GS por
 * software (plat/gs_soft.c) y salida de video RSX + mando (plat/ps3/rsx_front.c).
 * Mismo TITLE_ID que el bench, asi que usa los datos ya copiados al USRDIR.
 * Se compila con `make GAME=1` (scripts/build_ps3_game.sh).
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <lv2/process.h>
#include <sys/systime.h>

#include "runtime.h"
#include "plat.h"
#include "gfx.h"

extern const uint8_t guest_image_start[], guest_image_end[];
extern void vu1bench_run(int runs, void (*out)(const char *));
extern uint32_t plat_last_fn;

uint64_t bench_t0, bench_hz, bench_calls0;
int bench_goal = 300;
uint64_t plat_frames;

static uint8_t guest_ram[GUEST_RAM] __attribute__((aligned(64)));
static uint8_t hw_page[HW_SIZE] __attribute__((aligned(64)));

static inline uint64_t tb_read(void)
{
    uint64_t t;
    __asm__ volatile ("mftb %0" : "=r"(t));
    return t;
}

static void bench_mem(void)
{
    volatile uint32_t s = 0;
    const uint32_t n = 1u << 20;
    uint64_t t0 = tb_read(), t1;
    for (uint32_t i = 0; i < n; i += 4) s += rd32(0x00100000u + i);
    t1 = tb_read();
    double ns = (double)(t1 - t0) * 1e9 / (double)bench_hz / (double)(n / 4);
    printf("[bench] mem: %.2f ns por palabra leida (%u palabras) s=%u\n", ns, n / 4, s);
}

static uint8_t scratch_mem[0x4000] __attribute__((aligned(64)));

int main(int argc, char **argv)
{
    (void)argc; (void)argv;
    /* ajustes de velocidad para la PPU: campo 640x224 (la mitad de pixeles que el
       progresivo 640x448 del PC) y lineas duplicadas en vez de interpolar */
    { extern int gsw_progressive, gsw_vfilter; gsw_progressive = 0; gsw_vfilter = 0; }
    plat_status("main-enter");
    plat_start_watchdog();
    M = guest_ram;
    HW = hw_page;
    SCRATCH = scratch_mem;      /* scratchpad del EE (16 KB en 0x70000000): sin esto todo acceso iba a la direccion 0 */
    memset(SCRATCH, 0, sizeof scratch_mem);
    plat_status("mem-set");
    memset(M, 0, GUEST_RAM);
    memset(HW, 0, HW_SIZE);
    /* GS CSR real (0x12001000) -> offset 0x1000 de la pagina de hardware */
    wr64(0x12001000u, 8);       /* GS CSR real del EE */
    wr64(0x041a1000u, 8);       /* pagina GS falsa que consulta el juego (bit 3 idle) */
    plat_status("hw-seeded");

    size_t n = (size_t)(guest_image_end - guest_image_start);
    memcpy(M + 0x00100000u, guest_image_start, n);
    plat_status("guest-loaded");
    printf("[bench] guest %u bytes en %p, hw %p\n", (unsigned)n, (void *)M, (void *)HW);

    bench_goal = 0x7fffffff;        /* sin limite de frames: se sale con el boton PS */
    bench_hz = sysGetTimebaseFrequency();
    printf("[bench] datos=%d timebase %llu Hz, objetivo %d frames\n",
           plat_data_present(),
           (unsigned long long)bench_hz, bench_goal);

    for (int i = 0; i < 32; i++) r[i] = 0;
    hi = lo = hi1 = lo1 = 0;
    for (int i = 0; i < 32; i++) fpr[i] = 0;
    facc[0] = facc[1] = fcr31 = 0;
    cc = 0;

    r[28] = 0x003f7c70u;          /* $gp del guest */
    r[29] = 0x07f00000u;          /* pila dentro de los 128 MB */
    const char *arg0 = "cdrom0:\\SLUS_202.46;1";
    uint32_t as = 0x07e00000u, ap = 0x07e01000u;
    strcpy((char *)M + as, arg0);
    wr32(ap, as);
    wr32(ap + 4, 0);
    r[4] = 1;
    r[5] = ap;
    r[31] = 0xdeadbeef;

    gfx_stub_init(640, 448, "CvS2 PS3 bench");
    plat_status("gfx");

    plat_status("started");
    bench_t0 = tb_read();
    guest_call(0x001450e0u);      /* ps2_main */
    printf("[bench] main devolvio: frames=%llu calls=%llu fault=%d\n",
           (unsigned long long)plat_frames, (unsigned long long)guest_calls, guest_fault);
    sysProcessExit(0);
    return 0;
}

int gfx_stub_init(int w, int h, const char *title)
{
    printf("[gfx] stub %dx%d %s\n", w, h, title ? title : "");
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
