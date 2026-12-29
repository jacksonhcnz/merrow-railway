// Nintendo 3DS backend.
#include "platform.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <tex3ds.h>
#include "scene_shbin.h"
static C3D_RenderTarget *screens[3];
static C2D_SpriteSheet sheet; static C2D_Font fonts[3]; static C2D_TextBuf tbuf;
static DVLB_s *dvlb; static shaderProgram_s prog; static int uProj;
static C3D_Tex surf[N_SURF]; static Tex3DS_Texture surf_info[N_SURF];
static Vert *vb[2]; static u16 *ib[2]; static Batch batch[MAX_BATCHES]; static int vbi, nverts, nbatch; static Camera cam;

// 2D is painted strictly in order, so it neither needs nor trusts the depth buffer.
static void begin2d(void) { C2D_Prepare(); C3D_AlphaTest(false, GPU_ALWAYS, 0); C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); }
static bool load_surfaces(void) {
    static const char *name[N_SURF] = SURF_NAMES;
    for (int i = 0; i < N_SURF; i++) {
        char path[48]; snprintf(path, sizeof path, "romfs:/gfx/surface/%s.t3x", name[i]); FILE *f = fopen(path, "rb"); if (!f) return false;
        surf_info[i] = Tex3DS_TextureImportStdio(f, &surf[i], NULL, false); fclose(f); if (!surf_info[i]) return false;
        C3D_TexSetFilter(&surf[i], GPU_LINEAR, GPU_LINEAR); C3D_TexSetFilterMipmap(&surf[i], GPU_LINEAR); C3D_TexSetWrap(&surf[i], i >= LEAF ? GPU_CLAMP_TO_EDGE : GPU_REPEAT, i >= LEAF || i == GLOSS ? GPU_CLAMP_TO_EDGE : GPU_REPEAT);
    }
    return true;
}
static bool gfx_init(void) {
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2); C2D_Init(8192); begin2d();
    // The cab view needs more depth precision than citro2d's own targets give.
    #define XFER (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))
    screens[ON_TOP] = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8); screens[ON_TOP_RIGHT_EYE] = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    if (screens[ON_TOP]) C3D_RenderTargetSetOutput(screens[ON_TOP], GFX_TOP, GFX_LEFT, XFER);
    if (screens[ON_TOP_RIGHT_EYE]) C3D_RenderTargetSetOutput(screens[ON_TOP_RIGHT_EYE], GFX_TOP, GFX_RIGHT, XFER);
    screens[ON_BOTTOM] = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    sheet = C2D_SpriteSheetLoad("romfs:/gfx/sprites.t3x");
    fonts[SMALL] = C2D_FontLoad("romfs:/small.bcfnt"); fonts[BODY] = C2D_FontLoad("romfs:/body.bcfnt"); fonts[TITLE] = C2D_FontLoad("romfs:/title.bcfnt");
    tbuf = C2D_TextBufNew(6000);
    dvlb = DVLB_ParseFile((u32 *)scene_shbin, scene_shbin_size); shaderProgramInit(&prog); shaderProgramSetVsh(&prog, &dvlb->DVLE[0]);
    uProj = shaderInstanceGetUniformLocation(prog.vertexShader, "projection");
    for (int i = 0; i < 2; i++) { vb[i] = linearAlloc(MAX_VERTS * sizeof(Vert)); ib[i] = linearAlloc(MAX_VERTS * sizeof(u16)); }
    return load_surfaces() && ib[0] && ib[1] && screens[ON_TOP] && screens[ON_TOP_RIGHT_EYE] && screens[ON_BOTTOM] && sheet && fonts[0] && fonts[1] && fonts[2] && tbuf && vb[0] && vb[1];
}
static void gfx_exit(void) {
    for (int i = 0; i < 2; i++) { linearFree(vb[i]); linearFree(ib[i]); }
    for (int i = 0; i < N_SURF; i++) { C3D_TexDelete(&surf[i]); Tex3DS_TextureFree(surf_info[i]); }
    shaderProgramFree(&prog); DVLB_Free(dvlb); C2D_TextBufDelete(tbuf);
    for (int i = 0; i < 3; i++) C2D_FontFree(fonts[i]);
    C2D_SpriteSheetFree(sheet); C2D_Fini(); C3D_Fini();
}
void draw_scene(Target t, SceneFn *fn, u32 haze, float iod, bool build) {
    (void)haze;
    if (build) { vbi ^= 1; nverts = fn(vb[vbi], MAX_VERTS, &cam); nbatch = scene_batches(nverts, cam.sky, ib[vbi], batch); GSPGPU_FlushDataCache(vb[vbi], nverts * sizeof(Vert)); GSPGPU_FlushDataCache(ib[vbi], nverts * sizeof(u16)); }
    C2D_Flush(); C3D_FrameDrawOn(screens[t]);
    C3D_Mtx p, v, m;
    // Our world is x right, y up, z forward: a left-handed view.
    Mtx_PerspStereoTilt(&p, C3D_AngleFromDegrees(56), C3D_AspectRatioTop, 0.2f, 700.0f, iod, 1.4f, true);
    float c = cosf(cam.yaw), s = sinf(cam.yaw), cp = cosf(cam.pitch), sp = sinf(cam.pitch);
    Mtx_Identity(&v);
    v.r[0] = FVec4_New(c, 0, -s, 0); v.r[1] = FVec4_New(-sp * s, cp, -sp * c, 0); v.r[2] = FVec4_New(cp * s, sp, cp * c, 0);
    Mtx_Multiply(&m, &p, &v);
    C3D_BindProgram(&prog); C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uProj, &m);
    C3D_AttrInfo *a = C3D_GetAttrInfo(); AttrInfo_Init(a); AttrInfo_AddLoader(a, 0, GPU_FLOAT, 3); AttrInfo_AddLoader(a, 1, GPU_UNSIGNED_BYTE, 4); AttrInfo_AddLoader(a, 2, GPU_SHORT, 2);
    C3D_BufInfo *b = C3D_GetBufInfo(); BufInfo_Init(b); BufInfo_Add(b, vb[vbi], sizeof(Vert), 3, 0x210);
    C3D_TexEnv *e = C3D_GetTexEnv(0); C3D_TexEnvInit(e); C3D_TexEnvSrc(e, C3D_Both, GPU_PRIMARY_COLOR, GPU_TEXTURE0, 0); C3D_TexEnvFunc(e, C3D_Both, GPU_MODULATE); C3D_TexEnvScale(e, C3D_RGB, GPU_TEVSCALE_2); // mid grey changes nothing
    for (int i = 1; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
    C3D_CullFace(GPU_CULL_NONE);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    int was = -1;
    for (int i = 0; i < nbatch; i++) {
        const Batch *q = &batch[i]; C3D_TexBind(0, &surf[q->surf]);
        if (q->blend != was) {
            was = q->blend; C3D_AlphaTest(was == B_CUTOUT, GPU_GREATER, 96);
            if (was == B_SKY) C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); else C3D_DepthTest(true, GPU_GREATER, was == B_CLEAR ? GPU_WRITE_COLOR : GPU_WRITE_ALL);
            if (was == B_SKY || was == B_CLEAR) C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA); else C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_ONE, GPU_ZERO, GPU_ONE, GPU_ZERO);
            e = C3D_GetTexEnv(1); C3D_TexEnvInit(e);
            if (was == B_GLOSS) { // white light on top of the paint: the picture's alpha times the corner's alpha
                C3D_TexEnvSrc(e, C3D_RGB, GPU_TEXTURE0, GPU_PRIMARY_COLOR, GPU_PREVIOUS); C3D_TexEnvOpRgb(e, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_ALPHA, GPU_TEVOP_RGB_SRC_COLOR); C3D_TexEnvFunc(e, C3D_RGB, GPU_MULTIPLY_ADD);
            }
        }
        C3D_DrawElements(GPU_TRIANGLES, q->count, C3D_UNSIGNED_SHORT, ib[vbi] + q->first);
    }
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    begin2d();
    C2D_SceneBegin(screens[t]);
}
// ---------------------------------------------------------------- 2D
void rect(float x, float y, float w, float h, u32 c) { C2D_DrawRectSolid(x, y, 0, w, h, c); }
void circle(float x, float y, float r, u32 c) { C2D_DrawCircleSolid(x, y, 0, r, c); }
void tri2(float a, float b, float c, float d, float e, float f, u32 k) { C2D_DrawTriangle(a, b, k, c, d, k, e, f, k, 0); }
void line(float a, float b, float c, float d, float w, u32 k) { C2D_DrawLine(a, b, k, c, d, k, w, 0); }
void rrect(float x, float y, float w, float h, float r, u32 c) {
    if (r > h / 2) r = h / 2;
    if (r > w / 2) r = w / 2;
    rect(x + r, y, w - 2 * r, h, c);
    if (h > 2 * r) { rect(x, y + r, r, h - 2 * r, c); rect(x + w - r, y + r, r, h - 2 * r, c); }
    // Corner fans that never overlap, so see-through panels stay even.
    for (int k = 0; k < 4; k++) {
        float cx = k == 0 || k == 3 ? x + w - r : x + r, cy = k < 2 ? y + h - r : y + r;
        for (int i = 0; i < 4; i++) { float a = (k * 4 + i) * .392699f, b = a + .392699f; tri2(cx, cy, cx + cosf(a) * r, cy + sinf(a) * r, cx + cosf(b) * r, cy + sinf(b) * r, c); }
    }
}
void image(int id, float x, float y, float sx, float alpha) {
    C2D_ImageTint t; C2D_AlphaImageTint(&t, alpha);
    C2D_DrawImageAt(C2D_SpriteSheetGetImage(sheet, id), x, y, 0, &t, sx, 1);
}
// citro2d scales every font to a 30 px cell; undo that so glyphs land pixel for pixel.
static float scale_of(FontId f) { return C2D_FontGetInfo(fonts[f])->tglp->cellHeight / 30.0f; }
float font_width(FontId f, const char *s) { C2D_Text t; float w = 0; C2D_TextFontParse(&t, fonts[f], tbuf, s); C2D_TextGetDimensions(&t, scale_of(f), scale_of(f), &w, NULL); return w; }
void font_draw(FontId f, float x, float y, u32 color, const char *s) { C2D_Text t; float k = scale_of(f); C2D_TextFontParse(&t, fonts[f], tbuf, s); C2D_TextOptimize(&t); C2D_DrawText(&t, C2D_WithColor, x, y, 0, k, k, color); }
// ---------------------------------------------------------------- system
bool plat_init(void) {
    osSetSpeedupEnable(true); gfxInitDefault(); gfxSet3D(true);
    if (R_SUCCEEDED(romfsInit()) && gfx_init()) return true;
    consoleInit(GFX_BOTTOM, NULL); printf("\n Could not load the game's files.\n Copy the .3dsx to the SD card again.\n\n Press START to leave.");
    while (aptMainLoop()) { hidScanInput(); if (hidKeysDown() & KEY_START) break; gspWaitForVBlank(); }
    gfxExit(); return false;
}
void plat_exit(void) { gfx_exit(); romfsExit(); gfxExit(); }
void frame_begin(void) { C3D_FrameBegin(C3D_FRAME_SYNCDRAW); }
void frame_end(void) { C2D_Flush(); C3D_FrameEnd(0); }
double clock_seconds(void) { return svcGetSystemTick() / (double)SYSCLOCK_ARM11; }
float depth_slider(void) { return osGet3DSliderState(); }
void target(Target t, u32 clear) { C2D_Flush(); C2D_TargetClear(screens[t], clear); C2D_SceneBegin(screens[t]); }
void storage_ready(void) { mkdir("sdmc:/3ds", 0777); mkdir(SAVE_DIR, 0777); }
void storage_changed(void) {}
void input_poll(void) {
    hidScanInput(); kDown = hidKeysDown(); kHeld = hidKeysHeld(); kUp = hidKeysUp(); touchPosition t; hidTouchRead(&t);
    tp.down = kDown & KEY_TOUCH; tp.up = kUp & KEY_TOUCH; tp.held = kHeld & KEY_TOUCH;
    if (tp.held) { tp.x = t.px; tp.y = t.py; if (tp.down) { tp.x0 = t.px; tp.y0 = t.py; } }
    circlePosition c; hidCircleRead(&c); stick_x = abs(c.dx) > 20 ? c.dx / 150.0f : 0;
    C2D_TextBufClear(tbuf);
}
// ---------------------------------------------------------------- sound
bool snd_ok;
static s16 *pcm[N_SOUNDS], *tune; static int len[N_SOUNDS]; static ndspWaveBuf wb[24]; static int chan; static bool whistling, playing;
void snd_init(void) {
    snd_ok = R_SUCCEEDED(ndspInit()); if (!snd_ok) return; // needs the console's DSP firmware dumped; silent otherwise
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    for (int k = 0; k < N_SOUNDS; k++) {
        int n = len[k] = synth(k, NULL); pcm[k] = linearAlloc(n * 2); if (!pcm[k]) { snd_ok = false; return; }
        synth(k, pcm[k]);
        DSP_FlushDataCache(pcm[k], n * 2);
    }
    FILE *f = fopen("romfs:/tune.raw", "rb");
    if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); tune = linearAlloc(n); if (tune && fread(tune, 1, n, f) == (size_t)n) { DSP_FlushDataCache(tune, n); wb[22].nsamples = n / 2; } fclose(f); }
    for (int c = 0; c < 24; c++) { ndspChnSetInterp(c, NDSP_INTERP_LINEAR); ndspChnSetRate(c, SND_RATE); ndspChnSetFormat(c, NDSP_FORMAT_MONO_PCM16); }
}
static void start(int c, s16 *d, int n, float vol, float rate, bool loop) {
    float mix[12] = {vol, vol}; ndspChnWaveBufClear(c); ndspChnSetMix(c, mix); ndspChnSetRate(c, rate);
    memset(&wb[c], 0, sizeof wb[c]); wb[c].data_vaddr = d; wb[c].nsamples = n; wb[c].looping = loop; ndspChnWaveBufAdd(c, &wb[c]);
}
void snd_play(Sound s, float vol, float rate) { if (!snd_ok || !opt.sfx) return; chan = (chan + 1) % 16; start(chan, pcm[s], len[s], vol * opt.sfx / 5, SND_RATE * rate, false); }
void snd_whistle(bool on) { if (!snd_ok || on == whistling) return; whistling = on; if (on) start(20, pcm[S_WHISTLE], len[S_WHISTLE], .14f * opt.sfx, SND_RATE, true); else ndspChnWaveBufClear(20); }
void snd_music(bool on) { if (!snd_ok || !tune || on == playing) return; playing = on; if (on) start(22, tune, wb[22].nsamples, .08f * opt.music, TUNE_RATE, true); else ndspChnWaveBufClear(22); }
void snd_volume(void) { float v = .08f * opt.music, mix[12] = {v, v}; if (snd_ok) ndspChnSetMix(22, mix); }
void snd_exit(void) { if (snd_ok) ndspExit(); for (int i = 0; i < N_SOUNDS; i++) if (pcm[i]) linearFree(pcm[i]); if (tune) linearFree(tune); }
