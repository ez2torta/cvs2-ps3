/* Capa ADXF (CRI) sobre plat_file: carga de particiones AFS.
 *
 * Es el equivalente portable de upstream/src/adxf.c.  En el build de PSP el
 * juego abre PS2/AFS0?.AFS y lee la tabla de ficheros; aqui se hace lo mismo
 * con plat_file_* para que el arranque cargue datos reales (fuentes, menus)
 * en vez de recibir stubs.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "runtime.h"
#include "plat.h"
#include "adxf.h"

#define MAXPT 8
#define MAXFH 16

typedef struct {
    int used;
    uint32_t count;
    uint32_t *tab;                 /* pares (offset, tamano) en orden host */
    char name[64];
} part_t;

typedef struct {
    int used;
    int own;
    plat_file *f;
    uint32_t base, size, pos;
    int stat;
    int ptid, flid;
} adxf_t;

static part_t parts[MAXPT];
static adxf_t fh[MAXFH];

static inline void ret(uint32_t v) { r[2] = v; }

int adxf_has_data(void)
{
    for (int i = 0; i < MAXPT; i++) if (parts[i].tab && parts[i].count) return 1;
    return 0;
}

static uint32_t le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void base_name(const char *in, char *out, size_t n)
{
    const char *b = in, *q;
    for (q = in; *q; q++) if (*q == '\\' || *q == '/' || *q == ':') b = q + 1;
    size_t k = 0;
    while (*b && *b != ';' && k + 1 < n) {
        char c = *b++;
        if (c >= 'a' && c <= 'z') c = (char)(c - 32);
        out[k++] = c;
    }
    out[k] = 0;
}

static plat_file *open_afs(const char *name)
{
    char b[64], p[96];
    base_name(name, b, sizeof b);
    snprintf(p, sizeof p, "PS2/%s", b);
    plat_file *f = plat_file_open(p, 0);
    if (!f) plat_log("adxf: no puedo abrir %s\n", p);
    return f;
}

static adxf_t *newfh(void)
{
    for (int i = 0; i < MAXFH; i++)
        if (!fh[i].used) {
            memset(&fh[i], 0, sizeof fh[i]);
            fh[i].used = 1;
            fh[i].stat = 1;
            return &fh[i];
        }
    plat_log("adxf: sin handles\n");
    return 0;
}

static int handle_of(adxf_t *h)
{
    if (!h) return 0;
    return 0x00ad0000 + (int)(h - fh);
}

static adxf_t *of_handle(uint32_t v)
{
    if ((v & 0xffff0000u) != 0x00ad0000u) return 0;
    int i = (int)(v & 0xffffu);
    return (i >= 0 && i < MAXFH && fh[i].used) ? &fh[i] : 0;
}

/* handle propio sobre la particion AFS para el stream de musica (no comparte posicion con las lecturas del juego) */
int adxf_stream_file(int ptid, int flid, plat_file **f, uint32_t *base, uint32_t *size)
{
    part_t *pt = &parts[ptid & (MAXPT - 1)];
    char b[64], p[96];
    if (!pt->tab || flid < 0 || (uint32_t)flid >= pt->count) return 0;
    base_name(pt->name, b, sizeof b);
    snprintf(p, sizeof p, "PS2/%s", b);
    *f = plat_file_open(p, 0);
    if (!*f) return 0;
    *base = pt->tab[flid * 2];
    *size = pt->tab[flid * 2 + 1];
    return 1;
}

int adxf_hle(const char *name)
{
    if (!strncmp(name, "ADXF_LoadPartitionNw", 20)) {
        int ptid = (int)r[4] & (MAXPT - 1);
        part_t *pt = &parts[ptid];
        const char *fname = (const char *)M + (uint32_t)r[5];
        char alt[16];
        if (pt->tab) { free(pt->tab); pt->tab = 0; }
        {   /* diag PS3: volcado del nombre que construye el sprintf del juego */
            const unsigned char *u = (const unsigned char *)fname;
            plat_log("adxf: LoadPartitionNw pt=%d name@%08x = %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x %02x\n",
                     ptid, (uint32_t)r[5], u[0], u[1], u[2], u[3], u[4], u[5], u[6], u[7], u[8], u[9], u[10], u[11]);
            /* nombre vacio: el sprintf recompilado falla en PPU; se usa AFS0<ptid>.AFS */
            if (!u[0]) { snprintf(alt, sizeof alt, "AFS%02d.AFS", ptid); fname = alt; plat_log("adxf: nombre vacio, uso %s\n", alt); }
        }
        plat_file *f = open_afs(fname);
        if (!f) { ret(0); return 1; }
        uint8_t hdr[8];
        if (plat_file_read(f, hdr, 8) != 8) { plat_file_close(f); ret(0); return 1; }
        pt->count = le32(hdr + 4);
        if (pt->count > 1u << 20) { plat_file_close(f); ret(0); return 1; }
        pt->tab = malloc((size_t)pt->count * 8);
        if (!pt->tab || plat_file_read(f, pt->tab, (int)pt->count * 8) != (int)pt->count * 8) {
            free(pt->tab); pt->tab = 0; plat_file_close(f); ret(0); return 1;
        }
        /* el fichero esta en LE; en PS3 hay que pasar la tabla a orden host */
        for (uint32_t i = 0; i < pt->count; i++) {
            pt->tab[i * 2] = le32((const uint8_t *)&pt->tab[i * 2]);
            pt->tab[i * 2 + 1] = le32((const uint8_t *)&pt->tab[i * 2 + 1]);
        }
        snprintf(pt->name, sizeof pt->name, "%s", fname);
        pt->used = 1;
        plat_file_close(f);
        plat_log("adxf: particion %d %s con %u ficheros\n", ptid, pt->name, pt->count);
        ret(0);
        return 1;
    }
    if (!strcmp(name, "ADXF_GetPtStat")) {
        part_t *pt = &parts[(int)r[4] & (MAXPT - 1)];
        ret(pt->tab ? 3 : 4);
        return 1;
    }
    if (!strcmp(name, "ADXF_OpenAfs")) {
        int ptid = (int)r[4] & (MAXPT - 1), flid = (int)r[5];
        part_t *pt = &parts[ptid];
        if (getenv("CVS2_IO"))
            fprintf(stderr, "[adxf] open pt=%d fl=%d count=%u\n", ptid, flid, pt ? pt->count : 0);
        if (!pt->tab || flid < 0 || (uint32_t)flid >= pt->count) { ret(0); return 1; }
        adxf_t *h = newfh();
        if (!h) { ret(0); return 1; }
        /* el fichero de la particion se reabre por handle para poder leer */
        char b[64], p[96];
        base_name(pt->name, b, sizeof b);
        snprintf(p, sizeof p, "PS2/%s", b);
        h->f = plat_file_open(p, 0);
        if (!h->f) { h->used = 0; ret(0); return 1; }
        h->own = 1;
        h->ptid = ptid; h->flid = flid;
        h->base = pt->tab[flid * 2];
        h->size = pt->tab[flid * 2 + 1];
        h->pos = 0;
        ret((uint32_t)handle_of(h));
        plat_log("adxf: open(%d,%d) %u bytes\n", ptid, flid, h->size);
        return 1;
    }
    if (!strcmp(name, "ADXF_Open")) {
        const char *fname = (const char *)M + (uint32_t)r[4];
        adxf_t *h = newfh();
        if (!h) { ret(0); return 1; }
        h->f = plat_file_open(fname, 0);
        if (!h->f) { h->used = 0; ret(0); return 1; }
        h->own = 1;
        h->base = 0;
        h->size = (uint32_t)plat_file_size(h->f);
        ret((uint32_t)handle_of(h));
        return 1;
    }
    if (!strcmp(name, "ADXF_Close")) {
        adxf_t *h = of_handle((uint32_t)r[4]);
        if (h) { if (h->own && h->f) plat_file_close(h->f); h->used = 0; }
        ret(0);
        return 1;
    }
    if (!strcmp(name, "ADXF_GetFsizeSct")) {
        adxf_t *h = of_handle((uint32_t)r[4]);
        ret(h ? (h->size + 2047u) / 2048u : 0); return 1;
    }
    if (!strcmp(name, "ADXF_GetFsizeByte")) {
        adxf_t *h = of_handle((uint32_t)r[4]);
        ret(h ? h->size : 0); return 1;
    }
    if (!strcmp(name, "ADXF_GetStat")) {
        adxf_t *h = of_handle((uint32_t)r[4]);
        ret(h ? (uint32_t)h->stat : 4); return 1;
    }
    if (!strcmp(name, "ADXF_Tell")) {
        adxf_t *h = of_handle((uint32_t)r[4]);
        ret(h ? h->pos : 0); return 1;
    }
    if (!strcmp(name, "ADXF_Seek")) {
        adxf_t *h = of_handle((uint32_t)r[4]);
        int pos = (int)r[5], type = (int)r[6];
        if (!h) { ret(0); return 1; }
        int total = (int)((h->size + 2047u) / 2048u);
        if (type == 1) pos += (int)h->pos; else if (type == 2) pos += total;
        if (pos < 0) pos = 0;
        if (pos > total) pos = total;
        h->pos = (uint32_t)pos;
        ret((uint32_t)pos);
        return 1;
    }
    if (!strcmp(name, "ADXF_ReadNw")) {
        adxf_t *h = of_handle((uint32_t)r[4]);
        int nsct = (int)r[5];
        uint32_t buf = (uint32_t)r[6];
        plat_log("adxf: ReadNw h=%s pt=%d fl=%d pos=%u nsct=%d buf=%08x\n", h ? (h->f ? "ok" : "sinf") : "NULL",
                 h ? h->ptid : -1, h ? h->flid : -1, h ? h->pos : 0, nsct, buf);
        if (!h || !h->f) { ret(0); return 1; }
        int total = (int)((h->size + 2047u) / 2048u);
        if ((int)h->pos + nsct > total) nsct = total - (int)h->pos;
        if (nsct <= 0) { h->stat = 3; ret(0); return 1; }
        /* `off` es absoluto dentro del AFS (base + pos*2048) pero `h->size` es
         * el tamano del fichero: lo que queda por leer es size - pos*2048, no
         * size - off (restar la base dejaba longitudes negativas y no se leia
         * nada). */
        uint32_t rel = h->pos * 2048u;
        uint32_t want = (uint32_t)nsct * 2048u;
        uint32_t remain = (rel < h->size) ? h->size - rel : 0;
        uint32_t off = h->base + rel;
        int n = (int)(want > remain ? remain : want);
        if (n <= 0) { h->stat = 3; ret(0); return 1; }
        plat_file_seek(h->f, (long)off, 0);
        int got = plat_file_read(h->f, M + buf, n);
        if (getenv("CVS2_IO"))
            fprintf(stderr, "[adxf] read pt=%d fl=%d off=%u sct=%d buf=%08x n=%d got=%d\n",
                    h->ptid, h->flid, off, nsct, buf, n, got);
        plat_log("adxf: read got=%d de n=%d\n", got, n);
        if (got < 0) { h->stat = 4; ret(0); return 1; }
        h->pos += (uint32_t)nsct;
        h->stat = 3;
        ret((uint32_t)nsct);
        return 1;
    }
    if (!strcmp(name, "ADXF_GetNumReadSct")) {
        adxf_t *h = of_handle((uint32_t)r[4]);
        ret(h ? h->pos : 0); return 1;
    }
    if (!strcmp(name, "ADXF_Stop")) {
        adxf_t *h = of_handle((uint32_t)r[4]);
        if (h) h->stat = 1;
        ret(0); return 1;
    }
    if (!strncmp(name, "ADXF_", 5)) { ret(0); return 1; }
    return 0;
}
