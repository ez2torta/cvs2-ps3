/* Nucleos del microbenchmark wasm2c. El mismo C se compila (a) nativo con ppu-gcc y (b) a wasm32 con clang -> wasm2c ->
 * ppu-gcc. Codigo REAL del juego/puerto: nlArcTan2/nlSin/nlCos (port/nl/nl_math.c) y el descompresor LZ de los sprites
 * (port/nl/nl_lz.c, unpack()). Sinteticos, con la forma del trabajo del juego: transformacion de vertices y recorrido de
 * una lista de estructuras con punteros. Sin libc: los datos se generan dentro (sin endianness en el arnes). */
#include "types.h"
#include "nl_math.c"   /* verbatim: -I del repo del juego */

#ifdef __wasm__
#define EXPORT __attribute__((visibility("default")))
#else
#define EXPORT
#endif

/* ---- LZ: la funcion del puerto, verbatim ---- */
#include "unpack.inc"

static uint8_t lz_src[16384], lz_out[4096 + 32];
static uint32_t lz_packed_len;
static uint32_t rng_s = 0x12345678u;
static uint32_t rng(void) { rng_s ^= rng_s << 13; rng_s ^= rng_s >> 17; rng_s ^= rng_s << 5; return rng_s; }

/* ---- vertices ---- */
#define NV 1024
static float vin[NV * 4], vout[NV * 4], mat[16];

/* ---- lista de trabajo con punteros ---- */
typedef struct Node {
    struct Node *next;
    int x, y, vx, vy;
    unsigned short state, timer;
    unsigned int pad[2];
} Node;
#define NN 512
static Node nodes[NN];
static Node *head;

EXPORT void k_setup(void)
{
    uint32_t i, written = 0, o = 0;
    /* flujo LZ valido: banderas de 8 elementos, literal o (copia atras n>=2, back>=1) */
    while (written < 4096) {
        uint32_t flagpos = o++, flag = 0;
        for (i = 0; i < 8 && written < 4096; i++) {
            if (written > 16 && (rng() & 3)) {          /* copia */
                uint32_t back = 1 + (rng() % 16), n = 2 + (rng() % 14);
                if (back > written) back = written;
                lz_src[o++] = (uint8_t)(((back - 1) << 4) | (n - 2));
                written += n;
                flag |= 0x80u >> i;
            } else {
                lz_src[o++] = (uint8_t)rng();
                written++;
            }
        }
        lz_src[flagpos] = (uint8_t)flag;
    }
    lz_packed_len = o;
    for (i = 0; i < NV * 4; i++) vin[i] = (float)((int)(rng() % 20001) - 10000) * 0.01f;
    for (i = 0; i < 16; i++) mat[i] = (float)((int)(rng() % 2001) - 1000) * 0.001f;
    /* lista barajada: recorrido con saltos como una lista de trabajo real */
    {
        uint32_t perm[NN];
        for (i = 0; i < NN; i++) perm[i] = i;
        for (i = NN - 1; i > 0; i--) { uint32_t j = rng() % (i + 1), t = perm[i]; perm[i] = perm[j]; perm[j] = t; }
        for (i = 0; i < NN; i++) {
            Node *n = &nodes[perm[i]];
            n->next = (i + 1 < NN) ? &nodes[perm[i + 1]] : (Node *)0;
            n->x = (int)(rng() % 640); n->y = (int)(rng() % 480);
            n->vx = (int)(rng() % 9) - 4; n->vy = (int)(rng() % 9) - 4;
            n->state = (unsigned short)(rng() & 3); n->timer = 0;
        }
        head = &nodes[perm[0]];
    }
}

EXPORT uint32_t k_lz(uint32_t reps)
{
    uint32_t sum = 0, packed, written;
    while (reps--) {
        unpack(lz_src, 4096, lz_out, &packed, &written);
        sum = sum * 31u + lz_out[(reps * 13u) & 4095u] + written + packed;
    }
    for (packed = 0; packed < 4096; packed += 7) sum = sum * 33u + lz_out[packed];
    return sum;
}

EXPORT uint32_t k_trig(uint32_t reps)
{
    uint32_t sum = 0, i = 0;
    while (reps--) {
        float x = (float)((int)(i * 37u % 2001u) - 1000) * 0.01f + 0.003f;
        float y = (float)((int)(i * 91u % 2001u) - 1000) * 0.01f - 0.002f;
        int a = nlArcTan2(y, x);
        float s = nlSin(a), c = nlCos(a + (int)i);
        union { float f; uint32_t u; } v;
        v.f = s * 100.0f + c;
        sum = sum * 31u + (uint32_t)a + v.u;
        i++;
    }
    return sum;
}

EXPORT uint32_t k_xform(uint32_t reps)
{
    uint32_t sum = 0, i;
    while (reps--) {
        for (i = 0; i < NV; i++) {
            const float *p = &vin[i * 4];
            float *q = &vout[i * 4];
            q[0] = mat[0] * p[0] + mat[4] * p[1] + mat[8]  * p[2] + mat[12] * p[3];
            q[1] = mat[1] * p[0] + mat[5] * p[1] + mat[9]  * p[2] + mat[13] * p[3];
            q[2] = mat[2] * p[0] + mat[6] * p[1] + mat[10] * p[2] + mat[14] * p[3];
            q[3] = mat[3] * p[0] + mat[7] * p[1] + mat[11] * p[2] + mat[15] * p[3];
        }
        sum += (uint32_t)(int)(vout[(reps * 4u) & (NV * 4 - 1)] * 16.0f);
    }
    for (i = 0; i < NV * 4; i += 5) { union { float f; uint32_t u; } v; v.f = vout[i]; sum = sum * 33u + v.u; }
    return sum;
}

EXPORT uint32_t k_walk(uint32_t reps)
{
    uint32_t sum = 0;
    while (reps--) {
        Node *n;
        for (n = head; n; n = n->next) {
            n->x += n->vx; n->y += n->vy;
            if (n->x < 0 || n->x > 640) n->vx = -n->vx;
            if (n->y < 0 || n->y > 480) n->vy = -n->vy;
            n->timer++;
            switch (n->state) {
            case 0: if (n->timer > 60) { n->state = 1; n->timer = 0; } break;
            case 1: n->vx += (n->timer & 1) ? 1 : -1; if (n->timer > 30) n->state = 2; break;
            case 2: n->vy = -n->vy; n->state = 3; break;
            default: n->timer = 0; n->state = 0; break;
            }
            sum += (uint32_t)n->x + (uint32_t)n->y * 3u + n->state;
        }
    }
    return sum;
}
