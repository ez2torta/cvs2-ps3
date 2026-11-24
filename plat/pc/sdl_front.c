/* Frontend SDL2 para PC: muestra el GS por software en una ventana 1280x720
 * (640x448 con barras negras, escalado lineal) y mapea el teclado al pad.
 * Se compila solo con scripts/build_sdl.sh (necesita libsdl2-dev).
 *
 *   flechas = cruceta   Z = X (cruz)   X = O (circulo)   A = cuadrado   S = triangulo
 *   Enter = Start       RShift/Backspace = Select   Q = L1   W = R1   Esc = salir
 *   Jugador 2: IJKL = cruceta, N = X, M = O, H = cuadrado, Y = triangulo, P = Start, U/O = L1/R1
 *   F = alterna velocidad libre / 60 fps
 */
#include <SDL2/SDL.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "gs_soft.h"

static SDL_Window *win;
static SDL_Renderer *ren;
static SDL_Texture *tex;
static uint8_t fb[640 * 448 * 3];
static int inited, dead, fast;
static uint64_t t_next;

uint32_t sdl_pad_keys(int port)
{
    const uint8_t *k;
    uint32_t m = 0;
    if (port > 1 || !inited) return 0;
    k = SDL_GetKeyboardState(NULL);
    if (port == 0) {
        if (k[SDL_SCANCODE_LEFT])  m |= 0x0080;
        if (k[SDL_SCANCODE_RIGHT]) m |= 0x0020;
        if (k[SDL_SCANCODE_UP])    m |= 0x0010;
        if (k[SDL_SCANCODE_DOWN])  m |= 0x0040;
        if (k[SDL_SCANCODE_Z])     m |= 0x4000;
        if (k[SDL_SCANCODE_X])     m |= 0x2000;
        if (k[SDL_SCANCODE_A])     m |= 0x8000;
        if (k[SDL_SCANCODE_S])     m |= 0x1000;
        if (k[SDL_SCANCODE_RETURN]) m |= 0x0008;
        if (k[SDL_SCANCODE_RSHIFT] || k[SDL_SCANCODE_BACKSPACE]) m |= 0x0001;
        if (k[SDL_SCANCODE_Q])     m |= 0x0400;
        if (k[SDL_SCANCODE_W])     m |= 0x0800;
    } else {                                    /* jugador 2 */
        if (k[SDL_SCANCODE_J]) m |= 0x0080;
        if (k[SDL_SCANCODE_L]) m |= 0x0020;
        if (k[SDL_SCANCODE_I]) m |= 0x0010;
        if (k[SDL_SCANCODE_K]) m |= 0x0040;
        if (k[SDL_SCANCODE_N]) m |= 0x4000;
        if (k[SDL_SCANCODE_M]) m |= 0x2000;
        if (k[SDL_SCANCODE_H]) m |= 0x8000;
        if (k[SDL_SCANCODE_Y]) m |= 0x1000;
        if (k[SDL_SCANCODE_P]) m |= 0x0008;
        if (k[SDL_SCANCODE_U]) m |= 0x0400;
        if (k[SDL_SCANCODE_O]) m |= 0x0800;
    }
    return m;
}

static void init(void)
{
    inited = 1;
    fast = getenv("CVS2_SDL_FAST") != NULL;
    if (SDL_Init(SDL_INIT_VIDEO) != 0) { fprintf(stderr, "sdl: %s\n", SDL_GetError()); dead = 1; return; }
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "linear");
    win = SDL_CreateWindow("CvS2 (GS por software)", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_RESIZABLE);
    ren = win ? SDL_CreateRenderer(win, -1, SDL_RENDERER_PRESENTVSYNC * 0) : NULL;
    if (!ren) { fprintf(stderr, "sdl: %s\n", SDL_GetError()); dead = 1; return; }
    SDL_RenderSetLogicalSize(ren, 640, 448);        /* centra y deja barras negras al reescalar */
    tex = SDL_CreateTexture(ren, SDL_PIXELFORMAT_RGB24, SDL_TEXTUREACCESS_STREAMING, 640, 448);
    t_next = SDL_GetPerformanceCounter();
}

void sdl_present(void)
{
    SDL_Event e;
    uint64_t now, per = SDL_GetPerformanceFrequency() / 60;
    if (!inited) init();
    if (dead) return;
    while (SDL_PollEvent(&e)) {
        if (e.type == SDL_QUIT || (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_ESCAPE)) exit(0);
        if (e.type == SDL_KEYDOWN && e.key.keysym.sym == SDLK_f) fast = !fast;
    }
    gsw_get_frame(fb);
    SDL_UpdateTexture(tex, NULL, fb, 640 * 3);
    SDL_SetRenderDrawColor(ren, 0, 0, 0, 255);
    SDL_RenderClear(ren);
    SDL_RenderCopy(ren, tex, NULL, NULL);
    SDL_RenderPresent(ren);
    if (!fast) {                                    /* 60 fps */
        t_next += per;
        now = SDL_GetPerformanceCounter();
        if (t_next > now) SDL_Delay((uint32_t)((t_next - now) * 1000 / SDL_GetPerformanceFrequency()));
        else if (now - t_next > per * 5) t_next = now;
    }
}
