#include "platform.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "scene_shbin.h"
C3D_RenderTarget *topL, *topR, *bot;
static C2D_SpriteSheet sheet; static C2D_Font fonts[3]; static C2D_TextBuf tbuf;
static DVLB_s *dvlb; static shaderProgram_s prog; static int uProj;
static Vert *vb[2]; static int vbi, nverts; static Camera cam;

// 2D is painted strictly in order, so it neither needs nor trusts the depth buffer.
static void begin2d(void) { C2D_Prepare(); C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); }
bool gfx_init(void) {
    C3D_Init(C3D_DEFAULT_CMDBUF_SIZE * 2); C2D_Init(8192); begin2d();
    // The cab view needs more depth precision than citro2d's own targets give.
    #define XFER (GX_TRANSFER_FLIP_VERT(0) | GX_TRANSFER_OUT_TILED(0) | GX_TRANSFER_RAW_COPY(0) | GX_TRANSFER_IN_FORMAT(GX_TRANSFER_FMT_RGBA8) | GX_TRANSFER_OUT_FORMAT(GX_TRANSFER_FMT_RGB8) | GX_TRANSFER_SCALING(GX_TRANSFER_SCALE_NO))
    topL = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8); topR = C3D_RenderTargetCreate(240, 400, GPU_RB_RGBA8, GPU_RB_DEPTH24_STENCIL8);
    if (topL) C3D_RenderTargetSetOutput(topL, GFX_TOP, GFX_LEFT, XFER);
    if (topR) C3D_RenderTargetSetOutput(topR, GFX_TOP, GFX_RIGHT, XFER);
    bot = C2D_CreateScreenTarget(GFX_BOTTOM, GFX_LEFT);
    sheet = C2D_SpriteSheetLoad("romfs:/gfx/sprites.t3x");
    fonts[SMALL] = C2D_FontLoad("romfs:/small.bcfnt"); fonts[BODY] = C2D_FontLoad("romfs:/body.bcfnt"); fonts[TITLE] = C2D_FontLoad("romfs:/title.bcfnt");
    tbuf = C2D_TextBufNew(6000);
    dvlb = DVLB_ParseFile((u32 *)scene_shbin, scene_shbin_size); shaderProgramInit(&prog); shaderProgramSetVsh(&prog, &dvlb->DVLE[0]);
    uProj = shaderInstanceGetUniformLocation(prog.vertexShader, "projection");
    for (int i = 0; i < 2; i++) vb[i] = linearAlloc(MAX_VERTS * sizeof(Vert));
    return topL && topR && bot && sheet && fonts[0] && fonts[1] && fonts[2] && tbuf && vb[0] && vb[1];
}
void gfx_exit(void) {
    for (int i = 0; i < 2; i++) linearFree(vb[i]);
    shaderProgramFree(&prog); DVLB_Free(dvlb); C2D_TextBufDelete(tbuf);
    for (int i = 0; i < 3; i++) C2D_FontFree(fonts[i]);
    C2D_SpriteSheetFree(sheet); C2D_Fini(); C3D_Fini();
}
void draw_scene(C3D_RenderTarget *t, const Drive *d, float look, float pan, float time, float iod, bool build) {
    if (build) { vbi ^= 1; nverts = scene_build(vb[vbi], MAX_VERTS, d, look, pan, time, &cam); GSPGPU_FlushDataCache(vb[vbi], nverts * sizeof(Vert)); }
    C3D_FrameDrawOn(t);
    C3D_Mtx p, v, m;
    // Our world is x right, y up, z forward: a left-handed view.
    Mtx_PerspStereoTilt(&p, C3D_AngleFromDegrees(56), C3D_AspectRatioTop, 0.2f, 700.0f, iod, 1.4f, true);
    float c = cosf(cam.yaw), s = sinf(cam.yaw), cp = cosf(cam.pitch), sp = sinf(cam.pitch);
    Mtx_Identity(&v);
    v.r[0] = FVec4_New(c, 0, -s, 0); v.r[1] = FVec4_New(-sp * s, cp, -sp * c, 0); v.r[2] = FVec4_New(cp * s, sp, cp * c, 0);
    Mtx_Multiply(&m, &p, &v);
    C3D_BindProgram(&prog); C3D_FVUnifMtx4x4(GPU_VERTEX_SHADER, uProj, &m);
    C3D_AttrInfo *a = C3D_GetAttrInfo(); AttrInfo_Init(a); AttrInfo_AddLoader(a, 0, GPU_FLOAT, 3); AttrInfo_AddLoader(a, 1, GPU_UNSIGNED_BYTE, 4);
    C3D_BufInfo *b = C3D_GetBufInfo(); BufInfo_Init(b); BufInfo_Add(b, vb[vbi], sizeof(Vert), 2, 0x10);
    C3D_TexEnv *e = C3D_GetTexEnv(0); C3D_TexEnvInit(e); C3D_TexEnvSrc(e, C3D_Both, GPU_PRIMARY_COLOR, 0, 0); C3D_TexEnvFunc(e, C3D_Both, GPU_REPLACE);
    for (int i = 1; i < 6; i++) C3D_TexEnvInit(C3D_GetTexEnv(i));
    C3D_CullFace(GPU_CULL_NONE);
    C3D_AlphaBlend(GPU_BLEND_ADD, GPU_BLEND_ADD, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA, GPU_SRC_ALPHA, GPU_ONE_MINUS_SRC_ALPHA);
    int sky = cam.sky; // the backdrop is painted first and ignores depth
    C3D_DepthTest(false, GPU_ALWAYS, GPU_WRITE_COLOR); C3D_DrawArrays(GPU_TRIANGLES, 0, sky);
    C3D_DepthTest(true, GPU_GREATER, GPU_WRITE_ALL); C3D_DrawArrays(GPU_TRIANGLES, sky, nverts - sky);
    begin2d();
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
void star(float x, float y, float r, u32 c) {
    for (int i = 0; i < 5; i++) { float a = i * 1.25664f - 1.5708f; tri2(x + cosf(a) * r, y + sinf(a) * r, x + cosf(a + 1.9f) * r * .5f, y + sinf(a + 1.9f) * r * .5f, x + cosf(a - 1.9f) * r * .5f, y + sinf(a - 1.9f) * r * .5f, c); }
}
// citro2d scales every font to a 30 px cell; undo that so glyphs land pixel for pixel.
static float scale_of(FontId f) { return C2D_FontGetInfo(fonts[f])->tglp->cellHeight / 30.0f; }
float text_width(FontId f, const char *s) {
    C2D_Text t; float w = 0; C2D_TextFontParse(&t, fonts[f], tbuf, s); C2D_TextGetDimensions(&t, scale_of(f), scale_of(f), &w, NULL); return w;
}
float text(FontId f, float x, float y, Align a, u32 color, const char *fmt, ...) {
    char s[160]; va_list v; va_start(v, fmt); vsnprintf(s, sizeof s, fmt, v); va_end(v);
    C2D_Text t; float w = 0, k = scale_of(f); C2D_TextFontParse(&t, fonts[f], tbuf, s); C2D_TextOptimize(&t); C2D_TextGetDimensions(&t, k, k, &w, NULL);
    if (a == CENTER) x -= w / 2; else if (a == RIGHT) x -= w;
    C2D_DrawText(&t, C2D_WithColor, floorf(x), floorf(y), 0, k, k, color); return w;
}
void text_wrap(FontId f, float x, float y, float w, float lead, u32 color, const char *s) {
    char ln[160] = ""; 
    while (*s) {
        size_t n = strcspn(s, " \n"); char t[160]; snprintf(t, sizeof t, "%s%s%.*s", ln, *ln ? " " : "", (int)n, s);
        if (*ln && text_width(f, t) > w) { text(f, x, y, LEFT, color, "%s", ln); y += lead; snprintf(ln, sizeof ln, "%.*s", (int)n, s); } else strcpy(ln, t);
        s += n; if (*s == '\n') { text(f, x, y, LEFT, color, "%s", ln); y += lead; ln[0] = 0; } if (*s) s++;
    }
    if (*ln) text(f, x, y, LEFT, color, "%s", ln);
}
void roundel(float x, float y, float r, int mph) { circle(x, y, r, RGB(RED)); circle(x, y, r * .76f, RGB(WHITE)); text(SMALL, x, y - 7, CENTER, RGB(INK), "%d", mph); }
void gauge(float x, float y, float r, float v, float redFrom, const char *label, const char *value) {
    circle(x, y, r + 3, RGB(0x8A6026)); circle(x, y, r + 2, RGB(BRASS)); circle(x, y, r - 1, RGB(CREAM));
    for (int i = 0; i <= 10; i++) { float a = (-225 + 27 * i) * .0174533f, q = i % 5 ? r - 5 : r - 8; line(x + cosf(a) * q, y + sinf(a) * q, x + cosf(a) * (r - 2), y + sinf(a) * (r - 2), i % 5 ? 1 : 2, i / 10.0f >= redFrom ? RGB(RED) : RGB(INK)); }
    if (r > 24) { text(SMALL, x, y - r * .52f, CENTER, RGB(MUTE), "%s", label); text(SMALL, x, y + r * .34f, CENTER, RGB(INK), "%s", value); }
    v = v < 0 ? 0 : v > 1.03f ? 1.03f : v; float a = (-225 + 270 * v) * .0174533f, c = cosf(a), s = sinf(a);
    tri2(x + c * (r - 6), y + s * (r - 6), x - s * 2.6f - c * 6, y + c * 2.6f - s * 6, x + s * 2.6f - c * 6, y - c * 2.6f - s * 6, RGB(RED)); circle(x, y, 3.4f, RGB(INK));
}
// ---------------------------------------------------------------- input
Touch tp; u32 kDown, kHeld;
void input_poll(void) {
    hidScanInput(); kDown = hidKeysDown(); kHeld = hidKeysHeld(); touchPosition t; hidTouchRead(&t);
    tp.down = kDown & KEY_TOUCH; tp.up = hidKeysUp() & KEY_TOUCH; tp.held = kHeld & KEY_TOUCH;
    if (tp.held) { tp.x = t.px; tp.y = t.py; if (tp.down) { tp.x0 = t.px; tp.y0 = t.py; } }
    C2D_TextBufClear(tbuf);
}
static bool in(int px, int py, int x, int y, int w, int h) { return px >= x && px < x + w && py >= y && py < y + h; }
bool hit(int x, int y, int w, int h) { return tp.up && in(tp.x, tp.y, x, y, w, h) && in(tp.x0, tp.y0, x, y, w, h); }
bool pressing(int x, int y, int w, int h) { return tp.held && in(tp.x0, tp.y0, x, y, w, h); }
static int lum(u32 c) { return ((c & 255) * 3 + ((c >> 8) & 255) * 6 + ((c >> 16) & 255)) / 10; }
bool button(int x, int y, int w, int h, const char *label, u32 color, bool enabled) {
    bool p = enabled && pressing(x, y, w, h); u32 c = enabled ? color : RGB(0xB9AE93);
    rrect(x, y + 2, w, h, 5, RGBA(0x000000, 70)); rrect(x, y + (p ? 2 : 0), w, h, 5, c);
    text(SMALL, x + w / 2, y + h / 2 - 7 + (p ? 2 : 0), CENTER, enabled ? (lum(c) > 150 ? RGB(INK) : RGB(WHITE)) : RGB(0x857C66), "%s", label);
    bool r = enabled && hit(x, y, w, h); if (r) snd_play(S_CLICK, .5f, 1); return r;
}
// ---------------------------------------------------------------- sound (all synthesised at start-up)
bool snd_ok, music_on = true;
static s16 *pcm[N_SOUNDS], *tune; static int len[N_SOUNDS]; static ndspWaveBuf wb[24]; static int chan; static bool whistling, playing;
#define SR 22050
static float nz(void) { return rand() / (float)RAND_MAX * 2 - 1; }
void snd_init(void) {
    snd_ok = R_SUCCEEDED(ndspInit()); if (!snd_ok) return; // needs the console's DSP firmware dumped; silent otherwise
    ndspSetOutputMode(NDSP_OUTPUT_STEREO);
    static const float secs[N_SOUNDS] = {.22f, .5f, .05f, .3f, .3f, .9f, .3f, .5f};
    for (int k = 0; k < N_SOUNDS; k++) {
        int n = len[k] = secs[k] * SR; pcm[k] = linearAlloc(n * 2); float lp = 0, lp2 = 0; if (!pcm[k]) { snd_ok = false; return; }
        for (int i = 0; i < n; i++) {
            float t = i / (float)SR, v = 0, w = 6.28318f * t;
            switch (k) {
                case S_CHUFF: lp += (nz() - lp) * .22f; lp2 += (lp - lp2) * .5f; v = lp2 * 2.6f * exp(-t * 17) * fminf(1, t * 200) + sinf(w * 72) * .3f * exp(-t * 25); break;
                case S_WHISTLE: v = .2f * (sinf(w * 660) + sinf(w * 832) + .8f * sinf(w * 990)) + nz() * .04f; break; // whole cycles in 0.5 s, so it loops
                case S_CLICK: v = sinf(w * 900) * exp(-t * 110) * .5f; break;
                case S_COIN: v = (sinf(w * 1318) * (t < .08f) + sinf(w * 1760) * (t >= .08f)) * exp(-t * 9) * .4f; break;
                case S_CLANK: v = (sinf(w * 523) + sinf(w * 1187) + sinf(w * 2210) + nz() * .8f) * .25f * exp(-t * 18); break;
                case S_BELL: v = (sinf(w * 1046) + .5f * sinf(w * 2093) + .3f * sinf(w * 3150)) * .3f * exp(-t * 4.5f); break;
                case S_COAL: lp += (nz() - lp) * .5f; v = lp * .7f * exp(-t * 9) * (.6f + .4f * sinf(w * 31)); break;
                case S_BAD: v = (sinf(w * 196) + .5f * sinf(w * 208)) * .35f * exp(-t * 5); break;
            }
            pcm[k][i] = (s16)(fmaxf(-1, fminf(1, v)) * 30000);
        }
        DSP_FlushDataCache(pcm[k], n * 2);
    }
    FILE *f = fopen("romfs:/tune.raw", "rb");
    if (f) { fseek(f, 0, SEEK_END); long n = ftell(f); rewind(f); tune = linearAlloc(n); if (tune && fread(tune, 1, n, f) == (size_t)n) { DSP_FlushDataCache(tune, n); wb[22].nsamples = n / 2; } fclose(f); }
    for (int c = 0; c < 24; c++) { ndspChnSetInterp(c, NDSP_INTERP_LINEAR); ndspChnSetRate(c, SR); ndspChnSetFormat(c, NDSP_FORMAT_MONO_PCM16); }
}
static void start(int c, s16 *d, int n, float vol, float rate, bool loop) {
    float mix[12] = {vol, vol}; ndspChnWaveBufClear(c); ndspChnSetMix(c, mix); ndspChnSetRate(c, rate);
    memset(&wb[c], 0, sizeof wb[c]); wb[c].data_vaddr = d; wb[c].nsamples = n; wb[c].looping = loop; ndspChnWaveBufAdd(c, &wb[c]);
}
void snd_play(Sound s, float vol, float rate) { if (!snd_ok) return; chan = (chan + 1) % 16; start(chan, pcm[s], len[s], vol, SR * rate, false); }
void snd_whistle(bool on) { if (!snd_ok || on == whistling) return; whistling = on; if (on) start(20, pcm[S_WHISTLE], len[S_WHISTLE], .7f, SR, true); else ndspChnWaveBufClear(20); }
void snd_music(bool on) { on = on && music_on; if (!snd_ok || !tune || on == playing) return; playing = on; if (on) start(22, tune, wb[22].nsamples, .32f, 16000, true); else ndspChnWaveBufClear(22); }
void snd_exit(void) { if (snd_ok) ndspExit(); for (int i = 0; i < N_SOUNDS; i++) if (pcm[i]) linearFree(pcm[i]); if (tune) linearFree(tune); }
