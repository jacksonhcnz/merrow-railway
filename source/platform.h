// Drawing, input, sound and storage. ui.c is shared; platform.c (3DS) and
// web/platform_web.c (browser) each supply the part marked "backend".
#pragma once
#include "scene.h"
#include <stddef.h>
#ifdef __EMSCRIPTEN__
typedef uint32_t u32; typedef int16_t s16;
enum { KEY_A = 1, KEY_B = 2, KEY_SELECT = 4, KEY_START = 8, KEY_DRIGHT = 16, KEY_DLEFT = 32, KEY_DUP = 64, KEY_DDOWN = 128, KEY_R = 256, KEY_L = 512, KEY_X = 1024, KEY_Y = 2048 };
#define SAVE_DIR "/save"
#else
#include <3ds.h>
#include <citro2d.h>
#define SAVE_DIR "sdmc:/3ds/merrow-railway"
#endif
#define RGBA(h, a) ((u32)(a) << 24 | ((u32)(h) & 255) << 16 | ((u32)(h) & 0xff00) | (((u32)(h) >> 16) & 255))
#define RGB(h) RGBA(h, 255)
enum { INK = 0x17323B, CREAM = 0xF6ECD2, PAPER = 0xEBDDBB, BRASS = 0xD9A441, RED = 0xD8412F, TEAL = 0x1F6F78, GREEN = 0x4C9A4F, MUTE = 0x7E7763, WHITE = 0xFFFFFF, DARK = 0x10242B };
typedef enum { SMALL, BODY, TITLE } FontId;
typedef enum { LEFT, CENTER, RIGHT } Align;
typedef enum { ON_TOP, ON_TOP_RIGHT_EYE, ON_BOTTOM } Target;
// --- backend: life cycle, screens, primitives
bool plat_init(void);
void plat_exit(void);
void frame_begin(void);
void frame_end(void);
double clock_seconds(void);
float depth_slider(void);                 // 0..1
void target(Target t, u32 clear);         // clear a screen and draw on it
typedef int SceneFn(Vert *out, int max, Camera *cam); // fills in the triangles and the camera
void draw_scene(Target t, SceneFn *fn, u32 sky, float iod, bool build);
float font_width(FontId f, const char *s);
void font_draw(FontId f, float x, float y, u32 color, const char *s);
void storage_ready(void);                 // make the save folder
void storage_changed(void);               // called after files are written or removed
// --- drawing
float text(FontId f, float x, float y, Align a, u32 color, const char *fmt, ...) __attribute__((format(printf, 6, 7)));
float text_width(FontId f, const char *s);
void text_wrap(FontId f, float x, float y, float w, float lead, u32 color, const char *s);
void rect(float x, float y, float w, float h, u32 c);
void rrect(float x, float y, float w, float h, float r, u32 c);
void circle(float x, float y, float r, u32 c);
void line(float x0, float y0, float x1, float y1, float w, u32 c);
void tri2(float x0, float y0, float x1, float y1, float x2, float y2, u32 c);
void image(int id, float x, float y, float sx, float alpha);
void star(float x, float y, float r, u32 c);
void roundel(float x, float y, float r, int mph);
void gauge(float x, float y, float r, float v, float redFrom, const char *label, const char *value);
enum { IMG_MAP, IMG_TITLE, IMG_CAB, IMG_SIDE };
// touch
typedef struct { bool down, held, up; int x, y, x0, y0; } Touch;
extern Touch tp; extern u32 kDown, kHeld, kUp; extern float stick_x; // -1..1
void input_poll(void);
bool hit(int x, int y, int w, int h);      // tapped and released inside
bool pressing(int x, int y, int w, int h); // finger down, started inside
bool button(int x, int y, int w, int h, const char *label, u32 color, bool enabled);
// options, kept in their own small file
typedef struct { uint8_t version, music, sfx, fireman; } Options; // volumes 0..5
extern Options opt;
// sound: synth.c makes the samples, the backend plays them
#define SND_RATE 22050
#define TUNE_RATE 16000
void snd_init(void); void snd_exit(void);
typedef enum { S_CHUFF, S_WHISTLE, S_CLICK, S_COIN, S_CLANK, S_BELL, S_COAL, S_BAD, N_SOUNDS } Sound;
void snd_play(Sound s, float vol, float rate);
void snd_whistle(bool on);
void snd_music(bool on);
void snd_volume(void); // options changed
int synth(int sound, s16 *out); // returns the length; out may be NULL
extern bool snd_ok;
