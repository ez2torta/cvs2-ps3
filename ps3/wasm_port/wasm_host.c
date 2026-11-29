/*
 * wasm_host.c  The front end of the wasm build (F1): what port/sdl does on the PC, with no window and no sound.
 * Compiled into the module; the embedder (a wasm2c harness) drives it through the exports below and answers the
 * few imports (host_rom_read, the coroutines, and WASI).
 */
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "naomi_host.h"
#include "naomi_input.h"
#include "rd.h"
#include "rd_list.h"
#include "snd.h"
#include <stddef.h>

#define EXPORT(n) __attribute__((export_name(n)))
#define IMPORT(n) __attribute__((import_module("env"), import_name(n)))

#define RD_WIDTH_PX 640
#define RD_HEIGHT_PX 480

static HOST_INPUT input;
static uint32_t shot_fb[RD_WIDTH_PX * RD_HEIGHT_PX] __attribute__((aligned(16)));
static unsigned frames;

const HOST_INPUT* host_input(void) {
    return &input;
}
void host_keep_program(const HOST_PROGRAM* program) {
    (void)program;
}
void* host_keep_block(size_t size) {
    return calloc(1, size);
}
void host_present(void) {
}
const char* host_save_path(const char* name) {
    return name;
}
void* host_try_malloc(size_t bytes) {
    return malloc(bytes);
}
void* host_try_calloc(size_t n, size_t size) {
    return calloc(n, size);
}
int sdl_save_later(const char* name, const void* data, int size) {
    (void)name; (void)data; (void)size;
    return 0;   /* host_save_file does it */
}
/* the clock the game reads follows the frames, so a run is the same every time */
clock_t clock(void) {
    return (clock_t)frames * snd_base_us();
}

IMPORT("host_rom_read") extern int host_rom_read(uint32_t offset, void* dst, uint32_t size);
IMPORT("host_rom_size") extern uint32_t host_rom_size(void);

static int reader_open(const char* path) {
    (void)path;
    return 1;
}
static int reader_read(uint32_t block, uint32_t last, void* dst) {
    (void)last;
    return host_rom_read(block << 16, dst, 1u << 16);
}
static void reader_missed(uint32_t block, uint32_t last) {
    (void)block; (void)last;
}
static void reader_close(void) {
}
static const NAOMI_ROM_READER reader = { reader_open, reader_read, reader_missed, reader_close };

EXPORT("cvs2_init") int cvs2_init(void) {
    if (!naomi_map_ram()) {
        return -1;
    }
    host_freeplay = 1;      /* the native runs of the reference used CVS2_FREEPLAY=1 */
    host_divzero_install();
    /* the ROM cache: on the PC it keeps every block read, up to the whole image (152 MB), which here grows the module's
       memory until the PS3 can't (docs/PLAN-OPTIM-PPU.md, step 0). 32 MB, the least recently used let go past it */
    naomi_rom_cache_bytes = 32u << 20;
    naomi_rom_set_reader(&reader);
    rd_begin_frame();
    return naomi_init(&arc_program, "rom") ? 0 : -2;
}

EXPORT("cvs2_input") void cvs2_input(uint32_t p1, uint32_t p2, int coin, int test) {
    input.player[0] = p1;
    input.player[1] = p2;
    input.coin = coin;
    input.test = test;
}

/* one frame. mode bit 0: the frame's picture is drawn by rd_soft into the buffer cvs2_fb gives; bit 1: the frame's
   lists are kept for the embedder to read (cvs2_rd_layout says where), until it calls cvs2_rd_begin */
/* the game's frames a second, in thousandths (59790 = the arcade board's 59.79): each frame's sound and the game's timer
   are 1/rate long, as port/sdl does with cvs2.cfg's rate. 0 leaves the default (59.94) */
static int rate_milli;
/* the library's models drop the triangles wholly past a side of the screen before lighting them (rd.h's rd_cull_early):
   the PSP's back end sets it; the picture is the same, the triangles that gave no pixels never made */
EXPORT("cvs2_set_cull_early") void cvs2_set_cull_early(int on) {
    rd_cull_early = on;
}

/* models the back end turns and lights (rd.h's rd_gpu_tl): for now only counted, to see how much of the game's work it would
   take away (docs/PLAN-GPU-TL.md); the meshes are kept by the host once it draws them */
static int gpu_made, gpu_freed;
static uint32_t gpu_groups, gpu_tris, gpu_max, gpu_frames;
static uint16_t gpu_ntri[4096];
/* the host keeps the meshes (it copies the data now: the library's buffer is used again) */
IMPORT("host_gpu_mesh_make") extern int host_gpu_mesh_make(const NL_MESH* m);
IMPORT("host_gpu_mesh_free") extern void host_gpu_mesh_free(int id);
IMPORT("host_gpu_mesh_room") extern uint32_t host_gpu_mesh_room(void);
int __wrap_rd_gpu_mesh_make(const NL_MESH* m) {
    int id = host_gpu_mesh_make(m);
    if (id >= 0 && id < 4096) {
        gpu_ntri[id] = (uint16_t)m->ntri;
        gpu_made++;
    }
    return id;
}
void __wrap_rd_gpu_mesh_free(int id) {
    host_gpu_mesh_free(id);
    gpu_freed++;
}
uint32_t __wrap_rd_gpu_mesh_room(void) {
    return host_gpu_mesh_room();
}
EXPORT("cvs2_set_gpu_tl") void cvs2_set_gpu_tl(int on) {
    rd_gpu_tl = on;
    rd_gpu_tl_nearclip = on;
}
EXPORT("cvs2_gpu_stats") void cvs2_gpu_stats(uint32_t* o) {
    o[0] = (uint32_t)gpu_made; o[1] = (uint32_t)gpu_freed; o[2] = gpu_groups; o[3] = gpu_tris; o[4] = gpu_max; o[5] = gpu_frames;
}

EXPORT("cvs2_set_rate") void cvs2_set_rate(int milli) {
    rate_milli = milli;
    if (milli > 0) {
        snd_set_rate(milli / 1000.0);
    }
}

EXPORT("cvs2_frame") int cvs2_frame(int mode) {
    if (rate_milli > 0 && snd_base_us() != (uint32_t)(1000000000.0 / rate_milli + 0.5)) {
        snd_set_rate(rate_milli / 1000.0);      /* a restart (the test menu and back) puts the sound's statics back */
    }
    naomi_run_frame();
    frames++;
    if (rd_gpu_tl) {
        int i;
        for (i = 0; i < rd_frame->ngroups; i++) {
            int id = rd_frame->groups[i].g.mesh;
            gpu_tris += id >= 0 && id < 4096 ? gpu_ntri[id] : 0;
        }
        gpu_groups += (uint32_t)rd_frame->ngroups;
        if ((uint32_t)rd_frame->ngroups > gpu_max) gpu_max = (uint32_t)rd_frame->ngroups;
        gpu_frames++;
    }
    if (mode & 1) {
        rd_end_frame(shot_fb, RD_WIDTH_PX);
    }
    if (!(mode & 2)) {
        rd_begin_frame();
    }
    return naomi_jump() != NULL;
}

EXPORT("cvs2_rd_begin") void cvs2_rd_begin(void) {
    rd_begin_frame();
}

/* where rd.h's frame is, for a back end outside the module (rdx.h's L_*) */
EXPORT("cvs2_rd_layout") void cvs2_rd_layout(uint32_t* o) {
    RD_FRAME* f = rd_frame;
    RD_STATE* st = f->states;
    RD_TEXTURE t;
    o[0] = (uint32_t)(uintptr_t)f;
    o[1] = offsetof(RD_FRAME, tris);
    o[2] = offsetof(RD_FRAME, ntris);
    o[3] = offsetof(RD_FRAME, states);
    o[4] = offsetof(RD_FRAME, nstates);
    o[5] = offsetof(RD_FRAME, background);
    o[6] = sizeof(RD_STATE);
    o[7] = sizeof(RD_TRI);
    o[8] = offsetof(RD_TRI, v);
    o[9] = offsetof(RD_STATE, tex);
    o[10] = offsetof(RD_STATE, palette);
    o[11] = offsetof(RD_TEXTURE, width);
    o[12] = offsetof(RD_TEXTURE, height);
    o[13] = offsetof(RD_TEXTURE, format);
    o[14] = offsetof(RD_TEXTURE, texels);
    o[15] = offsetof(RD_TEXTURE, serial);
    o[16] = offsetof(RD_TEXTURE, levels);
    o[17] = (uint32_t)(uintptr_t)rd_palette;
    o[18] = (uint32_t)(uintptr_t)&rd_fog;
    o[19] = (uint32_t)(uintptr_t)&rd_frame;
    o[20] = offsetof(RD_FRAME, puts);
    o[21] = offsetof(RD_FRAME, nputs);
    o[22] = offsetof(RD_FRAME, groups);
    o[23] = offsetof(RD_FRAME, ngroups);
    o[24] = sizeof(RD_GPU_PUT);
    o[25] = sizeof(RD_GPU_DRAW);
    o[26] = offsetof(RD_GPU_DRAW, put);
    o[27] = offsetof(RD_GPU_DRAW, state);
    o[28] = offsetof(RD_GPU_DRAW, at);
    o[29] = offsetof(RD_GPU_DRAW, g) + offsetof(RD_GPU_GROUP, mesh);
    o[30] = offsetof(RD_GPU_DRAW, g) + offsetof(RD_GPU_GROUP, kind);
    o[31] = offsetof(RD_GPU_DRAW, g) + offsetof(RD_GPU_GROUP, face);
    o[32] = offsetof(RD_GPU_DRAW, g) + offsetof(RD_GPU_GROUP, l);
    o[33] = offsetof(RD_GPU_DRAW, g) + offsetof(RD_GPU_GROUP, ambient);
    o[34] = offsetof(RD_GPU_DRAW, g) + offsetof(RD_GPU_GROUP, wlo);
    o[35] = offsetof(RD_GPU_DRAW, g) + offsetof(RD_GPU_GROUP, whi);
    o[36] = offsetof(RD_GPU_PUT, near_w);
    (void)st; (void)t;
}

/* the sound's frame (about 736 stereo samples at 44100 Hz, 16 bits, little-endian in the module's memory): the count,
   and where, once a frame after cvs2_frame */
static const int16_t* snd_out;
EXPORT("cvs2_snd_frame") int cvs2_snd_frame(void) {
    snd_out = NULL;
    return snd_frame(&snd_out);
}
EXPORT("cvs2_snd_ptr") const int16_t* cvs2_snd_ptr(void) {
    return snd_out;
}

EXPORT("cvs2_fb") uint32_t* cvs2_fb(void) {
    return shot_fb;
}
