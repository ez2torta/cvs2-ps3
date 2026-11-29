#include <stdio.h>
#include <string.h>
#include "ui.h"
#include "font_data.h"

uint32_t ui_px[UI_PW * UI_PH];

void ui_clear(uint32_t c) { int i; for (i = 0; i < UI_PW * UI_PH; i++) ui_px[i] = c; }
void ui_background(const uint32_t* src) { memcpy(ui_px, src, sizeof ui_px); }
static inline uint32_t mix(uint32_t d, uint32_t s, unsigned a) {   /* s over d, a 0..255 */
    unsigned ia = 255 - a;
    unsigned r = (((s >> 16) & 255) * a + ((d >> 16) & 255) * ia) / 255;
    unsigned g = (((s >> 8) & 255) * a + ((d >> 8) & 255) * ia) / 255;
    unsigned b = ((s & 255) * a + (d & 255) * ia) / 255;
    return 0xFF000000u | r << 16 | g << 8 | b;
}
void ui_rect(int x, int y, int w, int h, uint32_t c) {
    int i, j, x1 = (x + w) * UI_S, y1 = (y + h) * UI_S;
    unsigned a = c >> 24;
    x *= UI_S; y *= UI_S;
    if (x < 0) x = 0; if (y < 0) y = 0; if (x1 > UI_PW) x1 = UI_PW; if (y1 > UI_PH) y1 = UI_PH;
    for (j = y; j < y1; j++) for (i = x; i < x1; i++) ui_px[j * UI_PW + i] = a == 255 ? c : mix(ui_px[j * UI_PW + i], c, a);
}
void ui_frame(int x, int y, int w, int h, int t, uint32_t c) {
    ui_rect(x, y, w, t, c); ui_rect(x, y + h - t, w, t, c); ui_rect(x, y, t, h, c); ui_rect(x + w - t, y, t, h, c);
}
void ui_circle(int cx, int cy, int r, uint32_t c, int filled) {
    int x, y, R = r * UI_S, ri = (r - 1) * UI_S;
    unsigned a = c >> 24;
    cx *= UI_S; cy *= UI_S;
    for (y = -R; y <= R; y++) for (x = -R; x <= R; x++) {
        int d = x * x + y * y, px = cx + x, py = cy + y;
        if (px < 0 || py < 0 || px >= UI_PW || py >= UI_PH) continue;
        if (filled ? d <= R * R : (d <= R * R && d >= ri * ri)) ui_px[py * UI_PW + px] = a == 255 ? c : mix(ui_px[py * UI_PW + px], c, a);
    }
}

static const FGLYPH* find(int big, unsigned code) {
    const FGLYPH* g = big ? font_big_g : font_small_g;
    int n = big ? (int)(sizeof font_big_g / sizeof *font_big_g) : (int)(sizeof font_small_g / sizeof *font_small_g), i;
    for (i = 0; i < n; i++) if (g[i].code == code) return &g[i];
    return code == '?' ? NULL : find(big, '?');
}
static unsigned next_code(const char** s) {
    const unsigned char* p = (const unsigned char*)*s;
    unsigned c = *p;
    if (c < 0x80) { *s += 1; return c; }
    if ((c & 0xE0) == 0xC0 && p[1]) { *s += 2; return (c & 31) << 6 | (p[1] & 63); }
    if ((c & 0xF0) == 0xE0 && p[1] && p[2]) { *s += 3; return (c & 15) << 12 | (p[1] & 63) << 6 | (p[2] & 63); }
    *s += 1; return '?';
}
int ui_line_h(int big) { return (big ? FONT_BIG_LINE : FONT_SMALL_LINE) / UI_S; }
int ui_width(const char* s, int big) {
    int w = 0;
    while (*s) { const FGLYPH* g = find(big, next_code(&s)); if (g) w += g->adv; }
    return (w + UI_S / 2) / UI_S;
}
int ui_text(int x, int y, const char* s, uint32_t c, int big) {
    int base = y * UI_S + (big ? FONT_BIG_ASC : FONT_SMALL_ASC);
    x *= UI_S;
    const uint8_t* d = big ? font_big_d : font_small_d;
    while (*s) {
        const FGLYPH* g = find(big, next_code(&s));
        int i, j;
        if (!g) continue;
        for (j = 0; j < g->h; j++) {
            int py = base + g->yo + j;
            if (py < 0 || py >= UI_PH) continue;
            for (i = 0; i < g->w; i++) {
                int px = x + g->xo + i;
                unsigned a = d[g->off + j * g->w + i] * (c >> 24) / 255;
                if (px < 0 || px >= UI_PW || !a) continue;
                ui_px[py * UI_PW + px] = mix(ui_px[py * UI_PW + px], c, a);
            }
        }
        x += g->adv;
    }
    return x / UI_S;
}
void ui_text_c(int cx, int y, const char* s, uint32_t c, int big) { ui_text(cx - ui_width(s, big) / 2, y, s, c, big); }
void ui_text_r(int rx, int y, const char* s, uint32_t c, int big) { ui_text(rx - ui_width(s, big), y, s, c, big); }

int ui_load_ppm(const char* path, uint32_t* dst) {
    FILE* f = fopen(path, "rb");
    int w, h, mx, i;
    static uint8_t row[UI_W * 3];
    if (!f) return -1;
    if (fscanf(f, "P6 %d %d %d", &w, &h, &mx) != 3 || w != UI_W || h != UI_H || mx != 255) { fclose(f); return -2; }
    fgetc(f);
    for (i = 0; i < UI_H; i++) {
        int k;
        if (fread(row, 1, sizeof row, f) != sizeof row) { fclose(f); return -3; }
        for (k = 0; k < UI_W; k++) dst[i * UI_W + k] = RGB(row[k * 3], row[k * 3 + 1], row[k * 3 + 2]);
    }
    fclose(f);
    return 0;
}
void ui_image(const uint32_t* src, int sw, int sh, int lx, int ly, int lw, int lh) {
    int i, j, x = lx * UI_S, y = ly * UI_S, w = lw * UI_S, h = lh * UI_S;
    for (j = 0; j < h; j++) {
        int y0 = j * sh / h, y1 = (j + 1) * sh / h; if (y1 <= y0) y1 = y0 + 1;
        for (i = 0; i < w; i++) {
            int x0 = i * sw / w, x1 = (i + 1) * sw / w, a, b, n = 0;
            unsigned r = 0, g = 0, bl = 0;
            if (x1 <= x0) x1 = x0 + 1;
            for (b = y0; b < y1 && b < sh; b++) for (a = x0; a < x1 && a < sw; a++) { uint32_t p = src[b * sw + a]; r += p >> 16 & 255; g += p >> 8 & 255; bl += p & 255; n++; }
            if (n && x + i >= 0 && x + i < UI_PW && y + j >= 0 && y + j < UI_PH) ui_px[(y + j) * UI_PW + x + i] = RGB(r / n, g / n, bl / n);
        }
    }
}
