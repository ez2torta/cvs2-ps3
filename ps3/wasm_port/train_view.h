/* train_view.h  What the training view draws: the readout strip (state, S/A/R, advantage bar, frame meter) into the ui canvas and the hitboxes into a
   640x480 ARGB layer. Portable: the PS3 app lays them over the game with the RSX; the x86 lab composes them over a captured picture (lab.inc.c), so
   the picture can be checked with no console. Needs ui.c and train.h. */
#ifndef TRAIN_VIEW_H
#define TRAIN_VIEW_H
#include "ui.h"
#include "train.h"
#define TRN_Y0 100      /* logical rows of the 480: under the game's life bars and clock (they end near row 95), over the heads */
#define TRN_TY (TRN_Y0 - 8)    /* the face draws its glyphs about 13 rows under the y given */
#define TRN_LH 16
#define TRN_MY (TRN_Y0 + 36)   /* the meter's rows */
#define TRN_DY(meter) ((meter) ? TRN_MY + 26 : TRN_Y0 + 48)   /* where the data table starts */

#define TV_BW 320   /* the hitbox layer is half the game's 640x480: a quarter of the pixels to draw and to copy into video memory */
#define TV_BH 240
static int tv_ylo = TV_BH, tv_yhi = -1;   /* rows touched by the boxes of the last tv_boxes: only these need clearing and uploading */
static void tv_box_rect(uint32_t* box_px, int x0, int y0, int x1, int y1, uint32_t line, uint32_t fill) {
    int x, y, t;
    x0 >>= 1; y0 >>= 1; x1 >>= 1; y1 >>= 1;   /* the game's 640x480 coordinates, on the half-size layer */
    if (x0 > x1) { x = x0; x0 = x1; x1 = x; }
    if (y0 > y1) { y = y0; y0 = y1; y1 = y; }
    if (x1 < 0 || y1 < 0 || x0 > TV_BW - 1 || y0 > TV_BH - 1) return;
    if (x0 < 0) x0 = 0; if (y0 < 0) y0 = 0; if (x1 > TV_BW - 1) x1 = TV_BW - 1; if (y1 > TV_BH - 1) y1 = TV_BH - 1;
    if (y0 < tv_ylo) tv_ylo = y0; if (y1 > tv_yhi) tv_yhi = y1;
    if (fill) for (y = y0; y <= y1; y++) for (x = x0; x <= x1; x++) box_px[y * TV_BW + x] = fill;
    for (t = 0; t < 1; t++) {
        for (x = x0; x <= x1; x++) { if (y0 + t <= y1) box_px[(y0 + t) * TV_BW + x] = line; if (y1 - t >= y0) box_px[(y1 - t) * TV_BW + x] = line; }
        for (y = y0; y <= y1; y++) { if (x0 + t <= x1) box_px[y * TV_BW + x0 + t] = line; if (x1 - t >= x0) box_px[y * TV_BW + x1 - t] = line; }
    }
}
/* hb: n boxes of six little-endian int16 (cvs2_hitbox_ptr's) into box_px (TV_BW x TV_BH ARGB, cleared here) */
static void tv_boxes(uint32_t* box_px, const uint8_t* hb, int n) {
    static const uint32_t* last_px; static int plo = 0, phi = TV_BH - 1;   /* the rows the previous call drew (all of them for a buffer not seen before) */
    int k;
    if (box_px != last_px) { plo = 0; phi = TV_BH - 1; last_px = box_px; }
    memset(box_px + plo * TV_BW, 0, (size_t)(phi - plo + 1) * TV_BW * 4u);
    tv_ylo = TV_BH; tv_yhi = -1;
    for (k = 0; k < n; k++) {
        int v[6], q;
        for (q = 0; q < 6; q++) v[q] = (int16_t)(hb[(k * 6 + q) * 2] | (hb[(k * 6 + q) * 2 + 1] << 8));
        if (v[4] == 1) tv_box_rect(box_px, v[0], v[1], v[2], v[3], RGBA(255, 50, 50, 255), RGBA(255, 40, 40, 110));
        else if (v[4] == 0) tv_box_rect(box_px, v[0], v[1], v[2], v[3], RGBA(70, 150, 255, 230), RGBA(60, 140, 255, 45));
        else tv_box_rect(box_px, v[0], v[1], v[2], v[3], RGBA(80, 255, 80, 200), 0);
    }
    if (tv_ylo > tv_yhi) { plo = TV_BH; phi = -1; } else { plo = tv_ylo; phi = tv_yhi; }
}
/* the strip into ui_px rows TRN_Y0..*y1 (logical); returns where it starts in ui_px (UI_PW wide, alpha set from the brightness) */
static uint32_t* tv_strip(const TRAIN* T, int read, int meter, int stats, int* y1_out) {
    static const uint32_t col[] = { RGB(46, 46, 52), RGB(70, 210, 90), RGB(235, 60, 60), RGB(70, 120, 240), RGB(245, 215, 60), RGB(245, 140, 40), RGB(150, 150, 160), RGB(190, 90, 200) };
    char tx[5][64]; int i, j, y1 = meter ? TRN_MY + 22 : TRN_Y0 + 44;
    if (stats) y1 = TRN_DY(meter) + TRAIN_ROWS * 16 + 8;
    uint32_t* p = ui_px + (size_t)TRN_Y0 * UI_S * UI_PW;
    train_text(T, tx);
    {   /* the panel is already its final pixel (black, alpha 90): untouched pixels then need no work in the alpha pass below */
        uint64_t* q = (uint64_t*)p; size_t n = (size_t)(y1 - TRN_Y0) * UI_S * UI_PW / 2, k;
        for (k = 0; k < n; k++) q[k] = 0x5A0000005A000000ull;
    }
    if (read && T->adv_valid) {   /* the advantage as a bar from the middle: green to P1's side when P1 is ahead, red to P2's; 6 pixels a frame, 20 at most */
        int adv = T->adv > 20 ? 20 : T->adv < -20 ? -20 : T->adv, wpx = (adv < 0 ? -adv : adv) * 6;
        ui_rect(200, TRN_TY + TRN_LH + 14, 240, 8, RGB(40, 40, 46));
        if (wpx) ui_rect(adv > 0 ? 320 - wpx : 320, TRN_TY + TRN_LH + 14, wpx, 8, adv > 0 ? RGB(70, 220, 100) : RGB(235, 70, 70));
        ui_rect(319, TRN_TY + TRN_LH + 11, 2, 14, RGB(255, 255, 255));
    }
    if (read) {
        ui_text(8, TRN_TY, tx[0], RGB(255, 230, 120), 0);
        ui_text(8, TRN_TY + TRN_LH, tx[1], RGB(255, 255, 255), 0);
        ui_text_r(UI_W - 8, TRN_TY, tx[2], RGB(255, 230, 120), 0);
        ui_text_r(UI_W - 8, TRN_TY + TRN_LH, tx[3], RGB(255, 255, 255), 0);
        ui_text_c(UI_W / 2, TRN_TY, tx[4], RGB(120, 255, 160), 0);
    }
    if (meter) {
        for (i = 0; i < 2; i++) {
            ui_text(2, TRN_MY + i * 10 - 12, i ? "2" : "1", RGB(200, 200, 200), 0);
            for (j = 0; j < TRAIN_HIST; j++) ui_rect(50 + j * 9, TRN_MY + i * 10, 8, 8, col[T->hist[i][j]]);
        }
    }
    if (stats) {   /* a column per player: the row's name in the middle, P1's value left of it, P2's right */
        char a[TRAIN_ROWS][32], b2[TRAIN_ROWS][32]; int ty = TRN_DY(meter);
        train_table(T, 0, a); train_table(T, 1, b2);
        for (i = 0; i < TRAIN_ROWS; i++) {
            int yy = ty - 6 + i * 16;
            ui_text_c(UI_W / 2, yy - 4, train_row_names[i], RGB(150, 190, 255), 0);
            ui_text(8, yy - 4, a[i], RGB(255, 255, 255), 0); ui_text_r(UI_W - 8, yy - 4, b2[i], RGB(255, 255, 255), 0);
        }
    }
    /* alpha from the brightness: the black panel becomes a faint shade, the text and boxes stay solid */
    for (j = 0; j < (y1 - TRN_Y0) * UI_S * UI_PW; j++) {
        uint32_t c = p[j], r, g, b, al;
        if (c == 0x5A000000u) continue;
        r = (c >> 16) & 255; g = (c >> 8) & 255; b = c & 255; al = r > g ? r : g;
        if (b > al) al = b;
        al = al < 90 ? 90 : al;
        p[j] = (al << 24) | (c & 0xFFFFFFu);
    }
    *y1_out = y1;
    return p;
}
#endif
