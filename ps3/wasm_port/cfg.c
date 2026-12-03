#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include "cfg.h"

static char dir[200];
static IN_PROFILE custom[PROF_MAX_CUSTOM];
static int ncustom;

void cfg_set_dir(const char* d) { snprintf(dir, sizeof dir, "%s", d); }
void cfg_defaults(CFG* c) {
    memset(c, 0, sizeof *c);
    snprintf(c->profile[0], sizeof c->profile[0], "%s", in_factory(0)->name);
    snprintf(c->profile[1], sizeof c->profile[1], "%s", in_factory(0)->name);
    c->pad[0] = 0; c->pad[1] = 1;
    c->autoplay = 0; c->gputl = 1; c->snd_thread = 1; c->debug = 0; c->tr_ses = 0; c->tr_ch[0] = 16; c->tr_gr[0] = 5; c->tr_ch[1] = 12; c->tr_gr[1] = 0; c->tr_stage = 1; c->tr_ratio[0] = c->tr_ratio[1] = 3; c->tr_go = 0; c->tr_stats = 1; c->tr_dummy = c->tr_box = c->tr_read = c->tr_meter = c->tr_life = c->tr_gauge = c->tr_clock = 0; c->frame = 0; c->stretch = 0; c->scale2 = 0; c->out = 0;
}

void prof_clean_name(char* n) {
    char t[17];
    int i = 0, k;
    for (k = 0; n[k] && i < 16; k++) {
        unsigned char ch = (unsigned char)n[k];
        if (isalnum(ch) || ch == ' ' || ch == '-' || ch == '_' || ch == '.') t[i++] = (char)ch;
    }
    while (i > 0 && t[i - 1] == ' ') i--;
    t[i] = 0;
    for (k = 0; t[k] == ' '; k++) {}
    memmove(n, t + k, strlen(t + k) + 1);
}

static char* slurp(const char* name, long* len) {
    char path[300];
    FILE* f;
    char* b;
    long n;
    snprintf(path, sizeof path, "%s%s", dir, name);
    f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n < 0 || n > (1 << 20)) { fclose(f); return NULL; }
    b = malloc((size_t)n + 1);
    if (!b) { fclose(f); return NULL; }
    n = (long)fread(b, 1, (size_t)n, f);
    b[n] = 0; fclose(f);
    if (len) *len = n;
    return b;
}
/* the next line of a buffer, trimmed, or NULL */
static char* nextline(char** p) {
    char *s = *p, *e;
    if (!s || !*s) return NULL;
    e = strchr(s, '\n');
    if (e) { *e = 0; *p = e + 1; } else *p = s + strlen(s);
    e = s + strlen(s);
    while (e > s && (e[-1] == '\r' || e[-1] == ' ')) *--e = 0;
    while (*s == ' ') s++;
    return s;
}

void cfg_load(CFG* c) {
    char *buf, *p, *ln;
    cfg_defaults(c);
    buf = slurp("config.ini", NULL);
    if (buf) {
        p = buf;
        while ((ln = nextline(&p)) != NULL) {
            char* eq = strchr(ln, '=');
            const char* v;
            if (!eq || *ln == '#') continue;
            *eq = 0; v = eq + 1;
            if (!strcmp(ln, "p1.perfil")) snprintf(c->profile[0], sizeof c->profile[0], "%s", v);
            else if (!strcmp(ln, "p2.perfil")) snprintf(c->profile[1], sizeof c->profile[1], "%s", v);
            else if (!strcmp(ln, "p1.mando")) c->pad[0] = atoi(v);
            else if (!strcmp(ln, "p2.mando")) c->pad[1] = atoi(v);
            else if (!strcmp(ln, "autoplay")) c->autoplay = atoi(v) != 0;
            else if (!strcmp(ln, "modelos_rsx")) c->gputl = atoi(v) != 0;
            else if (!strcmp(ln, "sonido_hilo")) c->snd_thread = atoi(v) != 0;
            else if (!strcmp(ln, "depuracion")) c->debug = atoi(v) != 0;
            else if (!strcmp(ln, "entr_lectura")) c->tr_read = atoi(v) != 0;
            else if (!strcmp(ln, "entr_datos")) c->tr_stats = atoi(v) != 0;
            else if (!strcmp(ln, "entr_medidor")) c->tr_meter = atoi(v) != 0;
            else if (!strcmp(ln, "entr_cajas")) c->tr_box = atoi(v) != 0;
            else if (!strcmp(ln, "entr_dummy")) { int d = atoi(v); c->tr_dummy = d >= 0 && d <= 3 ? d : 0; }
            else if (!strcmp(ln, "entr_vida")) c->tr_life = atoi(v) != 0;
            else if (!strcmp(ln, "entr_super")) c->tr_gauge = atoi(v) != 0;
            else if (!strcmp(ln, "entr_reloj")) c->tr_clock = atoi(v) != 0;
            else if (!strcmp(ln, "ses_activa")) c->tr_ses = atoi(v) != 0;
            else if (!strcmp(ln, "ses_p1_personaje")) { int d = atoi(v); c->tr_ch[0] = d >= 0 && d < 48 ? d : 16; }
            else if (!strcmp(ln, "ses_p2_personaje")) { int d = atoi(v); c->tr_ch[1] = d >= 0 && d < 48 ? d : 12; }
            else if (!strcmp(ln, "ses_p1_groove")) { int d = atoi(v); c->tr_gr[0] = d >= 0 && d <= 5 ? d : 5; }
            else if (!strcmp(ln, "ses_p2_groove")) { int d = atoi(v); c->tr_gr[1] = d >= 0 && d <= 5 ? d : 0; }
            else if (!strcmp(ln, "ses_p1_ratio")) { int d = atoi(v); c->tr_ratio[0] = d >= 0 && d <= 3 ? d : 3; }
            else if (!strcmp(ln, "ses_p2_ratio")) { int d = atoi(v); c->tr_ratio[1] = d >= 0 && d <= 3 ? d : 3; }
            else if (!strcmp(ln, "ses_escenario")) { int d = atoi(v); c->tr_stage = d >= 0 && d <= 10 ? d : 1; }
            else if (!strcmp(ln, "resolucion_2x")) c->scale2 = atoi(v) != 0;
            else if (!strcmp(ln, "salida")) { int o = atoi(v); c->out = o >= 0 && o <= 3 ? o : 0; }
            else if (!strcmp(ln, "pantalla_estirada")) c->stretch = atoi(v) != 0;
            else if (!strcmp(ln, "marco")) c->frame = atoi(v) < 0 ? 0 : atoi(v) > 2 ? 2 : atoi(v);
        }
        free(buf);
    }
    if (c->pad[0] < 0 || c->pad[0] > 6) c->pad[0] = 0;
    if (c->pad[1] < 0 || c->pad[1] > 6) c->pad[1] = 1;
    /* the user's profiles: [Name] blocks of key=value */
    ncustom = 0;
    buf = slurp("perfiles.ini", NULL);
    if (buf) {
        IN_PROFILE* cur = NULL;
        p = buf;
        while ((ln = nextline(&p)) != NULL) {
            if (*ln == '[') {
                char* e = strchr(ln, ']');
                cur = NULL;
                if (e && ncustom < PROF_MAX_CUSTOM) {
                    *e = 0;
                    cur = &custom[ncustom];
                    memcpy(cur, in_factory(0), sizeof *cur);   /* what a key leaves out is the default */
                    snprintf(cur->name, sizeof cur->name, "%s", ln + 1);
                    prof_clean_name(cur->name);
                    if (cur->name[0] && prof_find(cur->name) < 0) ncustom++; else cur = NULL;
                }
            } else if (cur && strchr(ln, '=')) {
                char* eq = strchr(ln, '=');
                const char* v = eq + 1;
                *eq = 0;
                if (!strcmp(ln, "stick")) { int a = 0, b = 0; sscanf(v, "%d,%d", &a, &b); cur->stick_on[0] = a != 0; cur->stick_on[1] = b != 0; }
                else if (!strcmp(ln, "zona_muerta")) { int a = 40, b = 40; sscanf(v, "%d,%d", &a, &b); cur->deadzone[0] = (uint8_t)(a < 0 ? 0 : a > 90 ? 90 : a); cur->deadzone[1] = (uint8_t)(b < 0 ? 0 : b > 90 ? 90 : b); }
                else if (!strcmp(ln, "ocho_direcciones")) { int a = 1, b = 1; sscanf(v, "%d,%d", &a, &b); cur->eight_way[0] = a != 0; cur->eight_way[1] = b != 0; }
                else if (!strncmp(ln, "bind.", 5)) {
                    int pi = atoi(ln + 5); unsigned j = 0, h = 0;
                    if (pi >= 0 && pi < PI_COUNT && sscanf(v, "%x,%u", &j, &h) >= 1) { cur->bind[pi].jvs = (uint16_t)j; cur->bind[pi].hotkey = (uint8_t)(h < HK_COUNT ? h : 0); }
                }
                else if (!strncmp(ln, "combo.", 6)) {
                    int i = atoi(ln + 6), a, b, h, hold;
                    if (i >= 0 && i < IN_MAX_CHORDS && sscanf(v, "%d,%d,%d,%d", &a, &b, &h, &hold) == 4) {
                        cur->chord[i].a = (uint8_t)a; cur->chord[i].b = (uint8_t)b; cur->chord[i].hotkey = (uint8_t)(h < HK_COUNT ? h : 0); cur->chord[i].hold = (uint16_t)hold;
                        if (i >= cur->nchord) cur->nchord = (uint8_t)(i + 1);
                    }
                }
                else if (!strcmp(ln, "ncombos")) { int n = atoi(v); cur->nchord = (uint8_t)(n < 0 ? 0 : n > IN_MAX_CHORDS ? IN_MAX_CHORDS : n); }
            }
        }
        free(buf);
    }
}

int cfg_save(const CFG* c) {
    char path[300];
    FILE* f;
    int i, k;
    snprintf(path, sizeof path, "%sconfig.ini", dir);
    f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "# CvS2 Naomi para PS3: lo que guarda el menu de arranque\nversion=1\np1.perfil=%s\np2.perfil=%s\np1.mando=%d\np2.mando=%d\nautoplay=%d\nmodelos_rsx=%d\nsonido_hilo=%d\ndepuracion=%d\nmarco=%d\npantalla_estirada=%d\nresolucion_2x=%d\nsalida=%d\nentr_lectura=%d\nentr_medidor=%d\nentr_datos=%d\nentr_cajas=%d\nentr_dummy=%d\nentr_vida=%d\nentr_super=%d\nentr_reloj=%d\nses_activa=%d\nses_p1_personaje=%d\nses_p1_groove=%d\nses_p2_personaje=%d\nses_p2_groove=%d\nses_escenario=%d\nses_p1_ratio=%d\nses_p2_ratio=%d\n",
            c->profile[0], c->profile[1], c->pad[0], c->pad[1], c->autoplay, c->gputl, c->snd_thread, c->debug, c->frame, c->stretch, c->scale2, c->out, c->tr_read, c->tr_meter, c->tr_stats, c->tr_box, c->tr_dummy, c->tr_life, c->tr_gauge, c->tr_clock, c->tr_ses, c->tr_ch[0], c->tr_gr[0], c->tr_ch[1], c->tr_gr[1], c->tr_stage, c->tr_ratio[0], c->tr_ratio[1]);
    fclose(f);
    snprintf(path, sizeof path, "%sperfiles.ini", dir);
    f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "# perfiles de controles propios (se pueden editar a mano)\n");
    for (i = 0; i < ncustom; i++) {
        const IN_PROFILE* p = &custom[i];
        fprintf(f, "\n[%s]\nstick=%d,%d\nzona_muerta=%d,%d\nocho_direcciones=%d,%d\nncombos=%d\n", p->name, p->stick_on[0], p->stick_on[1], p->deadzone[0], p->deadzone[1], p->eight_way[0], p->eight_way[1], p->nchord);
        for (k = 0; k < PI_COUNT; k++) if (p->bind[k].jvs || p->bind[k].hotkey) fprintf(f, "bind.%d=%x,%u\n", k, p->bind[k].jvs, p->bind[k].hotkey);
        for (k = 0; k < p->nchord; k++) fprintf(f, "combo.%d=%d,%d,%d,%d\n", k, p->chord[k].a, p->chord[k].b, p->chord[k].hotkey, p->chord[k].hold);
    }
    fclose(f);
    return 0;
}

int prof_count(void) { return in_factory_count() + ncustom; }
int prof_is_factory(int i) { return i < in_factory_count(); }
int prof_get(int i, IN_PROFILE* out) {
    if (i < 0 || i >= prof_count()) return -1;
    *out = prof_is_factory(i) ? *in_factory(i) : custom[i - in_factory_count()];
    return 0;
}
int prof_find(const char* name) {
    int i;
    IN_PROFILE p;
    for (i = 0; i < prof_count(); i++) { prof_get(i, &p); if (!strcmp(p.name, name)) return i; }
    return -1;
}
int prof_save(const IN_PROFILE* p) {
    IN_PROFILE q = *p;
    int i, f = in_factory_count();
    prof_clean_name(q.name);
    if (!q.name[0]) return -1;
    i = prof_find(q.name);
    if (i >= 0 && prof_is_factory(i)) return -1;
    if (i < 0) { if (ncustom >= PROF_MAX_CUSTOM) return -1; i = f + ncustom++; }
    custom[i - f] = q;
    return i;
}
int prof_delete(int i) {
    int f = in_factory_count();
    if (i < f || i >= f + ncustom) return -1;
    memmove(&custom[i - f], &custom[i - f + 1], (size_t)(ncustom - (i - f) - 1) * sizeof custom[0]);
    ncustom--;
    return 0;
}
