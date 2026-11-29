/* frame.c on the PC: ./frame_shot out.ppm [mode] [png] */
#include <stdio.h>
#include <stdlib.h>
#include "frame.h"
int main(int argc, char** argv) {
    int w = 1280, h = 720, k, m;
    uint32_t* o = malloc((size_t)w * h * 4);
    FILE* f;
    m = frame_build(o, w, h, argc > 2 ? atoi(argv[2]) : 1, argc > 3 ? argv[3] : NULL);
    f = fopen(argv[1], "wb"); fprintf(f, "P6\n%d %d\n255\n", w, h);
    for (k = 0; k < w * h; k++) { unsigned char c[3] = { (unsigned char)(o[k] >> 16), (unsigned char)(o[k] >> 8), (unsigned char)o[k] }; fwrite(c, 1, 3, f); }
    fclose(f); printf("modo %d\n", m);
    return 0;
}
