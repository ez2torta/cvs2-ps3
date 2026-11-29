/*
 * rdx.h  The RSX back end's CPU half: reads the game's frame (rd.h's RD_FRAME, in the wasm module's memory) and makes
 * what the GPU draws: vertices, batches, textures. Portable C so that it runs on the PC too (a null GPU) and its
 * numbers can be checked there.
 */
#ifndef RDX_H
#define RDX_H
#include <stdint.h>

/* the words cvs2_rd_layout (wasm_host.c) fills: where things are in the wasm module's memory */
enum {
    L_FRAME, L_F_TRIS, L_F_NTRIS, L_F_STATES, L_F_NSTATES, L_F_BG, L_STATE_SIZE, L_TRI_SIZE, L_TRI_V,
    L_S_TEX, L_S_PALETTE, L_T_WIDTH, L_T_HEIGHT, L_T_FORMAT, L_T_TEXELS, L_T_SERIAL, L_T_LEVELS,
    L_PALETTE, L_FOG, L_RD_FRAME_PTR,
    /* the frame's models for the GPU (rd_gpu_tl): puts (a matrix each), groups and where their fields are */
    L_F_PUTS, L_F_NPUTS, L_F_GROUPS, L_F_NGROUPS, L_PUT_SIZE, L_GRP_SIZE, L_G_PUT, L_G_STATE, L_G_AT, L_G_MESH, L_G_KIND,
    L_G_FACE, L_G_L, L_G_AMBIENT, L_G_WLO, L_G_WHI, L_P_NEARW, L_WORDS
};

/* a vertex as the vertex program takes it: clip position (x, y, z, w), texture coordinates, base and offset colours */
typedef struct { float x, y, z, w, u, v; uint8_t r, g, b, a, or_, og, ob, oa; float ff; } RDX_VERT;   /* 36 bytes; colours are bytes in this order (the GPU reads them normalised); ff the fog factor */

/* what one batch needs of the pipeline */
typedef struct {
    uint32_t first, count;      /* vertices */
    uint8_t list, shading, has_tex, tex_alpha;
    uint8_t depth_func, zwrite, blend, src, dst;
    uint8_t bilinear, wrap_u, wrap_v, punch;     /* wrap: 0 repeat, 1 mirror, 2 clamp */
    uint8_t fog, offset, origin, is_group;
    int tex;                    /* index into the texture table, -1 none */
    /* is_group: a model the RSX turns and lights (RDX_GROUP f->groups[first]); count is 0 */
} RDX_BATCH;

/* a model for the GPU (rd_gpu_tl): the mesh the host keeps, its matrix and its light */
typedef struct {
    int mesh, kind;             /* kind: 0 unlit, 1 vertex colours, 2 lit */
    float face[4];              /* R G B A, 0 to 1 */
    float l[3], ambient;        /* the light in the model's space */
    float m[16];                /* the put's matrix: W, then x and y in pixels times W, by columns (see docs/PLAN-GPU-TL.md) */
} RDX_GROUP;
#define RDX_MAX_GROUPS 512

typedef struct {
    int w, h;
    uint32_t* texels;           /* ARGB, host memory (or the GPU's, when the allocator gives that) */
    uint32_t gpu_off;           /* the allocator's offset for it */
    uint32_t gen;               /* the arena generation it was made in */
    int arena;
    int fmt16;                  /* 0: texels are ARGB8; 1 A1R5G5B5, 2 R5G6B5, 3 A4R4G4B4: the GPU's own 16-bit words (RDX_NATIVE16) */
    int force_alpha;            /* the alpha channel reads as one */
} RDX_TEX;

typedef struct {
    uint32_t frames, tris_in[3], tris_out, dropped_cull, dropped_z, dropped_pool;
    uint32_t batches, verts, tex_new, tex_hit, tex_fail, states_fog, tris_fog, tris_offset, tris_flat;
    uint32_t flat_layers;
    float zlo, zhi, fog_tmax, fog_density;
    uint32_t fog_color;
    uint32_t fmt_count[8];
} RDX_STATS;


typedef struct {
    RDX_VERT* verts; uint32_t nverts, maxverts;
    RDX_BATCH* batches; uint32_t nbatches, maxbatches;
    RDX_TEX* tex; int ntex;
    uint32_t bg_color;          /* ARGB; the frame's background */
    int bg_plane;               /* 1: not a flat colour */
    RDX_VERT bgv[6];
    RDX_GROUP groups[RDX_MAX_GROUPS]; uint32_t ngroups;
    float depth_a, depth_c;     /* the depth of a model's vertex from its 1/w, in the vertex program: (e + m) * a + c, with 1/w = m * 2^e */
    RDX_STATS st;
} RDX_FRAME;

typedef struct {
    /* the texture arenas (by frame parity): memory for n bytes, 0 when full; the arena is flushed when it is next
       asked for at the start of its frame */
    void* (*alloc)(int arena, size_t bytes, uint32_t* off);
    void (*flush)(int arena);
    double (*ms)(void);         /* a clock in milliseconds, or NULL: the build's timing */
    uint32_t (*room)(int arena);    /* bytes left in the arena, or NULL: the arena is emptied before a frame that might not fit */
} RDX_HOST;

int rdx_init(const RDX_HOST* host, const uint32_t* layout);
/* mem: the wasm module's linear memory (little-endian) */
void rdx_build(const uint8_t* mem, RDX_FRAME* out, int arena);
const char* rdx_summary(const RDX_FRAME* f, char* buf, int n);
extern int rdx_nofog, rdx_novmx, rdx_selfcheck;
#endif
