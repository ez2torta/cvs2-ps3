/* frame.h  The side frame: what fills the bars beside the game's 4:3 picture on a 16:9 screen (optional; docs/PLAN-LAUNCHER-MENU.md).
   Mode 1 is original art made here (no Capcom or SNK images); mode 2 is the user's marco.png (any size, scaled to the screen). Portable. */
#ifndef FRAME_H
#define FRAME_H
#include <stdint.h>
/* fills out (w*h ARGB) for the display; returns the mode really used (2 falls back to 1 if the PNG can't be read) */
int frame_build(uint32_t* out, int w, int h, int mode, const char* png_path);
#endif
