/* Prueba minima de RSX (PSL1GHT): un cuadrado con textura de damas y color por vertice, con shaders
 * escritos en ensamblador NV40 (ps3/rsxtest, cgcomp -a).  Valida la cadena de compilacion de
 * shaders, el dibujado y el flip, para usarla despues en el backend RSX de la GS. */
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <malloc.h>
#include <unistd.h>
#include <sysutil/video.h>
#include <rsx/rsx.h>
#include <lv2/process.h>
#include <sys/file.h>
#include <lv2/sysfs.h>

#include "tri_vp.h"
#include "tri_fp.h"

#define HOST_SIZE (32u * 1024 * 1024)
#define CB_SIZE   0x100000

typedef struct { float x, y, z, w, r, g, b, a, u, v; } vert_t;

static gcmContextData *ctx;
static u32 W, H, pitch;
static u32 *cbuf[2]; static u32 coff[2];
static u32 *zbuf; static u32 zoff;
static FILE *logf;

static void say(const char *m)
{
    static int first = 1;
    s32 fd;
    u64 wr;
    char line[256];
    int n = snprintf(line, sizeof line, "%s\n", m);
    if (sysLv2FsOpen("/dev_hdd0/game/CVS2BEN01/USRDIR/rsxtest.txt",
                     SYS_O_WRONLY | SYS_O_CREAT | (first ? SYS_O_TRUNC : SYS_O_APPEND), &fd, 0666, NULL, 0) == 0) {
        sysLv2FsWrite(fd, line, (u64)n, &wr);
        sysLv2FsClose(fd);
    }
    first = 0;
    printf("%s", line);
}

static void flip(int id)
{
    static int first = 1;
    if (!first) { while (gcmGetFlipStatus() != 0) usleep(200); }
    first = 0;
    gcmResetFlipStatus();
    gcmSetFlip(ctx, (u8)id);
    rsxFlushBuffer(ctx);
    gcmSetWaitFlip(ctx);
}

int main(void)
{
    void *host = memalign(1024 * 1024, HOST_SIZE);
    videoState st; videoResolution res; videoConfiguration vc;
    rsxProgramConst *dummy;
    (void)dummy; (void)logf;
    say("rsxtest: inicio");
    if (!host || rsxInit(&ctx, CB_SIZE, HOST_SIZE, host) != 0) { say("rsxInit fallo"); return 1; }
    if (videoGetState(0, 0, &st) != 0 || st.state != 0) { say("sin video"); return 1; }
    videoGetResolution(VIDEO_RESOLUTION_480, &res);
    memset(&vc, 0, sizeof vc);
    vc.resolution = VIDEO_RESOLUTION_480; vc.format = VIDEO_BUFFER_FORMAT_XRGB;
    vc.pitch = res.width * 4; vc.aspect = VIDEO_ASPECT_AUTO;
    if (videoConfigure(0, &vc, NULL, 0) != 0) { say("videoConfigure fallo"); return 1; }
    W = res.width; H = res.height; pitch = W * 4;
    gcmSetFlipMode(GCM_FLIP_VSYNC);
    for (int i = 0; i < 2; i++) {
        cbuf[i] = rsxMemalign(64, pitch * H);
        rsxAddressToOffset(cbuf[i], &coff[i]);
        gcmSetDisplayBuffer(i, coff[i], pitch, W, H);
    }
    zbuf = rsxMemalign(64, W * H * 4);
    rsxAddressToOffset(zbuf, &zoff);
    gcmResetFlipStatus();

    /* programas */
    rsxVertexProgram *vpo = (rsxVertexProgram *)tri_vp_vpo;
    rsxFragmentProgram *fpo = (rsxFragmentProgram *)tri_fp_fpo;
    void *vp_ucode, *fp_ucode; u32 vp_size, fp_size;
    rsxVertexProgramGetUCode(vpo, &vp_ucode, &vp_size);
    rsxFragmentProgramGetUCode(fpo, &fp_ucode, &fp_size);
    void *fp_buf = rsxMemalign(128, fp_size);
    memcpy(fp_buf, fp_ucode, fp_size);
    u32 fp_off; rsxAddressToOffset(fp_buf, &fp_off);

    /* textura 64x64 de damas */
    u32 *tex = rsxMemalign(128, 64 * 64 * 4); u32 tex_off;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++)
        tex[y * 64 + x] = (((x >> 3) ^ (y >> 3)) & 1) ? 0xffffffffu : 0xff202020u;   /* A8R8G8B8 */
    rsxAddressToOffset(tex, &tex_off);

    /* cuadrado en coordenadas de recorte (dos triangulos) */
    vert_t *vb = rsxMemalign(128, sizeof(vert_t) * 6); u32 vb_off;
    vert_t q[4] = {
        { -0.5f, -0.5f, 0.f, 1.f, 1.f, 0.2f, 0.2f, 1.f, 0.f, 1.f },
        {  0.5f, -0.5f, 0.f, 1.f, 0.2f, 1.f, 0.2f, 1.f, 1.f, 1.f },
        {  0.5f,  0.5f, 0.f, 1.f, 0.2f, 0.2f, 1.f, 1.f, 1.f, 0.f },
        { -0.5f,  0.5f, 0.f, 1.f, 1.f, 1.f, 0.2f, 1.f, 0.f, 0.f } };
    vb[0] = q[0]; vb[1] = q[1]; vb[2] = q[2]; vb[3] = q[0]; vb[4] = q[2]; vb[5] = q[3];
    rsxAddressToOffset(vb, &vb_off);

    {
        char b[160];
        const unsigned char *h = (const unsigned char *)tri_vp_vpo;
        snprintf(b, sizeof b, "vp: tam=%u insn=%u in=%02x%02x%02x%02x out=%02x%02x%02x%02x ucode=%u bytes", (unsigned)sizeof tri_vp_vpo,
                 (h[10] << 8) | h[11], h[24], h[25], h[26], h[27], h[28], h[29], h[30], h[31], vp_size);
        say(b);
        snprintf(b, sizeof b, "fp: tam=%u ucode=%u bytes", (unsigned)sizeof tri_fp_fpo, fp_size);
        say(b);
    }
    say("rsxtest: bucle");
    for (int frame = 0; frame < 600; frame++) {
        int id = frame & 1;
        gcmSurface sf;
        memset(&sf, 0, sizeof sf);
        sf.colorFormat = GCM_SURFACE_X8R8G8B8;
        sf.colorTarget = GCM_SURFACE_TARGET_0;
        sf.colorLocation[0] = GCM_LOCATION_RSX; sf.colorOffset[0] = coff[id]; sf.colorPitch[0] = pitch;
        for (int i = 1; i < 4; i++) { sf.colorLocation[i] = GCM_LOCATION_RSX; sf.colorOffset[i] = 0; sf.colorPitch[i] = 64; }
        sf.depthFormat = GCM_SURFACE_ZETA_Z24S8;
        sf.depthLocation = GCM_LOCATION_RSX; sf.depthOffset = zoff; sf.depthPitch = W * 4;
        sf.type = GCM_SURFACE_TYPE_LINEAR; sf.antiAlias = GCM_SURFACE_CENTER_1;
        sf.width = W; sf.height = H; sf.x = 0; sf.y = 0;
        rsxSetSurface(ctx, &sf);

        f32 scale[4] = { W * 0.5f, H * -0.5f, 0.5f, 0.f }, offs[4] = { W * 0.5f, H * 0.5f, 0.5f, 0.f };
        rsxSetViewport(ctx, 0, 0, W, H, 0.f, 1.f, scale, offs);
        rsxSetScissor(ctx, 0, 0, W, H);
        rsxSetClearColor(ctx, 0xff202060u);
        rsxSetClearDepthStencil(ctx, 0xffffff00u);
        rsxClearSurface(ctx, GCM_CLEAR_R | GCM_CLEAR_G | GCM_CLEAR_B | GCM_CLEAR_A | GCM_CLEAR_S | GCM_CLEAR_Z);
        rsxSetDepthTestEnable(ctx, GCM_FALSE);
        rsxSetBlendEnable(ctx, GCM_FALSE);
        rsxSetColorMask(ctx, GCM_COLOR_MASK_R | GCM_COLOR_MASK_G | GCM_COLOR_MASK_B | GCM_COLOR_MASK_A);
        rsxSetCullFaceEnable(ctx, GCM_FALSE);

        gcmTexture t;
        memset(&t, 0, sizeof t);
        t.format = GCM_TEXTURE_FORMAT_A8R8G8B8 | GCM_TEXTURE_FORMAT_LIN;
        t.mipmap = 1; t.dimension = GCM_TEXTURE_DIMS_2D; t.cubemap = GCM_FALSE;
        t.remap = 0x0000aae4u;
        t.width = 64; t.height = 64; t.depth = 1;
        t.location = GCM_LOCATION_RSX; t.pitch = 64 * 4; t.offset = tex_off;
        rsxInvalidateTextureCache(ctx, GCM_INVALIDATE_TEXTURE);
        rsxLoadTexture(ctx, 0, &t);
        rsxTextureControl(ctx, 0, GCM_TRUE, 0 << 8, 12 << 8, GCM_TEXTURE_MAX_ANISO_1);
        rsxTextureFilter(ctx, 0, 0, GCM_TEXTURE_NEAREST, GCM_TEXTURE_NEAREST, GCM_TEXTURE_CONVOLUTION_QUINCUNX);
        rsxTextureWrapMode(ctx, 0, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, GCM_TEXTURE_CLAMP_TO_EDGE, 0, GCM_TEXTURE_ZFUNC_LESS, 0);

        rsxLoadVertexProgram(ctx, vpo, vp_ucode);
        rsxLoadFragmentProgramLocation(ctx, fpo, fp_off, GCM_LOCATION_RSX);
        rsxInvalidateVertexCache(ctx);
        rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_POS, 0, vb_off, sizeof(vert_t), 4, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
        rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_COLOR0, 0, vb_off + 16, sizeof(vert_t), 4, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
        rsxBindVertexArrayAttrib(ctx, GCM_VERTEX_ATTRIB_TEX0, 0, vb_off + 32, sizeof(vert_t), 2, GCM_VERTEX_DATA_TYPE_F32, GCM_LOCATION_RSX);
        rsxDrawVertexArray(ctx, GCM_TYPE_TRIANGLES, 0, 6);
        flip(id);
        if (frame == 60) say("rsxtest: frame 60 dibujado");
    }
    say("rsxtest: fin");
    sysProcessExit(0);
    return 0;
}
