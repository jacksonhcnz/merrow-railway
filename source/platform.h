// 3DS drawing, input and sound helpers.
#pragma once
#include <3ds.h>
#include <citro2d.h>
#include "scene.h"
#define RGB(h) C2D_Color32(((h) >> 16) & 255, ((h) >> 8) & 255, (h) & 255, 255)
#define RGBA(h, a) C2D_Color32(((h) >> 16) & 255, ((h) >> 8) & 255, (h) & 255, a)
enum { INK = 0x17323B, CREAM = 0xF6ECD2, PAPER = 0xEBDDBB, BRASS = 0xD9A441, RED = 0xD8412F, TEAL = 0x1F6F78, GREEN = 0x4C9A4F, MUTE = 0x7E7763, WHITE = 0xFFFFFF, DARK = 0x10242B };
typedef enum { SMALL, BODY, TITLE } FontId;
typedef enum { LEFT, CENTER, RIGHT } Align;
extern C3D_RenderTarget *topL, *topR, *bot;
bool gfx_init(void);
void gfx_exit(void);
void draw_scene(C3D_RenderTarget *t, const Drive *d, float look, float pan, float time, float iod, bool build);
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
extern Touch tp; extern u32 kDown, kHeld;
void input_poll(void);
bool hit(int x, int y, int w, int h);      // tapped and released inside
bool pressing(int x, int y, int w, int h); // finger down, started inside
bool button(int x, int y, int w, int h, const char *label, u32 color, bool enabled);
// sound
void snd_init(void); void snd_exit(void);
typedef enum { S_CHUFF, S_WHISTLE, S_CLICK, S_COIN, S_CLANK, S_BELL, S_COAL, S_BAD, N_SOUNDS } Sound;
void snd_play(Sound s, float vol, float rate);
void snd_whistle(bool on);
void snd_music(bool on);
extern bool snd_ok, music_on;
