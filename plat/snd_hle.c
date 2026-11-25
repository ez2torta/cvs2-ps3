/* HLE de sonido: musica ADX (ADXT_*) y driver de efectos de Tamsoft (SdrSendReq, tmsndPackLoad) sobre plat/snd.c.
 * La logica del driver viene de upstream/src/tsnd.c (modelo de alto nivel de TSNDDRV.IRX + MODHSYN): el juego
 * deja ordenes en una cola en RAM (0x556390) y paquetes de sonido (cabecera IECS + VAGs) que se cargan por puerto.
 * Los accesos a la RAM del guest usan rd32/wr32 (la PPU es big-endian). */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>

#include "runtime.h"
#include "plat.h"
#include "snd.h"
#include "adxf.h"

extern uint64_t plat_frames;

#define NPORT 6
#define NSLOT 16
typedef struct { const unsigned char *vag; uint32_t size, step, ticks; uint16_t base; unsigned char pan, prio, loop, valid; } treq_t;
typedef struct { unsigned char on, index, id, flagged, prio, loop, rvol, rpan; short voice; uint32_t age, t_end; treq_t *rq; } tslot_t;
typedef struct { unsigned char *bd; int loaded, nreq, vol; treq_t rq[128]; tslot_t sl[NSLOT]; } tport_t;
static tport_t port[NPORT] = { [0 ... NPORT - 1] = { .vol = 256 } };
static tslot_t *vowner[SND_VOICES];
static int mono; static uint32_t age_ctr;
static uint32_t st_req, st_drop, st_steal, st_cancel, st_nov, st_ent;

static inline uint32_t le32p(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (uint32_t)p[3] << 24; }
static inline int le16p(const unsigned char *p) { return p[0] | p[1] << 8; }

static void slot_vols(tport_t *pt, tslot_t *s, int *vl, int *vr) {
    int cc7s = (s->rvol * 128) / 127, A = (cc7s * 128 * s->rq->base) >> 14;
    A = (A * pt->vol) >> 8;
    int cc10 = s->rpan - 64 + s->rq->pan; if (cc10 < 0) cc10 = 0; if (cc10 > 127) cc10 = 127;
    int p = cc10 - 64, L = 128, R = 128; if (p > 63) p = 63; if (p < -63) p = -63;
    if (!mono) { if (p > 0) L = p >= 63 ? 0 : ((63 - p) * 128) / 63; else if (p < 0) R = p < -62 ? 0 : ((p + 63) * 128) / 63; }
    L = (L * A) >> 7; R = (R * A) >> 7; if (L > 0x3fff) L = 0x3fff; if (R > 0x3fff) R = 0x3fff;
    *vl = L; *vr = R;
}
static void slot_off(tslot_t *s) {
    if (!s->on) return;
    if (s->voice >= 0 && vowner[s->voice] == s) { snd_key_off(s->voice, 4); vowner[s->voice] = 0; }
    s->on = 0;
}
static void port_stop(int p) { for (int i = 0; i < NSLOT; i++) slot_off(&port[p].sl[i]); }
static void port_revol(int p) {
    tport_t *pt = &port[p];
    for (int i = 0; i < NSLOT; i++) { tslot_t *s = &pt->sl[i]; if (s->on && s->voice >= 0 && vowner[s->voice] == s) { int l, r; slot_vols(pt, s, &l, &r); snd_voice_vol(s->voice, l, r); } }
}
static int voice_alloc(void) {
    for (int v = 0; v < SND_VOICES; v++) if (!snd_voice_busy[v] && !vowner[v]) return v;
    for (int v = 0; v < SND_VOICES; v++) if (!snd_voice_busy[v]) { vowner[v] = 0; return v; }
    int best = -1; uint32_t ba = 0xffffffff;
    for (int v = 0; v < SND_VOICES; v++) if (vowner[v] && vowner[v]->age < ba) { ba = vowner[v]->age; best = v; }
    return best;
}
static void request(int p, int index, int note, int vol, int pan) {
    tport_t *pt = &port[p]; st_req++;
    if (!pt->loaded || index >= pt->nreq || !pt->rq[index].valid) { static int n; if (n++ < 100) plat_log("snd: frame %llu drop port %d req %d (loaded %d nreq %d)\n", (unsigned long long)plat_frames, p, index, pt->loaded, pt->nreq); st_drop++; return; }
    treq_t *rq = &pt->rq[index]; int id = note & 0x7f, i, si = -1;
    if (note & 0x80) for (i = 0; i < NSLOT; i++) if (pt->sl[i].on && pt->sl[i].flagged && pt->sl[i].id == id) { slot_off(&pt->sl[i]); st_cancel++; }
    for (i = NSLOT - 1; i >= 0; i--) if (!pt->sl[i].on) { si = i; break; }
    if (si < 0) {
        for (i = NSLOT - 1; i >= 0; i--) { tslot_t *s = &pt->sl[i];
            if (s->prio <= rq->prio - 1 && (si < 0 || (s->prio <= pt->sl[si].prio && s->age < pt->sl[si].age))) si = i; }
        if (si < 0) { st_drop++; return; }
        slot_off(&pt->sl[si]); st_steal++;
    }
    tslot_t *s = &pt->sl[si];
    s->index = index; s->id = id; s->flagged = (note & 0x80) != 0; s->prio = rq->prio; s->loop = rq->loop; s->rvol = vol; s->rpan = pan; s->rq = rq;
    s->age = ++age_ctr; s->t_end = snd_time_ms() + rq->ticks * 1000 / 240 + 22; s->voice = voice_alloc(); s->on = 1;
    if (s->voice < 0) { st_nov++; return; }
    int l, r; slot_vols(pt, s, &l, &r);
    vowner[s->voice] = s;
    snd_key_on(s->voice, rq->vag, rq->size, rq->step, l, r);
    { static int n; if (n++ < 400) plat_log("snd: frame %llu t %u ms se port %d req %d id %d%s vol %d pan %d -> voice %d L %d R %d step %x %u bytes\n", (unsigned long long)plat_frames, snd_time_ms(), p, index, id, s->flagged ? "x" : "", vol, pan, s->voice, l, r, rq->step, rq->size); }
}
static void change(int p, int index, int id, int fl, int vol, int pan) {
    tport_t *pt = &port[p];
    for (int i = 0; i < NSLOT; i++) { tslot_t *s = &pt->sl[i];
        if (!s->on || s->index != index || s->id != id) continue;
        if (fl & 1) s->rvol = vol; if (fl & 2) s->rpan = pan;
        if (s->voice >= 0 && vowner[s->voice] == s) { int l, r; slot_vols(pt, s, &l, &r); snd_voice_vol(s->voice, l, r); } }
}

/* SdrSendReq: per-frame flush of the request queue */
int hle_SdrSendReq(int mode) {
    int s = (int)(rd32(0x556380) & 31);
    (void)mode;
    for (int n = 0; n < 32; n++) {
        uint32_t qa = 0x556390u + (uint32_t)s * 8u, w = rd32(qa);
        if (w == 0xffffffffu) break;
        const unsigned char *e = M + qa;
        int cmd = w >> 24, p = (w >> 16) & 0x7f; st_ent++;
        if (cmd < 0x10) {
            int vol = (cmd & 1) ? e[4] & 0x7f : 127, pan = (cmd & 2) ? e[5] & 0x7f : 64;
            if (p < NPORT) { if (cmd & 8) change(p, (w >> 8) & 0x7f, w & 0x7f, cmd, vol, pan); else request(p, (w >> 8) & 0x7f, w & 0xff, vol, pan); }
        } else if (cmd == 0x40) { for (int i = 0; i < NPORT; i++) port_stop(i); }
        else if (cmd == 0x42) { mono = ((w >> 16) & 0xff) == 0; for (int i = 0; i < NPORT; i++) port_revol(i); }
        else if (cmd == 0x48) { if (p < NPORT) port[p].loaded = 0; }
        else if (cmd == 0x4a) { if (p < NPORT) port_stop(p); }
        else if (cmd == 0x4c) { if (p < NPORT) { port[p].vol = w & 0xffff; port_revol(p); } }
        else { static int n2; if (n2++ < 8) plat_log("tsnd: entrada de cola sin atender %08x %08x\n", w, rd32(qa + 4)); }
        wr32(qa, 0xffffffffu); s = (s + 1) & 31;
    }
    wr32(0x556380, (uint32_t)s);
    uint32_t now = snd_time_ms();
    for (int p = 1; p < NPORT; p++) for (int i = 0; i < NSLOT; i++) { tslot_t *sl = &port[p].sl[i];
        if (sl->on && !sl->loop && (int)(now - sl->t_end) >= 0) slot_off(sl); }
    return 0;
}
int hle_tmsndPackLoadStatus(void) { return 0; }


static int resolve(const unsigned char *hd, uint32_t hdsz, const unsigned char *tq, uint32_t tqsz, uint32_t bdsz, int idx, treq_t *rq, const unsigned char *bd) {
    if (tqsz < 16 || idx >= le16p(tq + 14)) return 0;
    uint32_t w = le32p(tq + 16 + 4 * idx), p = w & 0xffff, t = 0; int prog = -1, pan = 64, key = -1, loop = 0;
    for (int guard = 0; p < tqsz && guard < 256; guard++) {
        int b = tq[p++];
        if (b < 0x80) { int n = p < tqsz ? tq[p] : 0xff; int wt; if (n & 0x80) wt = b * 4 + 3; else { wt = b + (n << 7); p++; } t += wt + 1; }
        else if (b < 0xe0) { int x = tq[p++]; if (x & 0x80) x = tq[p++]; if (x && key < 0) key = (b & 0x7f) + 12; }
        else if (b == 0xe3) p += 2;
        else if (b == 0xe5 || b == 0xe6 || b == 0xeb) ;
        else if (b <= 0xea) { int a = tq[p++]; if (b == 0xe1) pan = a; else if (b == 0xe2) prog = a; }
        else if (b < 0xf0) { int x = tq[p++]; if (x & 0x80) p++; if (b == 0xee) p++; }
        else if (b == 0xf8) { loop = 1; break; }
        else if (b == 0xf9 || b == 0xfb || b == 0xfd) p++;
        else if (b == 0xfa) p += 2;
        else if (b == 0xff) break;
    }
    if (prog < 0 || key < 0) return 0;
    uint32_t prog_ck = le32p(hd + 0x24), sset_ck = le32p(hd + 0x28), smpl_ck = le32p(hd + 0x2c), vagi_ck = le32p(hd + 0x30);
#define ENT(ck, i) ((uint32_t)(i) > le32p(hd + (ck) + 12) || le32p(hd + (ck) + 16 + 4 * (i)) == 0xffffffff ? 0 : hd + (ck) + le32p(hd + (ck) + 16 + 4 * (i)))
    const unsigned char *P = ENT(prog_ck, prog); if (!P) return 0;
    for (int i = 0; i < P[4]; i++) {
        const unsigned char *sp = P + le32p(P) + i * P[5];
        if (key < (sp[2] & 0x7f) || key > (sp[4] & 0x7f)) continue;
        const unsigned char *ss = ENT(sset_ck, le16p(sp)); if (!ss || ss[1] > 127 || ss[2] < 127 || !ss[3]) continue;
        const unsigned char *sm = ENT(smpl_ck, le16p(ss + 4)); if (!sm) continue;
        const unsigned char *vg = ENT(vagi_ck, le16p(sm)); if (!vg) continue;
        uint32_t off = le32p(vg), end = bdsz, nv = le32p(hd + vagi_ck + 12) + 1;
        for (uint32_t k = 0; k < nv; k++) { const unsigned char *o = ENT(vagi_ck, k); if (o && le32p(o) > off && le32p(o) < end) end = le32p(o); }
        if (off >= bdsz) continue;
        int semis128 = (key + (signed char)P[8] + (signed char)sp[18] - sm[11]) * 128 + (signed char)P[9] + (signed char)sp[19] + (signed char)sm[12];
        float hz = le16p(vg + 4) * (semis128 ? powf(2.0f, semis128 / 1536.0f) : 1.0f);
        rq->vag = bd + off; rq->size = end - off; rq->step = (uint32_t)(hz * 4096.0f / 48000.0f + 0.5f); if (rq->step > 0x3fff) rq->step = 0x3fff;
        rq->base = (P[6] * sp[16] * sm[16] * 127) >> 14; rq->pan = pan; rq->prio = w >> 24; rq->loop = loop; rq->ticks = t; rq->valid = 1;
        return 1;
    }
    return 0;
}
int hle_tmsndPackLoad(const unsigned char *pack, int p) {
    if ((unsigned)p >= 8) return -1;
    uint32_t hd_off = le32p(pack), hd_size = le32p(pack + 4), bd_off = le32p(pack + 8), bd_size = le32p(pack + 12), tq_off = le32p(pack + 16), tq_size = le32p(pack + 20), req_off = le32p(pack + 24), req_size = le32p(pack + 28);
    unsigned char *tbl = M + 0x5528d0 + p * 0x200;
    int n = req_size / 16; if (n > 128) n = 128;
    memset(tbl, 0, 0x200);
    for (int i = 0; i < n; i++) { const unsigned char *r = pack + req_off + 16 * i; tbl[i * 4] = 1; tbl[i * 4 + 1] = r[4]; tbl[i * 4 + 2] = r[14]; tbl[i * 4 + 3] = r[3]; }
    if (p < 1 || p >= NPORT || !snd_on) return 0;
    hle_SdrSendReq(0);
    tport_t *pt = &port[p];
    port_stop(p); pt->loaded = 0;
    if (pt->bd) { usleep(70000); free(pt->bd); pt->bd = 0; }
    if (hd_off != 0x40 || memcmp(pack + hd_off, "IECS", 4)) { plat_log("tsnd: port %d: not a sound pack\n", p); return 0; }
    pt->bd = malloc(bd_size + 16); if (!pt->bd) { plat_log("tsnd: port %d: no memory for %u bytes of samples\n", p, bd_size); return 0; }
    memcpy(pt->bd, pack + bd_off, bd_size); memset(pt->bd + bd_size, 0, 16);
    memset(pt->rq, 0, sizeof pt->rq); pt->nreq = n;
    int ok = 0; uint32_t sum = 0;
    for (int i = 0; i < n; i++) if (resolve(pack + hd_off, hd_size, pack + tq_off, tq_size, bd_size, i, &pt->rq[i], pt->bd)) { ok++; sum += (pt->rq[i].vag - pt->bd) + pt->rq[i].size + pt->rq[i].step + pt->rq[i].base + pt->rq[i].ticks; }
    pt->loaded = 1;
    plat_log("tsnd: frame %llu port %d pack loaded: hd %u bd %u tq %u, %d requests, %d resolved, checksum %u\n", (unsigned long long)plat_frames, p, hd_size, bd_size, tq_size, n, ok, sum);
    return 0;
}
void tsnd_report(void) {
    plat_log("tsnd: queue entries %u, requests %u (dropped %u, slot steals %u, id cancels %u, no voice %u)\n", st_ent, st_req, st_drop, st_steal, st_cancel, st_nov);
}

/* ------------------------------------------------------------------ ADXT --- */
static inline void ret(uint32_t v) { r[2] = v; }

int snd_hle(const char *name)
{
    if (!strncmp(name, "ADXT_", 5)) {
        name += 5;
        if (!strcmp(name, "Init")) { snd_init(); ret(0); return 1; }
        if (!strcmp(name, "Create")) { static int n; ret(0x00550000u + 0x100u * (uint32_t)(n++ & 7)); return 1; }
        if (!strcmp(name, "GetStat")) { ret((uint32_t)snd_music_stat()); return 1; }
        if (!strcmp(name, "StartAfs")) {
            plat_file *f; uint32_t base, size;
            int ptid = (int)r[5], flid = (int)r[6];
            if (!adxf_stream_file(ptid, flid, &f, &base, &size)) { plat_log("ADXT_StartAfs(%d,%d): no existe\n", ptid, flid); ret(0); return 1; }
            plat_log("snd: frame %llu t %u ms musica afs %d fichero %d (%u bytes)\n", (unsigned long long)plat_frames, snd_time_ms(), ptid, flid, size);
            snd_music_start(f, base, size, flid);
            ret(0); return 1;
        }
        if (!strcmp(name, "Stop")) { snd_music_stop(); ret(0); return 1; }
        if (!strcmp(name, "Pause")) { snd_music_pause((int)(int32_t)r[5] != 0); ret(0); return 1; }
        if (!strcmp(name, "SetOutVol")) { snd_music_vol_db10((int)(int32_t)r[5]); ret(0); return 1; }
        if (!strcmp(name, "SetOutputMono")) { snd_music_mono((int)(int32_t)r[4] != 0); ret(0); return 1; }
        return 0;
    }
    if (!strcmp(name, "SdrGetStateSend") || !strcmp(name, "SdrGetStateReceive") || !strcmp(name, "SdrDelayThread")) { ret(0); return 1; }
    if (!strcmp(name, "SdrSendReq")) { ret((uint32_t)hle_SdrSendReq((int)r[4])); return 1; }
    if (!strcmp(name, "tmsndPackLoad")) { ret((uint32_t)hle_tmsndPackLoad(M + (uint32_t)r[4], (int)(int32_t)r[5])); return 1; }
    if (!strcmp(name, "tmsndPackLoadStatus")) { ret(0); return 1; }
    return 0;
}
