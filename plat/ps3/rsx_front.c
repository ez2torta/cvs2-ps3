/* Frontend PS3: muestra el GS por software en la salida de video con RSX/gcm
 * y lee el mando con libio.
 *
 *  - Resolucion: 720p si el televisor la admite (si no, la actual).
 *  - La imagen 640x448 se escala (vecino mas proximo) a la altura completa,
 *    manteniendo la proporcion, y se centra con barras negras.
 *  - Doble buffer con flip en vsync (gcmSetFlip + gcmSetWaitFlip).
 *  - Mando: ioPadGetData -> mascara PS2 (la misma que sdl_pad_keys en PC).
 *
 * Los simbolos sdl_present / sdl_pad_keys se llaman asi para que gs_soft.c y
 * pad.c los enlacen igual que en PC (referencias debiles).
 */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <malloc.h>
#include <unistd.h>
#include <sysutil/video.h>
#include <sysutil/sysutil.h>
#include <rsx/rsx.h>
#include <io/pad.h>
#include <sys/systime.h>

#include "gs_soft.h"
#ifdef CVS2_GS_RSX
#include "gs_rsx.h"
#endif
#include "plat.h"
extern uint64_t gs_fno;
#define plat_frames gs_fno

#define CB_SIZE   0x100000
#define HOST_SIZE (16 * 1024 * 1024)
#define NBUF 2

static gcmContextData *ctx;
static uint32_t dw, dh, dpitch;
static uint32_t *fbuf[NBUF];
static uint32_t foff[NBUF];
static int cur, first = 1, inited, dead;
static int quit_req;
static uint8_t frame_rgb[640 * 448 * 3];
/* mapas de escalado */
static uint32_t dst_x0, dst_w, dst_y0, dst_h;
static uint16_t *xmap, *ymap;
static uint32_t *line;
static padInfo pinfo;
static uint64_t nflip, t_first, hz;
static int present_every = 2;

static void sysutil_cb(u64 status, u64 param, void *usrdata)
{
    (void)param; (void)usrdata;
    if (status == SYSUTIL_EXIT_GAME) quit_req = 1;
}

static void wait_rsx(void)
{
    /* espera a que el flip anterior se haya completado; si la GPU no responde en 3 s lo registra y sigue */
    uint32_t n = 0;
    while (gcmGetFlipStatus() != 0) {
        usleep(200);
        if (++n == 15000) {
            static int rep;
            if (rep++ < 3) {
                char b[160];
                gcmControlRegister *c = gcmGetControlRegister();
                snprintf(b, sizeof b, "rsx: FLIP COLGADO 3 s: get=%08x put=%08x ref=%08x frame=%llu", c->get, c->put, c->ref,
                         (unsigned long long)nflip);
                plat_status(b);
            }
            break;
        }
    }
    gcmResetFlipStatus();
}

static void init(void)
{
    videoState st;
    videoResolution res;
    videoConfiguration vc;
    void *host;
    uint32_t i;

    inited = 1;
    hz = sysGetTimebaseFrequency();
    sysUtilRegisterCallback(0, sysutil_cb, NULL);

    host = memalign(1024 * 1024, HOST_SIZE);
    if (!host || rsxInit(&ctx, CB_SIZE, HOST_SIZE, host) != 0) {
        plat_status("rsx: rsxInit fallo"); dead = 1; return;
    }
    if (videoGetState(0, 0, &st) != 0 || st.state != 0) {
        plat_status("rsx: sin salida de video"); dead = 1; return;
    }
    /* preferir 720p */
    {
        uint32_t id = st.displayMode.resolution;
        if (videoGetResolutionAvailability(VIDEO_PRIMARY, VIDEO_RESOLUTION_720, VIDEO_ASPECT_AUTO, 0) == 1)
            id = VIDEO_RESOLUTION_720;
        if (videoGetResolution(id, &res) != 0) { plat_status("rsx: videoGetResolution fallo"); dead = 1; return; }
        memset(&vc, 0, sizeof vc);
        vc.resolution = id;
        vc.format = VIDEO_BUFFER_FORMAT_XRGB;
        vc.pitch = res.width * 4;
        vc.aspect = VIDEO_ASPECT_AUTO;
        if (videoConfigure(VIDEO_PRIMARY, &vc, NULL, 0) != 0) {
            plat_status("rsx: videoConfigure fallo"); dead = 1; return;
        }
    }
    dw = res.width; dh = res.height; dpitch = res.width * 4;
    {
        char b[96];
        snprintf(b, sizeof b, "rsx: video %ux%u", dw, dh);
        plat_status(b);
    }
    gcmSetFlipMode(GCM_FLIP_VSYNC);
    for (i = 0; i < NBUF; i++) {
        fbuf[i] = (uint32_t *)rsxMemalign(64, dpitch * dh);
        if (!fbuf[i] || rsxAddressToOffset(fbuf[i], &foff[i]) != 0) {
            plat_status("rsx: sin memoria de video"); dead = 1; return;
        }
        gcmSetDisplayBuffer(i, foff[i], dpitch, dw, dh);
        memset(fbuf[i], 0, dpitch * dh);
    }
    gcmResetFlipStatus();
#ifdef CVS2_GS_RSX
    if (gsr_init(ctx, dw, dh, dpitch) == 0) { present_every = 1; gsr_set_display(foff[0]); }
#endif

    /* rectangulo destino: altura completa, ancho segun proporcion 640:448 */
    dst_h = dh;
    dst_w = (dh * 640u) / 448u;
    if (dst_w > dw) { dst_w = dw; dst_h = (dw * 448u) / 640u; }
    dst_x0 = (dw - dst_w) / 2;
    dst_y0 = (dh - dst_h) / 2;
    xmap = malloc(dst_w * sizeof *xmap);
    ymap = malloc(dst_h * sizeof *ymap);
    line = memalign(64, dw * 4);
    for (i = 0; i < dst_w; i++) xmap[i] = (uint16_t)((i * 640u) / dst_w);
    for (i = 0; i < dst_h; i++) ymap[i] = (uint16_t)((i * 448u) / dst_h);

    ioPadInit(7);
}

/* escala frame_rgb (640x448 RGB) al buffer de video */
static void blit(uint32_t *dst)
{
    uint32_t y;
    int prev = -1;
    uint32_t pad_l = dst_x0, pad_r = dw - dst_x0 - dst_w;
    for (y = 0; y < dst_h; y++) {
        int sy = ymap[y];
        uint32_t *d = dst + (size_t)(dst_y0 + y) * (dpitch / 4);
        if (sy != prev) {
            const uint8_t *s = frame_rgb + (size_t)sy * 640 * 3;
            uint32_t *o = line;
            uint32_t x;
            for (x = 0; x < pad_l; x++) *o++ = 0;
            for (x = 0; x < dst_w; x++) {
                const uint8_t *p = s + xmap[x] * 3;
                *o++ = ((uint32_t)p[0] << 16) | ((uint32_t)p[1] << 8) | p[2];
            }
            for (x = 0; x < pad_r; x++) *o++ = 0;
            prev = sy;
        }
        memcpy(d, line, dw * 4);
    }
}

/* Capturas de pantalla para depurar el RSX: si existe "shots.txt" en USRDIR con "every=N" o una lista de frames,
 * se guarda el buffer de video ya mostrado como shot_FFFFF.ppm (1280x720). Se leen por FTP. */
static int shot_list[64], shot_n, shot_every, shot_loaded, shot_count;
static volatile int shot_req;   /* L3+R3 en el mando: captura en el siguiente frame */
static void shots_load(void)
{
    plat_file *f = plat_file_open("shots.txt", 0);
    char b[512]; int n, i = 0;
    shot_loaded = 1;
    if (!f) return;
    n = plat_file_read(f, b, (int)sizeof b - 1); plat_file_close(f);
    if (n <= 0) return;
    b[n] = 0;
    if (sscanf(b, "every=%d", &shot_every) == 1) return;
    { char *q = b; while (*q && shot_n < 64) { int v = (int)strtol(q, &q, 10); if (v > 0) shot_list[shot_n++] = v; while (*q && (*q < '0' || *q > '9')) q++; } }
    (void)i;
}
static void shot_save(const uint32_t *src, uint64_t frame)
{
    char nm[48]; plat_file *f; uint8_t *row; uint32_t y, x;
    if (shot_count >= 40) return;
    snprintf(nm, sizeof nm, "shot_%05llu.ppm", (unsigned long long)frame);
    f = plat_file_open(nm, 1);
    if (!f) return;
    { char h[32]; int hl = snprintf(h, sizeof h, "P6\n%u %u\n255\n", dw, dh); plat_file_write(f, h, hl); }
    row = (uint8_t *)malloc(dw * 3);
    if (row) {
        for (y = 0; y < dh; y++) {
            const uint32_t *p = src + (size_t)y * (dpitch / 4);
            for (x = 0; x < dw; x++) { uint32_t c = p[x]; row[x * 3] = (uint8_t)(c >> 16); row[x * 3 + 1] = (uint8_t)(c >> 8); row[x * 3 + 2] = (uint8_t)c; }
            plat_file_write(f, row, (int)(dw * 3));
        }
        free(row);
    }
    plat_file_close(f);
    shot_count++;
    { char b[64]; snprintf(b, sizeof b, "rsx: captura %s", nm); plat_status(b); }
}
static int shot_due(uint64_t fr)
{
    int i;
    if (!shot_loaded) shots_load();
    if (shot_req) { shot_req = 0; return 1; }
    if (shot_every > 0) return fr > 0 && (fr % (uint64_t)shot_every) == 0;
    for (i = 0; i < shot_n; i++) if ((uint64_t)shot_list[i] == fr) return 1;
    return 0;
}

extern uint64_t prof_present;
static inline uint64_t tbr(void) { uint64_t t; __asm__ volatile ("mftb %0" : "=r"(t)); return t; }

void sdl_present(void)
{
    uint64_t tp0 = tbr();
    uint32_t *dst;
    extern uint64_t plat_frames;
    if (!inited) init();
    sysUtilCheckCallback();
    if (quit_req) { extern void plat_stop(void); plat_stop(); }
    if (dead) return;
#ifdef CVS2_GS_RSX
    if (gsr_on) {
        gsr_present(foff[cur]);
        if (!first) wait_rsx();
        first = 0;
        if (shot_due(plat_frames)) shot_save(fbuf[(cur + NBUF - 1) % NBUF], plat_frames);   /* el buffer ya mostrado */
        gcmSetFlip(ctx, cur);
        rsxFlushBuffer(ctx);
        gcmSetWaitFlip(ctx);
        cur = (cur + 1) % NBUF;
        gsr_set_display(foff[cur]);
        gsr_frame_end();
        prof_present += tbr() - tp0;
        if (!nflip) t_first = sysGetSystemTime();
        nflip++;
        if ((nflip % 120) == 0) {
            char b[200];
            uint64_t us = sysGetSystemTime() - t_first;
            snprintf(b, sizeof b, "rsx: %llu presentados, %.2f fps medios", (unsigned long long)nflip, us ? (double)nflip * 1e6 / (double)us : 0.0);
            plat_status(b);
            gsr_stats(b, sizeof b);
            plat_status(b);
        }
        return;
    }
#endif
    /* presentar solo 1 de cada PRESENT_EVERY frames: la conversion y el escalado
       cuestan lo suyo en la PPU; la logica sigue a su ritmo */
    if (present_every > 1 && (plat_frames % (uint64_t)present_every)) { prof_present += tbr() - tp0; return; }
    gsw_get_frame(frame_rgb);
    dst = fbuf[cur];
    if (dst_y0 && first) { /* las barras ya estan a 0 por el memset inicial */ }
    blit(dst);
    if (!first) wait_rsx();
    first = 0;
    gcmSetFlip(ctx, cur);
    rsxFlushBuffer(ctx);
    gcmSetWaitFlip(ctx);
    cur = (cur + 1) % NBUF;
    prof_present += tbr() - tp0;
    if (!nflip) t_first = sysGetSystemTime();
    nflip++;
    if ((nflip % 120) == 0) {
        char b[96];
        uint64_t us = sysGetSystemTime() - t_first;
        snprintf(b, sizeof b, "rsx: %llu presentados, %.2f fps medios",
                 (unsigned long long)nflip, us ? (double)nflip * 1e6 / (double)us : 0.0);
        plat_status(b);
    }
}

uint32_t sdl_pad_keys(int port)
{
    padData d;
    uint32_t m = 0;
    static uint32_t last[2];
    if (port > 1) return 0;
    if (!inited) return 0;
    if (ioPadGetInfo(&pinfo) != 0) return 0;
    if (!pinfo.status[port]) { last[port] = 0; return 0; }
    if (ioPadGetData((u32)port, &d) != 0) return last[port];
    /* len == 0: sin datos nuevos desde la ultima lectura (el juego lee varias veces por frame):
     * se mantiene el estado anterior en vez de soltar los botones */
    if (d.len == 0) return last[port];
    if (d.BTN_LEFT)     m |= 0x0080;
    if (d.BTN_RIGHT)    m |= 0x0020;
    if (d.BTN_UP)       m |= 0x0010;
    if (d.BTN_DOWN)     m |= 0x0040;
    if (d.BTN_CROSS)    m |= 0x4000;
    if (d.BTN_CIRCLE)   m |= 0x2000;
    if (d.BTN_SQUARE)   m |= 0x8000;
    if (d.BTN_TRIANGLE) m |= 0x1000;
    if (d.BTN_START)    m |= 0x0008;
    if (d.BTN_SELECT)   m |= 0x0001;
    if (d.BTN_L1)       m |= 0x0400;
    if (d.BTN_R1)       m |= 0x0800;
    if (d.BTN_L2)       m |= 0x0100;
    if (d.BTN_R2)       m |= 0x0200;
    if (d.BTN_L3)       m |= 0x0002;
    if (d.BTN_R3)       m |= 0x0004;
    { static int prev; int both = (m & 6) == 6; if (both && !prev) shot_req = 1; prev = both; }
    last[port] = m;
    return m;
}
