// Browser backend: WebGL for the cab view, 2D canvas for everything else.
// The page (web/index.html) provides the `MR` object used below.
#include "../source/platform.h"
#include <emscripten.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
static Vert *vb; static int nverts; static Camera cam; bool snd_ok;

EM_JS(void, js_init, (void), { MR.init(Module, HEAPU8); });
EM_JS(void, js_target, (int t, u32 c), { MR.target(t, c >>> 0); });
EM_JS(void, js_clear_top, (void), { MR.clearTop(); });
static uint16_t *ib; static Batch batch[MAX_BATCHES];
EM_JS(void, js_scene, (int ptr, int n, int ip, int bp, int nb, int mtx, u32 clear), { MR.scene(HEAPU8.subarray(ptr, ptr + n * 20), HEAPU16.subarray(ip >> 1, (ip >> 1) + n), HEAP32.subarray(bp >> 2, (bp >> 2) + nb * 3), HEAPF32.slice(mtx >> 2, (mtx >> 2) + 16), clear >>> 0); });
EM_JS(void, js_rect, (float x, float y, float w, float h, u32 c), { MR.rect(x, y, w, h, c >>> 0); });
EM_JS(void, js_rrect, (float x, float y, float w, float h, float r, u32 c), { MR.rrect(x, y, w, h, r, c >>> 0); });
EM_JS(void, js_circle, (float x, float y, float r, u32 c), { MR.circle(x, y, r, c >>> 0); });
EM_JS(void, js_line, (float a, float b, float c, float d, float w, u32 k), { MR.line(a, b, c, d, w, k >>> 0); });
EM_JS(void, js_tri, (float a, float b, float c, float d, float e, float f, u32 k), { MR.tri(a, b, c, d, e, f, k >>> 0); });
EM_JS(void, js_image, (int id, float x, float y, float sx, float al), { MR.image(id, x, y, sx, al); });
EM_JS(float, js_width, (int f, const char *s), { return MR.width(f, UTF8ToString(s)); });
EM_JS(void, js_text, (int f, float x, float y, u32 c, const char *s), { MR.text(f, x, y, c >>> 0, UTF8ToString(s)); });
EM_JS(int, js_input, (int k), { return MR.input(k); });
EM_JS(double, js_stick, (void), { return MR.stick; });
EM_JS(void, js_store_load, (void), { try { FS.mkdir('/save'); } catch (e) {} MR.load(FS); });
EM_JS(void, js_store_save, (void), { MR.save(FS); });
EM_JS(int, js_snd_init, (int rate), { return MR.sndInit(rate); });
EM_JS(void, js_snd_add, (int i, int ptr, int n), { MR.sndAdd(i, HEAP16.slice(ptr >> 1, (ptr >> 1) + n)); });
EM_JS(void, js_snd_play, (int i, float v, float r), { MR.sndPlay(i, v, r); });
EM_JS(void, js_snd_loop, (int which, int on, float v), { MR.sndLoop(which, on, v); });

bool plat_init(void) { vb = malloc(MAX_VERTS * sizeof(Vert)); ib = malloc(MAX_VERTS * 2); js_init(); js_store_load(); return vb && ib; }
void plat_exit(void) {}
void frame_begin(void) {}
void frame_end(void) {}
double clock_seconds(void) { return emscripten_get_now() / 1000; }
float depth_slider(void) { return 0; }
void storage_ready(void) {}
void storage_changed(void) { js_store_save(); }
void target(Target t, u32 clear) { if (t != ON_TOP_RIGHT_EYE) js_target(t == ON_BOTTOM, clear); }
void draw_scene(Target t, SceneFn *fn, u32 sky, float iod, bool build) {
    (void)t; (void)iod; (void)build; nverts = fn(vb, MAX_VERTS, &cam);
    float c = cosf(cam.yaw), s = sinf(cam.yaw), cp = cosf(cam.pitch), sp = sinf(cam.pitch), f = 1 / tanf(28 * .0174533f), a = 400 / 240.f, n = .2f, F = 700, q = (F + n) / (F - n), k = -2 * F * n / (F - n);
    float X[3] = {c, 0, -s}, Y[3] = {-sp * s, cp, -sp * c}, Z[3] = {cp * s, sp, cp * c}, m[16] = {0};
    for (int i = 0; i < 3; i++) { m[i * 4] = X[i] * f / a; m[i * 4 + 1] = Y[i] * f; m[i * 4 + 2] = Z[i] * q; m[i * 4 + 3] = Z[i]; }
    m[14] = k; int nb = scene_batches(nverts, cam.sky, ib, batch); js_scene((int)vb, nverts, (int)ib, (int)batch, nb, (int)m, sky); js_clear_top();
}
void rect(float x, float y, float w, float h, u32 c) { js_rect(x, y, w, h, c); }
void rrect(float x, float y, float w, float h, float r, u32 c) { js_rrect(x, y, w, h, r, c); }
void circle(float x, float y, float r, u32 c) { js_circle(x, y, r, c); }
void line(float a, float b, float c, float d, float w, u32 k) { js_line(a, b, c, d, w, k); }
void tri2(float a, float b, float c, float d, float e, float f, u32 k) { js_tri(a, b, c, d, e, f, k); }
void image(int id, float x, float y, float sx, float al) { js_image(id, x, y, sx, al); }
float font_width(FontId f, const char *s) { return js_width(f, s); }
void font_draw(FontId f, float x, float y, u32 c, const char *s) { js_text(f, x, y, c, s); }
void input_poll(void) {
    static u32 prev; js_input(0); kHeld = js_input(1); kDown = kHeld & ~prev; kUp = prev & ~kHeld; prev = kHeld; stick_x = js_stick();
    bool h = js_input(2); tp.down = h && !tp.held; tp.up = !h && tp.held; tp.held = h;
    if (h) { tp.x = js_input(3); tp.y = js_input(4); if (tp.down) { tp.x0 = tp.x; tp.y0 = tp.y; } }
}
void snd_init(void) {
    snd_ok = js_snd_init(SND_RATE); s16 *b = malloc(SND_RATE * 2 * sizeof(s16));
    for (int k = 0; k < N_SOUNDS; k++) { int n = synth(k, b); js_snd_add(k, (int)b, n); }
    free(b);
}
void snd_exit(void) {}
void snd_play(Sound s, float v, float r) { if (opt.sfx) js_snd_play(s, v * opt.sfx / 5, r); }
void snd_whistle(bool on) { static bool was; if (on != was) js_snd_loop(0, on, .14f * opt.sfx); was = on; }
void snd_music(bool on) { static bool was; if (on != was) js_snd_loop(1, on, .08f * opt.music); was = on; }
void snd_volume(void) { js_snd_loop(1, 2, .08f * opt.music); }
