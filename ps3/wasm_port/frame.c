#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_SIMD
#include "stb_image.h"
#include "frame.h"

#define PX(r, g, b) (0xFF000000u | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))

/* original art: a red side and a blue side of slanted bands over a dark gradient, gold lines where the game's picture begins */
static void make_default(uint32_t* o, int w, int h) {
    int x, y, x0 = (w - h * 4 / 3) / 2;
    for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
        int left = x < w / 2, d = left ? x : w - 1 - x;                 /* distance from the screen's edge */
        int u = (d * 2 + (left ? y : h - y)) / 4, band = u / 28 & 1;    /* slanted bands, mirrored */
        int k = 100 - 55 * y / h;                                       /* darker toward the bottom */
        int r, g, b;
        if (left) { r = band ? 210 : 150; g = band ? 36 : 20; b = band ? 44 : 32; }
        else { r = band ? 30 : 18; g = band ? 90 : 60; b = band ? 205 : 150; }
        r = r * k / 100; g = g * k / 100; b = b * k / 100;
        if (x0 > 0) {                                                   /* the glow before the game's picture */
            int e = x < x0 ? x0 - x : x - (w - x0) + 1;
            if (e >= 0 && e < 40 && (x < x0 || x >= w - x0)) { int a = (40 - e) * 3; r += (255 - r) * a / 255 / 3; g += (214 - g) * a / 255 / 3; b += (90 - b) * a / 255 / 3; }
        }
        o[y * w + x] = PX(r > 255 ? 255 : r, g > 255 ? 255 : g, b > 255 ? 255 : b);
    }
    if (x0 > 2) for (y = 0; y < h; y++) for (x = 0; x < 3; x++) { o[y * w + x0 - 1 - x] = PX(255, 214, 90); o[y * w + w - x0 + x] = PX(255, 214, 90); }
}

static int load_png(uint32_t* o, int w, int h, const char* path) {
    FILE* f = fopen(path, "rb");
    long n;
    unsigned char *buf, *img;
    int iw, ih, comp, x, y;
    if (!f) return -1;
    fseek(f, 0, SEEK_END); n = ftell(f); fseek(f, 0, SEEK_SET);
    if (n <= 0 || n > (24 << 20)) { fclose(f); return -1; }
    buf = malloc((size_t)n);
    if (!buf) { fclose(f); return -1; }
    if (fread(buf, 1, (size_t)n, f) != (size_t)n) { free(buf); fclose(f); return -1; }
    fclose(f);
    img = stbi_load_from_memory(buf, (int)n, &iw, &ih, &comp, 4);
    free(buf);
    if (!img) return -1;
    if (iw > 8192 || ih > 8192) { stbi_image_free(img); return -1; }
    for (y = 0; y < h; y++) {
        int sy = y * ih / h;
        for (x = 0; x < w; x++) {
            const unsigned char* p = img + ((size_t)sy * iw + (size_t)(x * iw / w)) * 4;
            unsigned a = p[3];   /* over black */
            o[y * w + x] = PX(p[0] * a / 255, p[1] * a / 255, p[2] * a / 255);
        }
    }
    stbi_image_free(img);
    return 0;
}

int frame_build(uint32_t* out, int w, int h, int mode, const char* png_path) {
    if (mode == 2 && png_path && load_png(out, w, h, png_path) == 0) return 2;
    make_default(out, w, h);
    return 1;
}
