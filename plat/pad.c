/* HLE de pad (libpad) con guion de entrada (equivalente a upstream/src/pad.c).
 *
 * El guion es el formato de upstream/notes/input_*.txt:
 *   @ 180:L 225:X 700:S 800:S ...
 * Cada evento es frame:teclas[:hold[:periodo[:hasta]]].  Se carga desde
 * CVS2_INPUT (x86) o desde un fichero del dispositivo (PS3, pendiente).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime.h"
#include "plat.h"
#include "pad.h"

extern uint64_t plat_frames;

#define MAXEV 1024

static struct { int frame, hold, period, until, port; uint16_t keys; } ev[MAXEV];
static int nev;

static uint16_t key_of(char c)
{
    switch (c) {
    case 'L': return 0x0080;       /* LEFT  */
    case 'R': return 0x0020;       /* RIGHT */
    case 'U': return 0x0010;       /* UP    */
    case 'D': return 0x0040;       /* DOWN  */
    case 'X': return 0x4000;       /* CROSS */
    case 'O': return 0x2000;       /* CIRCLE*/
    case 'S': return 0x0008;       /* START */
    case 'T': return 0x1000;       /* TRIANGLE */
    case 'Q': return 0x8000;       /* SQUARE */
    case 'l': return 0x0400;       /* L1 */
    case 'r': return 0x0800;       /* R1 */
    case 'E': return 0x0001;       /* SELECT */
    }
    return 0;
}

/* Guion por defecto (el de upstream/notes/input_to_match.txt): sin el, el juego
 * se queda en el menu y no llega a lanzar VU1. */
static const char default_script[] =
    "@ 180:L 225:X 700:S 800:S 900:X 1000:X 1100:X 1200:X 1300:X 1400:X 1500:X "
    "1600:X 1700:X 1800:X 1900:X 2000:X 2100:X 2200:X 2300:X";

void pad_load(const char *path)
{
    char b[16384];
    int len = 0;
    if (path && *path) {
        FILE *f = fopen(path, "rb");     /* directo: plat_file_open reubica las rutas bajo upstream/fs */
        if (f) {
            size_t n;
            while (len < (int)sizeof b - 1 && (n = fread(b + len, 1, sizeof b - 1 - (size_t)len, f)) > 0) len += (int)n;
            fclose(f);
        } else {
            plat_log("pad: no puedo abrir %s, uso el guion por defecto\n", path);
        }
    }
    if (len <= 0) { strcpy(b, default_script); len = (int)strlen(b); }
    b[len] = 0;
    nev = 0;
    char *q = b;
    if (*q == '@') q++;
    while (*q && nev < MAXEV) {
        while (*q == ' ' || *q == '\n' || *q == '\r' || *q == '\t') q++;
        if (!*q) break;
        ev[nev].frame = atoi(q);
        while (*q && *q != ':' && *q > ' ') q++;
        ev[nev].hold = 4;
        ev[nev].period = 0;
        ev[nev].until = 0;
        ev[nev].port = 0;
        ev[nev].keys = 0;
        if (*q == ':') {
            for (q++; *q > ' ' && *q != ':'; q++) {
                if (*q == '2') ev[nev].port = 1;
                ev[nev].keys |= key_of(*q);
            }
            if (*q == ':') {
                int h = 4, pe = 0, un = 0;
                sscanf(q + 1, "%d:%d:%d", &h, &pe, &un);
                ev[nev].hold = h > 0 ? h : 1;
                ev[nev].period = pe;
                ev[nev].until = un;
                while (*q > ' ') q++;
            }
        }
        nev++;
    }
    plat_log("pad: %d eventos de %s (len=%d)\n", nev, path, len);
}

extern uint32_t sdl_pad_keys(int port) __attribute__((weak));
static uint32_t keys_now(int port)
{
    uint32_t k = 0;
    if (sdl_pad_keys) k |= sdl_pad_keys(port);
    int fr = (int)plat_frames;
    for (int i = 0; i < nev; i++) {
        if (ev[i].port != port || fr < ev[i].frame) continue;
        int d = fr - ev[i].frame;
        if (ev[i].period > 0) {
            if (ev[i].until && fr >= ev[i].until) continue;
            d %= ev[i].period;
        }
        if (d < ev[i].hold) k |= ev[i].keys;
    }
    return k;
}

int pad_hle(const char *name)
{
    if (!strcmp(name, "scePadGetState")) { r[2] = 6; return 1; }
    if (!strcmp(name, "scePadInfoMode")) { r[2] = (r[6] == 1) ? 4 : 0; return 1; }
    if (!strcmp(name, "scePadRead")) {
        int port = (int)r[4];
        uint32_t buf = (uint32_t)r[6];
        uint32_t k = keys_now(port);
        static unsigned long nread;
        if (getenv("CVS2_PAD_DEBUG") && (k || nread < 8))
            fprintf(stderr, "[pad] #%lu frame=%llu port=%d keys=%04x buf=%08x\n",
                    nread, (unsigned long long)plat_frames, port, k, buf);
        nread++;
        if (getenv("CVS2_PAD_DEBUG") && nread == 2000) fprintf(stderr, "[pad] 2000 lecturas\n");
        uint16_t b = (uint16_t)~k;
        uint8_t *p = M + buf;
        memset(p, 0, 32);
        p[0] = 0;
        p[1] = 0x41;
        p[2] = (uint8_t)(b & 0xff);
        p[3] = (uint8_t)(b >> 8);
        p[4] = p[5] = p[6] = p[7] = 0x80;
        { static uint32_t lastk = 0xffffffffu;   /* diag: lo escrito, releido del guest */
          if (nread < 6 || k != lastk) {
              if (nread < 400 || k)
                  plat_log("pad: read #%lu frame=%llu port=%d keys=%04x buf=%08x b=%04x escrito=%02x %02x %02x %02x readback=%08x %08x",
                           nread, (unsigned long long)plat_frames, port, k, buf, b,
                           p[0], p[1], p[2], p[3], rd32(buf), rd32(buf + 4));
              lastk = k;
          } }
        r[2] = 32;
        return 1;
    }
    if (!strcmp(name, "scePadGetPortMax")) { r[2] = 2; return 1; }      /* dos puertos (jugador 2) */
    if (!strcmp(name, "scePadGetSlotMax")) { r[2] = 1; return 1; }
    if (!strcmp(name, "scePadGetModVersion")) { r[2] = 0x0200; return 1; }
    if (!strcmp(name, "scePadInit") || !strcmp(name, "scePadPortOpen") ||
        !strcmp(name, "scePadSetMainMode") || !strcmp(name, "scePadSetActAlign") ||
        !strcmp(name, "scePadEnterPressMode")) { r[2] = 1; return 1; }
    if (!strncmp(name, "scePad", 6) || !strncmp(name, "sceCtrl", 7)) { r[2] = 0; return 1; }
    return 0;
}
