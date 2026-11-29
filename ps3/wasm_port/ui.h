/* ui.h  A 640x480 ARGB canvas with text, boxes and images, in the CPU: what the start menu draws on (docs/PLAN-LAUNCHER-MENU.md). Portable. */
#ifndef UI_CANVAS_H
#define UI_CANVAS_H
#include <stdint.h>
#define UI_W 640            /* the logical canvas: what the menu's code lays out in */
#define UI_H 480
#define UI_S 2              /* the canvas is drawn at this multiple (sharp text and shapes), then scaled to the screen */
#define UI_PW (UI_W * UI_S)
#define UI_PH (UI_H * UI_S)
extern uint32_t ui_px[UI_PW * UI_PH];      /* the picture, UI_PW x UI_PH */
void ui_background(const uint32_t* src);   /* the whole canvas (UI_PW x UI_PH) from a picture: the menu's backdrop */
#define RGB(r, g, b) (0xFF000000u | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
#define RGBA(r, g, b, a) (((uint32_t)(a) << 24) | ((uint32_t)(r) << 16) | ((uint32_t)(g) << 8) | (uint32_t)(b))
void ui_clear(uint32_t c);
void ui_rect(int x, int y, int w, int h, uint32_t argb);          /* alpha-blended by the colour's alpha */
void ui_frame(int x, int y, int w, int h, int t, uint32_t argb);   /* an outline t pixels thick */
void ui_circle(int cx, int cy, int r, uint32_t argb, int filled);
/* text in UTF-8; big = 1 for the large face. x is the left edge (ui_text), the centre (ui_text_c) or the right edge (ui_text_r); y is the top of the line */
int ui_text(int x, int y, const char* s, uint32_t argb, int big);
void ui_text_c(int cx, int y, const char* s, uint32_t argb, int big);
void ui_text_r(int rx, int y, const char* s, uint32_t argb, int big);
int ui_width(const char* s, int big);
int ui_line_h(int big);
/* a 640x480 P6 image from a file into dst (UI_W*UI_H words); 0 = good */
int ui_load_ppm(const char* path, uint32_t* dst);
/* src (sw x sh) scaled into the box, averaging the pixels it covers */
void ui_image(const uint32_t* src, int sw, int sh, int x, int y, int w, int h);
#endif
