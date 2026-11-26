/* HLE de libgraph (sceGs*).  El SDK rellena estructuras en memoria del guest
 * (sceGsDBuff, sceGsDrawEnv1, sceGsLoadImage) y las envia por DMA al GIF.  Aqui se
 * rellenan con la misma disposicion y se envian al GS por software, de modo que
 * el juego, que a veces las retoca o las manda el mismo, vea lo esperado.
 *
 * Disposicion (pares dato/direccion de 16 bytes, PACKED A+D):
 *   sceGsLoadImage (96 B): giftag0, BITBLTBUF, TRXPOS, TRXREG, TRXDIR, giftag1
 *   sceGsDrawEnv1 (128 B): FRAME_1, ZBUF_1, XYOFFSET_1, SCISSOR_1, PRMODECONT, COLCLAMP, DTHE, TEST_1
 *   sceGsClear    (96 B):  TEST_1(a), PRIM, RGBAQ, XYZ2(a), XYZ2(b), TEST_1(b)
 *   sceGsDBuff (560 B): disp[2] (2x40 B), giftag0, draw01, clear0, giftag1, draw11, clear1
 */
#include <stdint.h>
#include <string.h>
#include "runtime.h"
#include "gs_soft.h"
#include "plat.h"

#define DB_GIFTAG0 80u
#define DB_DRAW01  96u
#define DB_CLEAR0  224u
#define DB_GIFTAG1 320u
#define DB_DRAW11  336u
#define DB_CLEAR1  464u

static void put_pair(uint32_t a, uint64_t d, uint32_t reg) { wr64(a, d); wr64(a + 8, reg); }

static void put_tag(uint32_t a, uint32_t nloop, int eop, int flg, int nreg, uint64_t regs)
{
    wr64(a, (uint64_t)nloop | (uint64_t)(eop ? 1 : 0) << 15 | (uint64_t)flg << 58 | (uint64_t)nreg << 60);
    wr64(a + 8, regs);
}

static uint32_t fb_pages(int psm, int w, int h)
{
    int pw = (w + 63) / 64, ph = (psm == 2 || psm == 10 || psm == 0x32 || psm == 0x3a) ? (h + 63) / 64 : (h + 31) / 32;
    return (uint32_t)(pw * ph);
}

static void fill_draw(uint32_t a, int psm, int w, int h, int ztest, int zpsm, uint32_t fbp, uint32_t zbp)
{
    uint64_t ofx = (uint64_t)((2048 - w / 2) << 4), ofy = (uint64_t)((2048 - h / 2) << 4);
    put_pair(a + 0,   (uint64_t)fbp | (uint64_t)((w + 63) / 64) << 16 | (uint64_t)psm << 24, 0x4c);
    put_pair(a + 16,  (uint64_t)zbp | (uint64_t)(zpsm & 15) << 24, 0x4e);
    put_pair(a + 32,  ofx | ofy << 32, 0x18);
    put_pair(a + 48,  (uint64_t)(w - 1) << 16 | (uint64_t)(h - 1) << 48, 0x40);
    put_pair(a + 64,  1, 0x1a);
    put_pair(a + 80,  1, 0x46);
    put_pair(a + 96,  0, 0x45);
    put_pair(a + 112, 0x10000ull | (uint64_t)(ztest & 3) << 17, 0x47);
}

static void fill_clear(uint32_t a, int w, int h, int ztest)
{
    uint64_t ofx = (uint64_t)((2048 - w / 2) << 4), ofy = (uint64_t)((2048 - h / 2) << 4);
    (void)ztest;
    put_pair(a + 0,  0x30000ull, 0x47);                    /* ZTE, ZTST=ALWAYS */
    put_pair(a + 16, 6, 0x00);                             /* PRIM = SPRITE */
    put_pair(a + 32, 0, 0x01);                             /* RGBAQ = negro */
    put_pair(a + 48, ofx | ofy << 32, 0x05);               /* XYZ2a */
    put_pair(a + 64, (ofx + (uint64_t)w * 16) | (ofy + (uint64_t)h * 16) << 32, 0x05);
    put_pair(a + 80, 0x10000ull | 2ull << 17, 0x47);       /* ZTE, ZTST=GEQUAL */
}

void dma_gif3(const uint32_t *w, int nwords);
/* envia `nqw` quadwords del guest al GS (PATH3) */
static void send_qw(uint32_t a, int nqw)
{
    uint32_t w[1024];
    while (nqw > 0) {
        int c = nqw > 256 ? 256 : nqw;
        for (int i = 0; i < c * 4; i++) w[i] = rd32(a + (uint32_t)i * 4u);
        dma_gif3(w, c * 4);
        a += (uint32_t)c * 16u; nqw -= c;
    }
}

static int dbuff_clear_flag;

int gs_hle_call(const char *name)
{
    uint32_t a0 = (uint32_t)r[4], a1 = (uint32_t)r[5], a2 = (uint32_t)r[6], a3 = (uint32_t)r[7];
    if (strncmp(name, "sceGs", 5) != 0) return 0;

    if (!strcmp(name, "sceGsSetDefDBuffDc")) {
        int psm = (int)(int16_t)a1, w = (int16_t)a2, h = (int16_t)a3;
        int ztest = (int16_t)r[8], zpsm = (int16_t)r[9], clear = (int16_t)r[10];
        uint32_t pg = fb_pages(psm, w, h), zbp = pg * 2;
        memset(mem_ptr(a0, 560), 0, 560);
        /* disp[]: DISPFB2 y DISPLAY basicos */
        for (int k = 0; k < 2; k++) {
            uint32_t d = a0 + (uint32_t)k * 40u;
            wr64(d + 0, 1);                                                   /* PMODE */
            wr64(d + 16, (uint64_t)(k ? 0 : pg) | (uint64_t)((w + 63) / 64) << 9 | (uint64_t)psm << 15);
            wr64(d + 24, 0x1ull << 23 | 0x27full << 32 | 0xdfull << 44 | 0x9ffull << 0); /* DISPLAY aprox. */
        }
        dbuff_clear_flag = clear;
        put_tag(a0 + DB_GIFTAG0, clear ? 14 : 8, 1, 0, 1, 0xe);
        fill_draw(a0 + DB_DRAW01, psm, w, h, ztest, zpsm, 0, zbp);
        fill_clear(a0 + DB_CLEAR0, w, h, ztest);
        put_tag(a0 + DB_GIFTAG1, clear ? 14 : 8, 1, 0, 1, 0xe);
        fill_draw(a0 + DB_DRAW11, psm, w, h, ztest, zpsm, pg, zbp);
        fill_clear(a0 + DB_CLEAR1, w, h, ztest);
        /* el SDK no envia nada aqui; se aplica el entorno 0 para que haya destino de dibujo */
        send_qw(a0 + DB_GIFTAG0, 9);
        return 1;
    }
    if (!strcmp(name, "sceGsSwapDBuffDc")) {
        uint32_t tag = a0 + (a1 & 1 ? DB_GIFTAG1 : DB_GIFTAG0);
        send_qw(tag, 1 + (int)(rd32(tag) & 0x7fff));
        return 1;
    }
    if (!strcmp(name, "sceGsPutDrawEnv")) {            /* a0 -> giftag del entorno */
        send_qw(a0, 1 + (int)(rd32(a0) & 0x7fff));
        return 1;
    }
    if (!strcmp(name, "sceGsSetDefDrawEnv") || !strcmp(name, "sceGsSetDefDrawEnv2")) {
        int psm = (int16_t)a1, w = (int16_t)a2, h = (int16_t)a3, ztest = (int16_t)r[8], zpsm = (int16_t)r[9];
        uint32_t zbp = fb_pages(psm, w, h);
        fill_draw(a0, psm, w, h, ztest, zpsm, 0, zbp);
        if (name[strlen(name) - 1] == '2') {            /* contexto 2: direcciones +1 */
            static const uint8_t ra[8] = { 0x4d, 0x4f, 0x19, 0x41, 0x1b, 0x46, 0x45, 0x48 };
            for (int i = 0; i < 8; i++) wr64(a0 + (uint32_t)i * 16u + 8u, ra[i]);
        }
        return 1;
    }
    if (!strcmp(name, "sceGsSetHalfOffset") || !strcmp(name, "sceGsSetHalfOffset2")) {
        /* (env, centerx, centery, halfoff): XYOFFSET = (2048-center)<<4; env base = draw env, par XYOFFSET en +32 */
        static int n;
        uint64_t ofx = (uint64_t)((2048 - (int16_t)a1) << 4), ofy = (uint64_t)((2048 - (int16_t)a2) << 4);
        if (n++ < 6) plat_log("sceGsSetHalfOffset env=%08x cx=%d cy=%d half=%d\n", a0, (int16_t)a1, (int16_t)a2, (int16_t)a3);
        wr64(a0 + 32, ofx | ofy << 32);
        return 1;
    }
    if (!strcmp(name, "sceGsSetDefLoadImage")) {
        uint32_t tbp = a1 & 0x3fff, tbw = a2 & 63, psm = a3 & 63;
        uint32_t x = (uint32_t)r[8] & 0x7ff, y = (uint32_t)r[9] & 0x7ff, w = (uint32_t)r[10] & 0xfff, h = (uint32_t)r[11] & 0xfff;
        int bpp = psm == 0 ? 32 : psm == 1 ? 24 : (psm == 2 || psm == 10) ? 16 : (psm == 0x13 || psm == 0x1b) ? 8 : 4;
        uint32_t qwc = (w * h * (uint32_t)bpp + 127) / 128;
        put_tag(a0, 4, 0, 0, 1, 0xe);
        put_pair(a0 + 16, (uint64_t)tbp << 32 | (uint64_t)tbw << 48 | (uint64_t)psm << 56, 0x50);
        put_pair(a0 + 32, (uint64_t)x << 32 | (uint64_t)y << 48, 0x51);
        put_pair(a0 + 48, (uint64_t)w | (uint64_t)h << 32, 0x52);
        put_pair(a0 + 64, 0, 0x53);
        wr64(a0 + 80, (uint64_t)qwc | 1ull << 15 | 2ull << 58);
        wr64(a0 + 88, 0);
        return 1;
    }
    if (!strcmp(name, "sceGsExecLoadImage")) {         /* a0 = lp, a1 = datos */
        uint32_t w = rd32(a0 + 48) & 0xfff, h = rd32(a0 + 52) & 0xfff, psm = (rd32(a0 + 20) >> 24) & 63;
        int bpp = psm == 0 ? 32 : psm == 1 ? 24 : (psm == 2 || psm == 10) ? 16 : (psm == 0x13 || psm == 0x1b) ? 8 : 4;
        uint32_t total = (w * h * (uint32_t)bpp + 127) / 128, src = a1;
        send_qw(a0, 5);                                /* giftag0 + BITBLTBUF/TRXPOS/TRXREG/TRXDIR */
        while (total) {                                /* NLOOP es de 15 bits: se parte en trozos */
            uint32_t c = total > 0x7fff ? 0x7fff : total, t[4] = { c | 1u << 15, 2u << 26, 0, 0 };
            dma_gif3(t, 4);
            send_qw(src, (int)c);
            src += c * 16u; total -= c;
        }
        return 1;
    }
    return 0;                                          /* el resto sigue siendo no-op */
}

