// Widgets shared by the 3DS and browser versions.
#include "platform.h"
#include <math.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
Touch tp; u32 kDown, kHeld, kUp; float stick_x;
Options opt = {1, 4, 5, 0};
void star(float x, float y, float r, u32 c) {
    for (int i = 0; i < 5; i++) { float a = i * 1.25664f - 1.5708f; tri2(x + cosf(a) * r, y + sinf(a) * r, x + cosf(a + 1.9f) * r * .5f, y + sinf(a + 1.9f) * r * .5f, x + cosf(a - 1.9f) * r * .5f, y + sinf(a - 1.9f) * r * .5f, c); }
}
float text_width(FontId f, const char *s) { return font_width(f, s); }
float text(FontId f, float x, float y, Align a, u32 color, const char *fmt, ...) {
    char s[160]; va_list v; va_start(v, fmt); vsnprintf(s, sizeof s, fmt, v); va_end(v);
    float w = font_width(f, s); if (a == CENTER) x -= w / 2; else if (a == RIGHT) x -= w;
    font_draw(f, floorf(x), floorf(y), color, s); return w;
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
