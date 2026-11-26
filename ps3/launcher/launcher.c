/*
 * launcher.c  The installed EBOOT: keeps game.self up to date from patch files and starts it.
 *
 * Why: a .pkg of the whole game takes ~40 minutes to send over the wifi and an install. The game (game.self) is
 * 10 MB but compresses to 2 MB, and a change between two builds to some tens of KB (zstd --patch-from). So the pkg
 * holds only this launcher and the first full game (game_full.bin); each update is one small file, sent by FTP to the
 * game's USRDIR (or any USB stick in /cvs2/), which this applies at the next start.
 *
 * Files in /dev_hdd0/game/CVS2NAT01/USRDIR/:
 *   game_full.bin  a whole game, compressed (in the pkg)           patch.bin  a delta from the game.self it names
 *   game.self      the game now                                    game.prev.self  the one before it
 *   launcher.txt   the log                                         rollback.txt  (if present: start game.prev.self)
 * A patch (tools/mkpatch.py) is: "CVSP", kind (0 full, 1 delta), the base's CRC32, the new one's, its size, all
 * 32-bit big-endian, then a zstd frame (a delta uses the base as its prefix).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#ifdef __PPU__
#include <sys/process.h>
#endif
#include "zstd.h"

#ifndef USR
#define USR "/dev_hdd0/game/CVS2NAT01/USRDIR/"
#endif
#ifndef USB0
#define USB0 "/dev_usb000/cvs2/"
#define USB1 "/dev_usb001/cvs2/"
#endif

#ifdef __PPU__
SYS_PROCESS_PARAM(1001, 0x100000)
#endif

static FILE* logf;
static void say(const char* fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void say(const char* fmt, ...) {
    va_list ap;
    if (!logf) return;
    va_start(ap, fmt);
    vfprintf(logf, fmt, ap);
    va_end(ap);
    fputc('\n', logf);
    fflush(logf);
}

static uint32_t crc_tab[256];
static uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    size_t i;
    if (!crc_tab[1]) {
        uint32_t k, j;
        for (k = 0; k < 256; k++) { uint32_t v = k; for (j = 0; j < 8; j++) v = v & 1 ? 0xEDB88320u ^ (v >> 1) : v >> 1; crc_tab[k] = v; }
    }
    for (i = 0; i < n; i++) c = crc_tab[(c ^ p[i]) & 255] ^ (c >> 8);
    return ~c;
}

static uint8_t* slurp(const char* path, size_t* n) {
    FILE* f = fopen(path, "rb");
    uint8_t* b;
    long sz;
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); sz = ftell(f); fseek(f, 0, SEEK_SET);
    b = malloc((size_t)sz + 1);
    if (!b || fread(b, 1, (size_t)sz, f) != (size_t)sz) { fclose(f); free(b); return NULL; }
    fclose(f);
    *n = (size_t)sz;
    return b;
}
static int spit(const char* path, const uint8_t* b, size_t n) {
    FILE* f = fopen(path, "wb");
    int ok;
    if (!f) return 0;
    ok = fwrite(b, 1, n, f) == n;
    ok = fclose(f) == 0 && ok;
    return ok;
}
static uint32_t be32(const uint8_t* p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* one patch file against the game.self now (cur, n bytes, or none); 1 when game.self was replaced, 0 if not, -1 on
   a problem with the patch itself */
static int apply(const char* path, uint8_t* cur, size_t ncur) {
    size_t np, nout;
    uint8_t* p = slurp(path, &np);
    uint8_t* out;
    uint32_t kind, base, want, size, have = cur ? crc32(cur, ncur) : 0;
    size_t got;
    if (!p) return 0;
    say("patch: %s (%u bytes)", path, (unsigned)np);
    if (np < 20 || memcmp(p, "CVSP", 4) != 0) { say("  not a patch"); free(p); return -1; }
    kind = be32(p + 4); base = be32(p + 8); want = be32(p + 12); size = be32(p + 16);
    if (cur && have == want) { say("  already applied"); free(p); return -2; }
    if (kind == 1 && (!cur || have != base)) {
        say("  base mismatch: game.self crc %08x, the patch is from %08x", have, base);
        free(p);
        return -1;
    }
    nout = size;
    out = malloc(nout);
    if (!out) { say("  no memory for %u bytes", (unsigned)nout); free(p); return -1; }
    if (kind == 1) got = ZSTD_decompress_usingDict(ZSTD_createDCtx(), out, nout, p + 20, np - 20, cur, ncur);
    else got = ZSTD_decompress(out, nout, p + 20, np - 20);
    free(p);
    if (ZSTD_isError(got) || got != nout) {
        say("  decompress failed: %s", ZSTD_isError(got) ? ZSTD_getErrorName(got) : "wrong size");
        free(out);
        return -1;
    }
    if (crc32(out, nout) != want) { say("  crc of the result is wrong"); free(out); return -1; }
    if (!spit(USR "game.new", out, nout)) { say("  can't write game.new"); free(out); return -1; }
    free(out);
    remove(USR "game.prev.self");
    rename(USR "game.self", USR "game.prev.self");
    if (rename(USR "game.new", USR "game.self") != 0) { say("  rename failed"); return -1; }
    say("  game.self is now %08x (%u bytes)", want, (unsigned)size);
    return 1;
}

int main(void) {
    static const char* cands[] = { USR "game_full.bin", USR "patch.bin", USB0 "patch.bin", USB1 "patch.bin" };
    size_t ncur = 0, k;
    uint8_t* cur;
    int applied = 0;
    const char* target = USR "game.self";
    logf = fopen(USR "launcher.txt", "w");
    say("launcher: updates then game.self");
    for (k = 0; k < sizeof cands / sizeof cands[0]; k++) {
        int r;
        cur = slurp(USR "game.self", &ncur);
        /* the full game only when there is no game.self at all */
        if (k == 0 && cur) { free(cur); continue; }
        r = apply(cands[k], cur, ncur);
        free(cur);
        if (r == 1) {
            applied++;
            if (k != 0) remove(cands[k]);       /* sent to be used once */
        } else if (r == -2 && k != 0) {
            remove(cands[k]);
        }
    }
    { FILE* t = fopen(USR "rollback.txt", "rb"); if (t) { fclose(t); target = USR "game.prev.self"; say("rollback.txt: starting game.prev.self"); } }
    say("%d update(s) applied; starting %s", applied, target);
#ifdef __PPU__
    {
        FILE* t = fopen(target, "rb");
        if (!t) { say("no game to start"); if (logf) fclose(logf); return 1; }
        fclose(t);
    }
    if (logf) { fclose(logf); logf = NULL; }
    { const char* argv[] = { target, NULL }; sysProcessExitSpawn2(target, argv, NULL, NULL, 0, 1001, SYS_PROCESS_SPAWN_STACK_SIZE_1M); }
    return 2;
#else
    if (logf) fclose(logf);
    return 0;
#endif
}
