/* Audio: mezclador, musica ADX en streaming y voces VAG.
 *
 * Portado de upstream/src/snd.c (backend PSP).  Tres hilos de trabajo:
 *   - mezclador: cada BLOCK muestras a 48 kHz suma la musica (anillo), las voces VAG y entrega el bloque a la salida
 *     (PS3: cellAudio por cola de eventos; PC: fichero WAV si CVS2_WAV=ruta).  Su ritmo es el reloj de audio.
 *   - stream: decodifica ADX del fichero (handle propio) y llena el anillo de musica.
 *   - el juego (hilo principal) solo encola ordenes (snd_key_on...) y pide musica; todo con colas sin cerrojos,
 *     con barreras de memoria (la PPU reordena).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

#include "snd.h"

#ifdef __PPU__
#include <unistd.h>
#include <sys/thread.h>
#include <sys/systime.h>
#include <sys/event_queue.h>
#include <audio/audio.h>
#define MB() __asm__ volatile("lwsync" ::: "memory")
typedef sys_ppu_thread_t snd_thr_t;
static int thr_create(snd_thr_t *t, void (*fn)(void *), const char *name, int prio)
{
    return sysThreadCreate(t, fn, NULL, prio, 0x10000, 0, (char *)name);
}
static void thr_exit(void) { sysThreadExit(0); }
static void sleep_us(unsigned us) { usleep(us); }
static uint64_t now_us(void) { return sysGetSystemTime(); }
#else
#include <pthread.h>
#include <unistd.h>
#include <time.h>
#define MB() __sync_synchronize()
typedef pthread_t snd_thr_t;
static void *thr_tramp(void *a) { void (*fn)(void *) = (void (*)(void *))a; fn(NULL); return NULL; }
static int thr_create(snd_thr_t *t, void (*fn)(void *), const char *name, int prio)
{
    (void)name; (void)prio;
    return pthread_create(t, NULL, thr_tramp, (void *)fn);
}
static void thr_exit(void) {}
static void sleep_us(unsigned us) { usleep(us); }
static uint64_t now_us(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return (uint64_t)ts.tv_sec * 1000000ull + (uint64_t)ts.tv_nsec / 1000; }
#endif

#define RATE   48000
#define BLOCK  1024
typedef int16_t s16_;
typedef uint32_t u32_;

int snd_on;
static volatile int quit_req, quit_ack;
static u32_ frames_out;
static u32_ us_mix_tot, us_stream_tot;
static u32_ st_clip, st_peak, st_under, st_hwfail;

#define RING 16384
static s16_ ring[RING * 2];
static volatile u32_ ring_w, ring_r;
static volatile int ring_flush;
static volatile int mus_vol = 4096;
static volatile int mus_pause, mus_mono;
static volatile int mus_stat;
static struct { volatile int seq; int cmd; plat_file *f; u32_ base, size; int id; } mreq;

/* ---------------------------------------------------------------- ADX --- */
#define INB (36 * 256)
static struct {
    int playing, eos;
    plat_file *f; u32_ base, size;
    u32_ data_off, pos_bytes;
    int ch, bsize, rate;
    u32_ total, done;
    int loop; u32_ loop_start, loop_end;
    int c1, c2, h1[2], h2[2];
    unsigned char in[INB]; int in_n, in_p;
} ax;

static u32_ be32(const unsigned char *p) { return (u32_)p[0] << 24 | (u32_)p[1] << 16 | (u32_)p[2] << 8 | p[3]; }

static int rd_at(u32_ off, void *buf, int n)
{
    long sk = plat_file_seek(ax.f, (long)(ax.base + off), 0);
    int rr;
    if (sk < 0) { static int d; if (d++ < 4) plat_log("snd: seek fallo (%ld) base %u off %u\n", sk, ax.base, off); return -1; }
    rr = plat_file_read(ax.f, buf, n);
    if (rr < 0) { static int d; if (d++ < 4) plat_log("snd: lectura fallo (%d) en pos %ld n %d\n", rr, sk, n); }
    return rr;
}

static int adx_open(void)
{
    unsigned char h[64];
    {
        int n = rd_at(0, h, 64);
        if (n != 64 || h[0] != 0x80 || h[1] != 0) {
            plat_log("snd: no es ADX en %x: lectura=%d bytes %02x %02x %02x %02x %02x %02x %02x %02x f=%p\n", ax.base, n,
                     h[0], h[1], h[2], h[3], h[4], h[5], h[6], h[7], (void *)ax.f);
            return 0;
        }
    }
    {
        int coff = h[2] << 8 | h[3], enc = h[4], hp = h[16] << 8 | h[17], ver = h[18], lo;
        double z, a, b, c;
        ax.bsize = h[5]; ax.ch = h[7]; ax.rate = (int)be32(h + 8); ax.total = be32(h + 12);
        if (enc != 3 || h[6] != 4 || ax.bsize != 18 || ax.ch < 1 || ax.ch > 2) {
            plat_log("snd: ADX no soportado enc %d bits %d bs %d ch %d\n", enc, h[6], ax.bsize, ax.ch); return 0;
        }
        ax.data_off = (u32_)(coff + 4); ax.loop = 0; ax.loop_start = 0; ax.loop_end = ax.total;
        lo = ver == 4 ? 0x24 : 0x18;
        if (coff + 4 >= lo + 20 + 6 && be32(h + lo) == 1) {
            ax.loop = 1; ax.loop_start = be32(h + lo + 4); ax.loop_end = be32(h + lo + 12) + 1;
            if (ax.loop_end > ax.total) ax.loop_end = ax.total;
            if (ax.loop_start >= ax.loop_end) ax.loop = 0;
        }
        /* coeficientes del filtro de prediccion a partir de la frecuencia de corte (formula de CRI) */
        z = cos(2.0 * 3.14159265358979 * hp / ax.rate); a = 1.41421356237 - z; b = 1.41421356237 - 1.0;
        c = (a - sqrt((a + b) * (a - b))) / b;
        ax.c1 = (int)(c * 8192.0); ax.c2 = (int)(c * c * -4096.0);
    }
    ax.h1[0] = ax.h1[1] = ax.h2[0] = ax.h2[1] = 0; ax.done = 0; ax.pos_bytes = 0; ax.in_n = ax.in_p = 0; ax.eos = 0;
    return 1;
}

static void adx_seek_sample(u32_ s)
{
    ax.pos_bytes = (s / 32) * (u32_)ax.bsize * (u32_)ax.ch; ax.done = s & ~31u; ax.in_n = ax.in_p = 0;
}

static int adx_fill(void)
{
    u32_ avail = ax.size - ax.data_off, n;
    int rr;
    if (ax.pos_bytes >= avail) return 0;
    n = avail - ax.pos_bytes; if (n > INB) n = INB;
    rr = rd_at(ax.data_off + ax.pos_bytes, ax.in, (int)n);
    if (rr <= 0) return 0;
    ax.pos_bytes += (u32_)rr; ax.in_n = rr; ax.in_p = 0;
    return rr;
}

static inline void adx_frame(const unsigned char *p, s16_ *out, int c)
{
    int scale = ((p[0] << 8 | p[1]) & 0x1fff) + 1, h1 = ax.h1[c], h2 = ax.h2[c], c1 = ax.c1, c2 = ax.c2, i;
    for (i = 0; i < 16; i++) {
        int b = p[2 + i], n = b >> 4, s;
        if (n & 8) n -= 16;
        s = n * scale + ((c1 * h1 + c2 * h2) >> 12); if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
        out[0] = (s16_)s; h2 = h1; h1 = s;
        n = b & 15; if (n & 8) n -= 16;
        s = n * scale + ((c1 * h1 + c2 * h2) >> 12); if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
        out[2] = (s16_)s; h2 = h1; h1 = s; out += 4;
    }
    ax.h1[c] = h1; ax.h2[c] = h2;
}

/* decodifica un grupo de 32 muestras al anillo */
static int adx_step(void)
{
    int need, n, i;
    const unsigned char *p;
    s16_ tmp[64];
    u32_ w;
    if (ax.done >= ax.loop_end) {
        if (!ax.loop) { ax.eos = 1; return 0; }
        adx_seek_sample(ax.loop_start);
    }
    need = ax.bsize * ax.ch;
    if (ax.in_n - ax.in_p < need && !adx_fill()) { ax.eos = 1; return 0; }
    p = ax.in + ax.in_p; ax.in_p += need;
    if (p[0] & 0x80) {                          /* marca de fin de datos */
        if (ax.loop) { adx_seek_sample(ax.loop_start); return 1; }
        ax.eos = 1; return 0;
    }
    adx_frame(p, tmp, 0);
    if (ax.ch == 2) adx_frame(p + ax.bsize, tmp + 1, 1);
    else for (i = 0; i < 32; i++) tmp[i * 2 + 1] = tmp[i * 2];
    n = 32;
    if (ax.done + (u32_)n > ax.loop_end) n = (int)(ax.loop_end - ax.done);
    w = ring_w;
    for (i = 0; i < n; i++) { ring[(w & (RING - 1)) * 2] = tmp[i * 2]; ring[(w & (RING - 1)) * 2 + 1] = tmp[i * 2 + 1]; w++; }
    MB();
    ring_w = w; ax.done += 32;
    return 1;
}

static void ring_drop(void)
{
    int i;
    ring_flush = 1;
    for (i = 0; i < 100 && ring_flush; i++) sleep_us(2000);
}

static void stream_thread(void *arg)
{
    int seq = 0;
    (void)arg;
    while (!quit_req) {
        uint64_t t0;
        int did = 0;
        if (mreq.seq != seq) {
            int cmd, s0; plat_file *nf; u32_ nb, ns;
            /* copia coherente de la peticion: si cambia mientras se lee (Stop seguido de StartAfs) se repite */
            do { s0 = mreq.seq; MB(); cmd = mreq.cmd; nf = mreq.f; nb = mreq.base; ns = mreq.size; MB(); } while (s0 != mreq.seq);
            seq = s0;
            if (nf && nf == ax.f) continue;      /* ya adoptado en una pasada anterior */
            ax.playing = 0; mus_stat = 0; ring_drop();
            if (ax.f) { plat_file_close(ax.f); ax.f = 0; }
            if (cmd == 1) { ax.f = nf; ax.base = nb; ax.size = ns; ax.playing = adx_open(); mus_stat = ax.playing ? 3 : 0; }
            else if (nf) { plat_file_close(nf); }
        }
        t0 = now_us();
        if (ax.playing && !ax.eos) while (RING - (ring_w - ring_r) >= 64 && adx_step()) did = 1;
        if (ax.playing && ax.eos && ring_w == ring_r) { ax.playing = 0; mus_stat = 5; }
        if (did) us_stream_tot += (u32_)(now_us() - t0);
        sleep_us(8000);
    }
    thr_exit();
}

/* -------------------------------------------------------------- voces --- */
typedef struct {
    int on; const unsigned char *p, *end, *loop;
    int h1, h2, idx, flags; s16_ dec[28];
    int prev, cur; u32_ frac, step;
    int vl, vr;                                    /* Q14 */
    int env, env_d;
} voice_t;
static voice_t voice[SND_VOICES];
volatile unsigned char snd_voice_busy[SND_VOICES];
typedef struct { unsigned char op, v; short pad; const unsigned char *data; int a, b, c; } vcmd_t;
#define VQ 128
static vcmd_t vq[VQ]; static volatile u32_ vq_w, vq_r;
static u32_ st_keyon, st_vq_full;

static void vpush(int op, int v, const unsigned char *d, int a, int b, int c)
{
    vcmd_t *q;
    if (!snd_on) return;
    if (vq_w - vq_r >= VQ) { st_vq_full++; return; }
    q = &vq[vq_w & (VQ - 1)]; q->op = (unsigned char)op; q->v = (unsigned char)v; q->data = d; q->a = a; q->b = b; q->c = c;
    MB();
    vq_w++;
}
void snd_key_on(int v, const unsigned char *vag, int nbytes, int step, int vl, int vr)
{
    if ((unsigned)v >= SND_VOICES || nbytes < 32) return;
    snd_voice_busy[v] = 1; vpush(1, v, vag, nbytes, step, (vl & 0xffff) | vr << 16);
}
void snd_key_off(int v, int release_ms) { if ((unsigned)v < SND_VOICES) vpush(2, v, 0, release_ms, 0, 0); }
void snd_voice_vol(int v, int vl, int vr) { if ((unsigned)v < SND_VOICES) vpush(3, v, 0, vl, vr, 0); }
void snd_voice_pitch(int v, int step) { if ((unsigned)v < SND_VOICES) vpush(4, v, 0, step, 0, 0); }

static const short vagf[5][2] = { {0, 0}, {60, 0}, {115, -52}, {98, -55}, {122, -60} };
static int vag_block(voice_t *v)                 /* decodifica el bloque VAG (28 muestras) de una voz */
{
    const unsigned char *p;
    int shift, f, f0, f1, h1, h2, i;
    if (v->flags & 1) {
        if ((v->flags & 2) && v->loop) v->p = v->loop; else return 0;
    }
    if (v->p + 16 > v->end) return 0;
    p = v->p; v->p += 16;
    shift = p[0] & 15; f = p[0] >> 4; if (f > 4) f = 0; if (shift > 12) shift = 9;
    v->flags = p[1]; if (p[1] & 4) v->loop = p;
    f0 = vagf[f][0]; f1 = vagf[f][1]; h1 = v->h1; h2 = v->h2;
    for (i = 0; i < 28; i++) {
        int n = (p[2 + (i >> 1)] >> ((i & 1) * 4)) & 15, s;
        n = (short)(n << 12) >> shift;
        s = n + ((h1 * f0 + h2 * f1 + 32) >> 6); if (s > 32767) s = 32767; else if (s < -32768) s = -32768;
        v->dec[i] = (s16_)s; h2 = h1; h1 = s;
    }
    v->h1 = h1; v->h2 = h2; v->idx = 0;
    return 1;
}

static void voice_mix(voice_t *v, int *acc, int n)
{
    int vl = v->vl, vr = v->vr, env = v->env, env_d = v->env_d, prev = v->prev, cur = v->cur, idx = v->idx, i;
    u32_ frac = v->frac, step = v->step;
    for (i = 0; i < n; i++) {
        int s;
        frac += step;
        while (frac >= 0x1000) {
            frac -= 0x1000;
            if (idx >= 28) { if (!vag_block(v)) { v->on = 0; goto out; } idx = 0; }
            prev = cur; cur = v->dec[idx++];
        }
        s = prev + (((cur - prev) * (int)frac) >> 12);
        if (env_d) { env += env_d; if (env <= 0) { v->on = 0; goto out; } }
        if (env != 0x8000) s = (s * env) >> 15;
        acc[0] += (s * vl) >> 14; acc[1] += (s * vr) >> 14; acc += 2;
    }
    v->frac = frac;
out:
    v->prev = prev; v->cur = cur; v->idx = idx; v->env = env;
}

static void voice_cmds(void)
{
    while (vq_r != vq_w) {
        vcmd_t *q = &vq[vq_r & (VQ - 1)]; voice_t *v = &voice[q->v];
        switch (q->op) {
        case 1: memset(v, 0, sizeof *v); v->p = q->data; v->end = q->data + q->a; v->step = q->b ? (u32_)q->b : 1;
                v->vl = (short)(q->c & 0xffff); v->vr = q->c >> 16; v->idx = 28; v->env = 0x8000; v->on = 1; st_keyon++; break;
        case 2: if (v->on) { int ns = q->a * (RATE / 1000); v->env_d = ns > 0 ? -(v->env / ns + 1) : -0x8000; } break;
        case 3: v->vl = q->a; v->vr = q->b; break;
        case 4: v->step = q->a ? (u32_)q->a : 1; break;
        }
        MB();
        vq_r++;
    }
}

/* ------------------------------------------------------------- salida --- */
static int acc[BLOCK * 2];
static s16_ outb[BLOCK * 2] __attribute__((aligned(64)));

static void mix_music(int *a, u32_ r, u32_ k, int vol, int mono)
{
    u32_ i;
    for (i = 0; i < k; i++, r++) {
        int l = ring[(r & (RING - 1)) * 2], rr = ring[(r & (RING - 1)) * 2 + 1];
        if (mono) l = rr = (l + rr) >> 1;
        a[i * 2] = (l * vol) >> 12; a[i * 2 + 1] = (rr * vol) >> 12;
    }
    if (k < BLOCK) memset(a + k * 2, 0, (BLOCK - k) * 2 * sizeof a[0]);
}

static void mix_out(const int *a, s16_ *o, int n, u32_ *clip)
{
    int i;
    for (i = 0; i < n; i++) {
        int s = (a[i] * 3) >> 2;
        if ((u32_)(s + 32768) > 65535u) { s = s > 0 ? 32767 : -32768; (*clip)++; }
        o[i] = (s16_)s;
    }
}

#ifdef __PPU__
static u32 hw_port = 0xffffffffu;
static audioPortConfig hw_cfg;
static sys_event_queue_t hw_q;
static sys_ipc_key_t hw_key;
static int hw_ok, hw_wi, hw_queued;
static u32 hw_last;
#define HW_BLOCKS 8
static int hw_open(void)
{
    audioPortParam par;
    if (audioInit() != 0) return -1;
    memset(&par, 0, sizeof par);
    par.numChannels = AUDIO_PORT_2CH; par.numBlocks = AUDIO_BLOCK_8; par.attrib = 0; par.level = 1.0f;
    if (audioPortOpen(&par, &hw_port) != 0) return -2;
    if (audioGetPortConfig(hw_port, &hw_cfg) != 0) return -3;
    if (audioCreateNotifyEventQueue(&hw_q, &hw_key) != 0) return -4;
    if (audioSetNotifyEventQueue(hw_key) != 0) return -5;
    sysEventQueueDrain(hw_q);
    memset((void *)(uintptr_t)hw_cfg.audioDataStart, 0, (size_t)HW_BLOCKS * 2 * AUDIO_BLOCK_SAMPLES * sizeof(float));
    if (audioPortStart(hw_port) != 0) return -6;
    hw_last = (u32)(*(volatile u64 *)(uintptr_t)hw_cfg.readIndex % HW_BLOCKS);
    hw_wi = (int)((hw_last + 1) % HW_BLOCKS); hw_queued = 1;
    hw_ok = 1;
    return 0;
}
/* escribe un sub-bloque de AUDIO_BLOCK_SAMPLES muestras estereo; espera a que haya hueco */
static void hw_write256(const s16_ *s)
{
    float *dst;
    int i;
    for (;;) {
        u32 cur = (u32)(*(volatile u64 *)(uintptr_t)hw_cfg.readIndex % HW_BLOCKS);
        int d = (int)((cur + HW_BLOCKS - hw_last) % HW_BLOCKS);
        hw_last = cur; hw_queued -= d;
        if (hw_queued < 1) { hw_wi = (int)((cur + 1) % HW_BLOCKS); hw_queued = 1; st_under++; }
        if (hw_queued < HW_BLOCKS - 1) break;
        { sys_event_t ev; sysEventQueueReceive(hw_q, &ev, 50 * 1000); }
        if (quit_req) return;
    }
    dst = (float *)(uintptr_t)hw_cfg.audioDataStart + (size_t)hw_wi * 2 * AUDIO_BLOCK_SAMPLES;
    for (i = 0; i < 2 * AUDIO_BLOCK_SAMPLES; i++) dst[i] = (float)s[i] * (1.0f / 32768.0f);
    hw_wi = (hw_wi + 1) % HW_BLOCKS; hw_queued++;
}
static void out_block(const s16_ *o)
{
    int k;
    if (!hw_ok) { sleep_us((unsigned)((uint64_t)BLOCK * 1000000ull / RATE)); return; }
    for (k = 0; k < BLOCK / AUDIO_BLOCK_SAMPLES; k++) hw_write256(o + (size_t)k * 2 * AUDIO_BLOCK_SAMPLES);
}
static void out_close(void) { if (hw_ok) { audioPortStop(hw_port); audioPortClose(hw_port); audioQuit(); } }
#else
static FILE *wavf; static u32_ wav_bytes, wav_hdr_at;
static void wav_header(void)
{
    unsigned char h[44]; u32_ n = wav_bytes, v;
    memcpy(h, "RIFF", 4); v = n + 36; memcpy(h + 4, &v, 4); memcpy(h + 8, "WAVEfmt ", 8); v = 16; memcpy(h + 16, &v, 4);
    h[20] = 1; h[21] = 0; h[22] = 2; h[23] = 0; v = RATE; memcpy(h + 24, &v, 4); v = RATE * 4; memcpy(h + 28, &v, 4);
    h[32] = 4; h[33] = 0; h[34] = 16; h[35] = 0; memcpy(h + 36, "data", 4); memcpy(h + 40, &n, 4);
    fseek(wavf, 0, SEEK_SET); fwrite(h, 1, 44, wavf); fseek(wavf, 0, SEEK_END);
}
static int hw_open(void)
{
    const char *p = getenv("CVS2_WAV");
    if (p && *p) { wavf = fopen(p, "wb"); if (wavf) wav_header(); }
    return 0;
}
static void out_block(const s16_ *o)
{
    if (wavf) {
        fwrite(o, 1, BLOCK * 4, wavf); wav_bytes += BLOCK * 4;
        if (((++wav_hdr_at) & 31) == 0) { wav_header(); fflush(wavf); }
    }
    sleep_us((unsigned)((uint64_t)BLOCK * 1000000ull / RATE));
}
static void out_close(void) { if (wavf) { wav_header(); fclose(wavf); wavf = 0; } }
#endif

static void mixer_thread(void *arg)
{
    int i;
    (void)arg;
    {
        int rc = hw_open();
        if (rc) plat_log("snd: salida de audio no disponible (%d): silencio con reloj por espera\n", rc);
    }
    while (!quit_req) {
        uint64_t t0 = now_us();
        voice_cmds();
        if (ring_flush) { ring_r = ring_w; ring_flush = 0; }
        if (!mus_pause) {
            u32_ r = ring_r, av, k;
            MB();
            av = ring_w - r; k = av < BLOCK ? av : BLOCK;
            if (av < BLOCK && mus_stat == 3) st_under++;
            mix_music(acc, r, k, mus_vol, mus_mono); r += k;
            ring_r = r;
        } else memset(acc, 0, sizeof acc);
        for (i = 0; i < SND_VOICES; i++) {
            voice_t *v = &voice[i];
            if (v->on) voice_mix(v, acc, BLOCK);
            if (!v->on && vq_r == vq_w) snd_voice_busy[i] = 0;
        }
        mix_out(acc, outb, BLOCK * 2, &st_clip);
        for (i = 0; i < BLOCK * 2; i += 8) { int m = outb[i] < 0 ? -outb[i] : outb[i]; if (m > (int)st_peak) st_peak = (u32_)m; }
        frames_out += BLOCK;
        us_mix_tot += (u32_)(now_us() - t0);
        out_block(outb);
    }
    out_close();
    quit_ack = 1;
    thr_exit();
}

/* ----------------------------------------------------- API del juego ---- */
uint32_t snd_time_ms(void) { return (uint32_t)((uint64_t)frames_out * 1000 / RATE); }

void snd_init(void)
{
    snd_thr_t m, s;
    FILE *f;
    if (snd_on) return;
    f = fopen("nosound.txt", "rb");
    if (f) { fclose(f); plat_log("snd: desactivado por nosound.txt\n"); return; }
    if (thr_create(&m, mixer_thread, "snd_mix", 900) != 0 || thr_create(&s, stream_thread, "snd_stream", 1100) != 0) {
        plat_log("snd: no se pudieron crear los hilos\n"); return;
    }
    snd_on = 1;
    plat_log("snd: mezclador %d Hz, bloque %d\n", RATE, BLOCK);
}

void snd_shutdown(void)
{
    int i;
    if (!snd_on) return;
    plat_log("snd: %u ms, pico %u, recortadas %u, vacios %u, key-on %u (cola llena %u), mezcla %u ms stream %u ms\n",
             snd_time_ms(), st_peak, st_clip, st_under, st_keyon, st_vq_full, us_mix_tot / 1000, us_stream_tot / 1000);
    quit_req = 1;
    for (i = 0; i < 200 && !quit_ack; i++) sleep_us(5000);
    snd_on = 0;
}

void snd_stats(char *buf, int n)
{
    snprintf(buf, (size_t)n, "snd: %u ms pico %u recortes %u vacios %u keyon %u (cola llena %u) mezcla %u ms stream %u ms musica=%d",
             snd_time_ms(), st_peak, st_clip, st_under, st_keyon, st_vq_full, us_mix_tot / 1000, us_stream_tot / 1000, mus_stat);
    st_peak = 0;
}

void snd_music_start(plat_file *f, uint32_t base, uint32_t size, int id)
{
    if (!snd_on) { if (f) plat_file_close(f); return; }
    mreq.cmd = 1; mreq.f = f; mreq.base = base; mreq.size = size; mreq.id = id; mus_pause = 0; mus_stat = 3;
    MB();
    mreq.seq++;
}
void snd_music_stop(void) { if (!snd_on) return; mreq.cmd = 0; mreq.f = 0; mus_stat = 0; MB(); mreq.seq++; }
void snd_music_pause(int on) { mus_pause = on; }
void snd_music_mono(int on) { mus_mono = on; }
void snd_music_vol_db10(int db10)                 /* volumen de la musica en 0.1 dB */
{
    if (db10 > 0) db10 = 0;
    mus_vol = db10 <= -960 ? 0 : (int)(4096.0f * powf(10.0f, (float)db10 / 200.0f));
}
int snd_music_stat(void) { return snd_on ? mus_stat : 5; }
