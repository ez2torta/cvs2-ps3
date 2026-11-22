/* Capa CD/DVD (libcdvd) sobre una imagen ISO9660 del disco del usuario.
 *
 * El DVCI del juego no abre el "filelist" por el sistema de ficheros: hace
 *   sceCdSearchFile(&CdlFILE, "0flist.dir")
 *   sceCdRead(lsn, sectores, buf, modo)
 * y espera los sectores del disco.  Aqui se responde leyendo la ISO original,
 * asi que el DVCI ve el fichero con su LSN y tamano reales y el juego puede
 * continuar con las cargas.
 *
 * La imagen se toma de CVS2_ISO o, si no se define, de una lista de rutas
 * habituales.  Sin imagen las llamadas devuelven "no encontrado" y el juego
 * sigue por su camino de error, como antes.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime.h"
#include "plat.h"
#include "cd.h"
#include "plat.h"

#define SECTOR 2048
#define MAXCACHE 1024
#define MAXDEPTH 5

static plat_file *iso;
static int iso_state;                 /* 0 sin probar, 1 abierta, -1 no hay */
static uint32_t root_lba, root_len;

typedef struct { char name[64]; uint32_t lba, size; } cdent_t;
static cdent_t cache[MAXCACHE];
static int ncache;

static uint32_t rl32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static char lc(char c) { return (c >= 'A' && c <= 'Z') ? (char)(c - 'A' + 'a') : c; }

/* Normaliza un nombre de disco: minusculas, '\' -> '/', sin prefijo de
 * dispositivo, sin barra inicial y sin ';version'. */
static void norm(const char *in, char *out, int n)
{
    int i = 0, j = 0;
    const char *p = in;
    while (j < n - 1 && *p && *p != ':') { char c = lc(*p++); out[j++] = (c == '\\') ? '/' : c; }
    out[j] = 0;
    /* si habia prefijo tipo "cdrom0:" descartarlo */
    if (*p == ':') { j = 0; p++; while (j < n - 1 && *p) { char c = lc(*p++); out[j++] = (c == '\\') ? '/' : c; } out[j] = 0; }
    /* quitar barras iniciales */
    i = 0;
    while (out[i] == '/') i++;
    if (i) { j = 0; while (out[i]) out[j++] = out[i++]; out[j] = 0; }
    /* quitar ';version' */
    { char *q = strchr(out, ';'); if (q) *q = 0; }
}

void cd_open(void)
{
    static const char *defs[] = {
        "upstream/fs/disc.iso",
        "upstream/fs/game.iso",
        NULL
    };
    uint8_t pvd[SECTOR];
    int i;
    if (iso_state) return;
    iso_state = -1;
    { const char *p = plat_cd_image(); if (p && *p) iso = plat_file_open(p, 0); }
    { const char *p = getenv("CVS2_ISO"); if (!iso && p && *p) iso = plat_file_open(p, 0); }
    for (i = 0; !iso && defs[i]; i++) iso = plat_file_open(defs[i], 0);
    if (!iso) { plat_log("cd: sin imagen ISO (define CVS2_ISO)\n"); return; }
    if (plat_file_seek(iso, 16L * SECTOR, 0) < 0 ||
        plat_file_read(iso, pvd, SECTOR) != SECTOR ||
        memcmp(pvd + 1, "CD001", 5) != 0) {
        plat_log("cd: la imagen no parece ISO9660\n");
        plat_file_close(iso);
        iso = NULL;
        return;
    }
    root_lba = rl32(pvd + 156 + 2);
    root_len = rl32(pvd + 156 + 10);
    iso_state = 1;
    plat_log("cd: ISO9660 abierta, raiz lba=%u len=%u\n", root_lba, root_len);
}

int cd_is_open(void) { return iso != NULL; }

void cd_close(void)
{
    if (iso) { plat_file_close(iso); iso = NULL; }
    iso_state = -1;
}

/* Carga el contenido completo de un directorio (len bytes). */
static uint8_t *dir_load(uint32_t lba, uint32_t len, uint32_t *out_len)
{
    uint32_t n = (len + SECTOR - 1) & ~(uint32_t)(SECTOR - 1);
    uint8_t *d;
    if (!iso || !n || n > (4u << 20)) return NULL;
    d = (uint8_t *)malloc(n);
    if (!d) return NULL;
    if (plat_file_seek(iso, (long)lba * SECTOR, 0) < 0 ||
        plat_file_read(iso, d, (int)n) != (int)n) {
        free(d);
        return NULL;
    }
    *out_len = len;
    return d;
}

static int rec_is_self(const uint8_t *rec)
{
    if (rec[32] != 1) return 0;
    return rec[33] == 0 || rec[33] == 1;
}

static int rec_name_eq(const uint8_t *rec, const char *want)
{
    char a[128];
    int n = rec[32], i;
    if (n <= 0 || n >= (int)sizeof a) return 0;
    for (i = 0; i < n; i++) a[i] = lc((char)rec[33 + i]);
    a[n] = 0;
    for (i = n - 1; i >= 0; i--) if (a[i] == ';') { a[i] = 0; break; }
    n = (int)strlen(a);
    while (n > 0 && a[n - 1] == '.') a[--n] = 0;
    return strcmp(a, want) == 0;
}

/* Busca `want` (solo el nombre, ya normalizado) en un directorio concreto. */
static int dir_find(uint32_t lba, uint32_t len, const char *want,
                    uint32_t *ol, uint32_t *os, int *od)
{
    uint8_t *d;
    uint32_t dl, i;
    int found = 0;
    d = dir_load(lba, len, &dl);
    if (!d) return 0;
    for (i = 0; i + 33 < dl; ) {
        uint32_t rl = d[i];
        if (rl == 0) { i = (i / SECTOR + 1) * SECTOR; continue; }
        if (i + rl > dl || rl < 34) break;
        if (!rec_is_self(d + i) && rec_name_eq(d + i, want)) {
            *ol = rl32(d + i + 2);
            *os = rl32(d + i + 10);
            *od = (d[i + 25] & 2) != 0;
            found = 1;
            break;
        }
        i += rl;
    }
    free(d);
    return found;
}

/* Busqueda recursiva por nombre base, para cuando el juego no da la ruta. */
static int find_rec(uint32_t lba, uint32_t len, const char *want, int depth,
                    uint32_t *ol, uint32_t *os, int *od)
{
    uint8_t *d;
    uint32_t dl, i;
    int hit = 0;
    d = dir_load(lba, len, &dl);
    if (!d) return 0;
    for (i = 0; i + 33 < dl; ) {
        uint32_t rl = d[i];
        if (rl == 0) { i = (i / SECTOR + 1) * SECTOR; continue; }
        if (i + rl > dl || rl < 34) break;
        if (!rec_is_self(d + i) && rec_name_eq(d + i, want)) {
            *ol = rl32(d + i + 2);
            *os = rl32(d + i + 10);
            *od = (d[i + 25] & 2) != 0;
            hit = 1;
            break;
        }
        i += rl;
    }
    if (!hit && depth > 0) {
        for (i = 0; i + 33 < dl && !hit; ) {
            uint32_t rl = d[i];
            if (rl == 0) { i = (i / SECTOR + 1) * SECTOR; continue; }
            if (i + rl > dl || rl < 34) break;
            if (!rec_is_self(d + i) && (d[i + 25] & 2) &&
                find_rec(rl32(d + i + 2), rl32(d + i + 10), want, depth - 1, ol, os, od))
                hit = 1;
            i += rl;
        }
    }
    free(d);
    return hit;
}

static int lookup_path(const char *path, uint32_t *ol, uint32_t *os, int *od)
{
    char buf[256], *c[16];
    int nc = 0, i;
    uint32_t lba = root_lba, len = root_len;
    norm(path, buf, sizeof buf);
    if (!buf[0]) { *ol = root_lba; *os = root_len; *od = 1; return 1; }
    c[nc++] = buf;
    for (i = 0; buf[i] && nc < 16; i++) if (buf[i] == '/') { buf[i] = 0; c[nc++] = buf + i + 1; }
    for (i = 0; i < nc; i++) {
        if (!c[i][0]) continue;
        if (!dir_find(lba, len, c[i], &lba, &len, od)) return 0;
    }
    *ol = lba;
    *os = len;
    return 1;
}

static int cd_lookup(const char *path, uint32_t *ol, uint32_t *os, int *od)
{
    char key[64], base[64];
    int i;
    /* cache por nombre normalizado */
    norm(path, key, sizeof key);
    for (i = 0; i < ncache; i++) if (!strcmp(cache[i].name, key)) {
        *ol = cache[i].lba; *os = cache[i].size; *od = 0;
        return 1;
    }
    *od = 0;
    if (lookup_path(path, ol, os, od)) goto done;
    /* ultimo recurso: buscar el nombre base en todo el arbol */
    { const char *s = strrchr(key, '/'); snprintf(base, sizeof base, "%s", s ? s + 1 : key); }
    if (!find_rec(root_lba, root_len, base, MAXDEPTH, ol, os, od)) return 0;
done:
    if (ncache < MAXCACHE) {
        snprintf(cache[ncache].name, sizeof cache[ncache].name, "%s", key);
        cache[ncache].lba = *ol;
        cache[ncache].size = *os;
        ncache++;
    }
    return 1;
}

static inline void ret(uint32_t v) { r[2] = v; }

int cd_hle(const char *name)
{
    if (!strcmp(name, "sceCdSearchFile")) {
        uint32_t fp = (uint32_t)r[4];
        const char *nm = (const char *)mem_ptr((uint32_t)r[5], 1);
        uint32_t lba = 0, size = 0;
        int isdir = 0, i, n;
        cd_open();
        if (!iso || !cd_lookup(nm, &lba, &size, &isdir)) {
            if (plat_verbose) fprintf(stderr, "[cd] no encontrado: %s\n", nm);
            ret(0);
            return 1;
        }
        wr32(fp + 0, lba);
        wr32(fp + 4, size);
        /* nombre tal y como lo pidio el juego, NUL-rellenado a 16 bytes */
        n = (int)strlen(nm);
        if (n > 15) n = 15;
        for (i = 0; i < 16; i++) wr8(fp + 8 + (uint32_t)i, (uint32_t)(i < n ? (uint8_t)nm[i] : 0));
        for (i = 0; i < 8; i++) wr8(fp + 24 + (uint32_t)i, 0);
        if (plat_verbose)
            fprintf(stderr, "[cd] %s -> lba=%u size=%u%s\n", nm, lba, size, isdir ? " (dir)" : "");
        ret(1);
        return 1;
    }
    if (!strcmp(name, "sceCdRead") || !strcmp(name, "sceCdReadChain")) {
        uint32_t lba = (uint32_t)r[4];
        int nsect = (int)r[5];
        uint8_t *buf = mem_ptr((uint32_t)r[6], 1);
        size_t want, got;
        cd_open();
        if (!iso || nsect <= 0) { ret(0); return 1; }
        want = (size_t)nsect * SECTOR;
        if (plat_file_seek(iso, (long)lba * SECTOR, 0) < 0) { ret(0); return 1; }
        got = (size_t)plat_file_read(iso, buf, (int)want);
        if ((long)got < 0) got = 0;
        if (got < want) memset(buf + got, 0, want - got);
        ret(1);
        return 1;
    }
    if (!strcmp(name, "sceCdGetError")) { ret(0); return 1; }
    if (!strcmp(name, "sceCdStatus")) { ret(2); return 1; }
    if (!strcmp(name, "sceCdGetDiskType")) { ret(0x14); return 1; }  /* DVD */
    if (!strcmp(name, "sceCdPause") || !strcmp(name, "sceCdBreak") ||
        !strcmp(name, "sceCdStop") || !strcmp(name, "sceCdStandby")) { ret(0); return 1; }
    if (!strcmp(name, "sceCdGetToc")) { ret(1); return 1; }
    return 0;
}
