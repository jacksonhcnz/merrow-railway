#include "scene.h"
#include <math.h>
#include <string.h>
typedef struct { float x, y, z; } V3;
static Vert *O; static int N, MAXN; static V3 E; static uint32_t FOG; static float FAR_ = 420; static const Drive *D; static float LIT = 1; // LIT darkens things inside tunnels

static uint32_t hsh(uint32_t a) { a ^= a >> 16; a *= 0x7feb352d; a ^= a >> 15; a *= 0x846ca68b; return a ^ (a >> 16); }
static float hf(uint32_t a) { return (hsh(a) & 0xffff) / 65535.0f; }
static uint32_t shade(uint32_t c, float k) {
    int r = ((c >> 16) & 255) * k, g = ((c >> 8) & 255) * k, b = (c & 255) * k;
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return r << 16 | g << 8 | b;
}
static uint32_t mix(uint32_t a, uint32_t b, float t) {
    if (t <= 0) return a;
    if (t >= 1) return b;
    int r = 0; for (int s = 0; s < 24; s += 8) { int x = (a >> s) & 255, y = (b >> s) & 255; r |= (int)(x + (y - x) * t) << s; } return r;
}
static inline void put(V3 p, uint32_t c, int a) { O[N++] = (Vert){p.x - E.x, p.y - E.y, p.z - E.z, c >> 16, c >> 8, c, a}; }
static void quadA(V3 a, V3 b, V3 c, V3 d, uint32_t col, int al, bool fog) {
    if (N + 6 > MAXN) return;
    if (fog) { float x = a.x - E.x, z = a.z - E.z, q = sqrtf(x * x + z * z) / FAR_; col = mix(col, FOG, q * q * 1.05f); }
    if (LIT < 1) col = shade(col, LIT);
    put(a, col, al); put(b, col, al); put(c, col, al); put(a, col, al); put(c, col, al); put(d, col, al);
}
static void quad(V3 a, V3 b, V3 c, V3 d, uint32_t col) { quadA(a, b, c, d, col, 255, true); }
static void tri(V3 a, V3 b, V3 c, uint32_t col) {
    if (N + 3 > MAXN) return;
    float x = a.x - E.x, z = a.z - E.z, q = sqrtf(x * x + z * z) / FAR_; col = mix(col, FOG, q * q * 1.05f);
    if (LIT < 1) col = shade(col, LIT);
    put(a, col, 255); put(b, col, 255); put(c, col, 255);
}
// A frame that sits on the track: s along, lat to the right, h up.
typedef struct { V3 o; float fx, fz, roll; } Fr; // roll leans everything over about the rails
static Fr frame(float s) {
    Samp p = drive_at(D, s); Fr f = {{p.x, p.y, p.z}, sinf(p.h), cosf(p.h)};
    float end = (D->ns - 1) * STEP, over = s < 0 ? s : s > end ? s - end : 0; // the line runs on straight past both ends
    f.o.x += f.fx * over; f.o.z += f.fz * over; return f;
}
static V3 at(const Fr *f, float along, float lat, float h) {
    if (f->roll != 0) { float c = cosf(f->roll), s = sinf(f->roll), l = lat * c + h * s; h = h * c - lat * s; lat = l; }
    return (V3){f->o.x + f->fx * along + f->fz * lat, f->o.y + h, f->o.z + f->fz * along - f->fx * lat};
}
// Box in a track frame. Faces get fixed shades so everything reads without lighting.
static void box(const Fr *f, float s0, float s1, float l0, float l1, float h0, float h1, uint32_t c) {
    V3 a = at(f, s0, l0, h0), b = at(f, s0, l1, h0), e = at(f, s1, l0, h0), g = at(f, s1, l1, h0);
    V3 A = a, B = b, X = e, G = g; float dh = h1 - h0; A.y += dh; B.y += dh; X.y += dh; G.y += dh;
    if (f->roll != 0) { A = at(f, s0, l0, h1); B = at(f, s0, l1, h1); X = at(f, s1, l0, h1); G = at(f, s1, l1, h1); }
    quad(a, b, B, A, shade(c, 0.82f)); quad(e, g, G, X, shade(c, 0.82f));
    quad(a, e, X, A, shade(c, 0.68f)); quad(b, g, G, B, shade(c, 0.92f)); quad(A, B, G, X, shade(c, 1.08f));
}
static void disc(const Fr *f, float s, float lat, float h, float r, uint32_t c) {
    V3 m = at(f, s, lat, h);
    for (int i = 0; i < 10; i++) {
        float a = i * 0.6283f, b = a + 0.6283f;
        tri(m, at(f, s, lat + cosf(a) * r, h + sinf(a) * r), at(f, s, lat + cosf(b) * r, h + sinf(b) * r), c);
    }
}
static void digit(const Fr *f, float s, float lat, float h, int n, float w, uint32_t c) {
    static const uint8_t seg[10] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    float t = w * 0.26f, k = w; int m = seg[n];
    #define R(x0, x1, y0, y1) quad(at(f, s, lat + (x0), h + (y0)), at(f, s, lat + (x1), h + (y0)), at(f, s, lat + (x1), h + (y1)), at(f, s, lat + (x0), h + (y1)), c)
    if (m & 1) R(0, w, 2 * k - t, 2 * k);
    if (m & 2) R(w - t, w, k, 2 * k);
    if (m & 4) R(w - t, w, 0, k);
    if (m & 8) R(0, w, 0, t);
    if (m & 16) R(0, t, 0, k);
    if (m & 32) R(0, t, k, 2 * k);
    if (m & 64) R(0, w, k - t / 2, k + t / 2);
}
typedef struct { uint32_t grass, grass2, far_, leaf, leaf2, sky, haze, ballast; } Pal;
static const Pal PALS[N_WEATHERS] = {
    {0x7DB04A, 0x6CA044, 0x8FB36A, 0x3E7D43, 0x5A9A3C, 0x6FC3EA, 0xCDEBF2, 0x9C9287},
    {0x9C9A4A, 0x8A8A48, 0xB08A6A, 0x5C6B3A, 0xB0672E, 0xF08A5B, 0xFBD3A0, 0x9A8478},
    {0x5F8F55, 0x54824F, 0x7C9A86, 0x35634A, 0x47784A, 0x8FA6B5, 0xBCC9CE, 0x7F7D7C},
    {0xEAF1F5, 0xDCE7EF, 0xD5E0EA, 0x4B7466, 0xE6EFF4, 0xB3C6D8, 0xE4ECF2, 0xC9CED4},
    {0x86A08A, 0x7D9783, 0xC9D2D3, 0x5F7F69, 0x6B8A70, 0xD7DEDF, 0xC9D2D3, 0x8A857E}, // fog: the hills are lost in it
    {0xA7A24C, 0x98964A, 0xC59A5C, 0xD8792B, 0xC9502C, 0x8FC1DC, 0xEBD9B8, 0x9A8E80}, // autumn
};
uint32_t scene_sky(int w) { return PALS[w % N_WEATHERS].haze; }

static int SEA;
static float ramp(float v) { v = v < 0 ? 0 : v > 1 ? 1 : v; return v * v * (3 - 2 * v); }
// How far a place is into a feature: 1 inside it, fading to 0 over `edge` metres outside.
static float within(int type, float s, float edge) {
    float m = 0;
    for (int i = 0; i < D->nf; i++) if (D->feat[i].type == type) { const Feat *f = &D->feat[i]; float o = s < f->s0 ? f->s0 - s : s > f->s1 ? s - f->s1 : 0, v = o <= 0 ? 1 : ramp(1 - o / edge); if (v > m) m = v; }
    return m;
}
// Valleys start inside the bridge so its ends rest on the bank.
static float valley(float s) {
    float m = 0;
    for (int i = 0; i < D->nf; i++) if (D->feat[i].type == FT_BRIDGE) { float in = fminf(s - D->feat[i].s0, D->feat[i].s1 - s), v = ramp(in / 14); if (v > m) m = v; }
    return m;
}
// Daylight on the track: dim in a tunnel, with a glow near each mouth and round our lamp.
static float light(float s, float cab) {
    for (int i = 0; i < D->nf; i++) if (D->feat[i].type == FT_TUNNEL && s > D->feat[i].s0 && s < D->feat[i].s1) {
        float in = fminf(s - D->feat[i].s0, D->feat[i].s1 - s), v = .14f + .8f * expf(-in / 9), lamp = .5f - fabsf(s - cab - 14) * .014f; return fminf(1, fmaxf(v, lamp));
    }
    return 1;
}
static float ground0(float s, float lat);
static float ground(float s, float lat) {
    float h = ground0(s, lat), a = fabsf(lat), v;
    if (!D->nf) return h;
    if ((v = within(FT_CROSSING, s, 22)) > 0 && !(SEA && lat * SEA > 24)) h += (-.3f - h) * v; // roads cross on the level
    if ((v = valley(s)) > 0) { float floor_ = SEA ? -5 : -7.5f; if (h > floor_) h += (floor_ - h) * v; }
    if (a > 5 && (v = within(FT_TUNNEL, s, 45)) > 0) { float top = a < 13 ? 7.2f + (a - 4.4f) * .25f : a < 30 ? 9.4f + (a - 13) * .15f : a < 62 ? 12 - (a - 30) * .06f : 10; h += (top - h) * v; }
    return h;
}
static float ground0(float s, float lat) {
    float a = fabsf(lat);
    if (a < 4) return -0.25f;
    if (SEA && lat * SEA > 24) return -5.0f;
    float k = (a - 4) / 34; if (k > 1) k = 1;
    if (D->shunt && a < 22) k = 0;
    float n = sinf(s * 0.021f + lat * 0.03f) + sinf(s * 0.0083f - lat * 0.05f + 2) + sinf(s * 0.05f + lat) * 0.25f;
    return -0.5f + k * n * 3.6f + (a > 60 && !(SEA && lat * SEA > 0) ? (a - 60) * 0.12f : 0);
}
static void tree(const Fr *f, float lat, float h, float sz, uint32_t c, bool pine) {
    box(f, -0.2f * sz, 0.2f * sz, lat - 0.2f * sz, lat + 0.2f * sz, h, h + 1.4f * sz, 0x6B4A32);
    int layers = pine ? 3 : 2;
    for (int L = 0; L < layers; L++) {
        float y0 = h + (pine ? 1.0f + L * 1.3f : 1.1f + L * 1.5f) * sz, y1 = y0 + (pine ? 2.3f : L ? 1.1f : 1.9f) * sz;
        float r = (pine ? 1.7f - L * 0.45f : L ? 1.7f : 1.25f) * sz, r2 = pine ? 0 : (L ? 0.5f : 1.7f) * sz;
        for (int i = 0; i < 5; i++) {
            float a = i * 1.2566f, b = a + 1.2566f; uint32_t k = shade(c, 0.78f + 0.09f * ((i * 2) % 5) + L * 0.05f);
            V3 p = at(f, cosf(a) * r, lat + sinf(a) * r, y0), q = at(f, cosf(b) * r, lat + sinf(b) * r, y0);
            if (pine) tri(p, q, at(f, 0, lat, y1), k);
            else quad(p, q, at(f, cosf(b) * r2, lat + sinf(b) * r2, y1), at(f, cosf(a) * r2, lat + sinf(a) * r2, y1), k);
        }
        if (!pine && L) for (int i = 0; i < 5; i++) { float a = i * 1.2566f, b = a + 1.2566f; tri(at(f, cosf(a) * r2, lat + sinf(a) * r2, y1), at(f, cosf(b) * r2, lat + sinf(b) * r2, y1), at(f, 0, lat, y1 + 0.25f * sz), shade(c, 1.15f)); }
    }
}
static void house(const Fr *f, float lat, float h, uint32_t wall, uint32_t roof, float w, float l, bool snow) {
    float s0 = -l / 2, s1 = l / 2, a = lat - w / 2, b = lat + w / 2, e = h + 3.0f, top = e + 2.2f;
    box(f, s0, s1, a, b, h - 1, e, wall);
    if (snow) roof = 0xF4F8FA;
    quad(at(f, s0 - .3f, a - .4f, e - .2f), at(f, s1 + .3f, a - .4f, e - .2f), at(f, s1 + .3f, lat, top), at(f, s0 - .3f, lat, top), shade(roof, 0.85f));
    quad(at(f, s0 - .3f, b + .4f, e - .2f), at(f, s1 + .3f, b + .4f, e - .2f), at(f, s1 + .3f, lat, top), at(f, s0 - .3f, lat, top), roof);
    tri(at(f, s0, a, e), at(f, s0, b, e), at(f, s0, lat, top), shade(wall, 0.85f));
    tri(at(f, s1, a, e), at(f, s1, b, e), at(f, s1, lat, top), shade(wall, 0.85f));
    box(f, s1 - 1.4f, s1 - .7f, lat - .35f, lat + .35f, top - .8f, top + .8f, 0x9A5B45);
    float in = lat > 0 ? a - .04f : b + .04f; // windows and door face the railway
    for (int i = 0; i < 3; i++) {
        float x = s0 + l * (0.2f + 0.3f * i); bool door = i == 1;
        quad(at(f, x - .45f, in, h + (door ? 0 : 1.1f)), at(f, x + .45f, in, h + (door ? 0 : 1.1f)), at(f, x + .45f, in, h + 2.2f), at(f, x - .45f, in, h + 2.2f), door ? roof : D->q.weather == W_CLEAR ? 0x4C6E86 : 0xFFD982);
    }
}
static void person(const Fr *f, float s, float lat, float h, uint32_t seed, float bob) {
    static const uint32_t coat[6] = {0xC8483C, 0x2F7FD0, 0xF2B233, 0x7A3B78, 0x27A08A, 0xF4EBD2};
    static const uint32_t skin[4] = {0xF0C9A4, 0xC98F62, 0x8A5A3C, 0xE0AE84};
    h += bob;
    box(f, s - .18f, s + .18f, lat - .22f, lat + .22f, h, h + 1.15f, coat[hsh(seed) % 6]);
    box(f, s - .14f, s + .14f, lat - .14f, lat + .14f, h + 1.15f, h + 1.48f, skin[hsh(seed + 5) & 3]);
    if (seed & 1) box(f, s - .2f, s + .2f, lat - .2f, lat + .2f, h + 1.48f, h + 1.6f, shade(coat[hsh(seed + 9) % 6], .7f));
}
static void wagon(const Fr *f, float lat, int color, bool marked, float t) {
    static const uint32_t col[4] = {0xC8483C, 0x3A7FC4, 0xEDB52F, 0x4A9A55};
    float L = WAGON_LEN - 0.7f; uint32_t c = col[color & 3];
    box(f, 0.3f, L, lat - 1.15f, lat + 1.15f, 0.75f, 1.05f, 0x3A3431);
    for (int i = 0; i < 2; i++) for (int k = -1; k <= 1; k += 2) box(f, 1.4f + i * 4.6f, 2.4f + i * 4.6f, lat + k * .75f - .08f, lat + k * .75f + .08f, 0.15f, 1.0f, 0x28231F);
    if (color == 0) { box(f, 0.5f, L - .2f, lat - 1.2f, lat + 1.2f, 1.05f, 3.0f, c); box(f, 0.3f, L, lat - 1.0f, lat + 1.0f, 3.0f, 3.25f, 0xE8E2D6); }
    else if (color == 1) for (int i = 0; i < 8; i++) {
        float a = i * .7854f, b = a + .7854f, r = 1.0f; V3 p = at(f, .7f, lat + cosf(a) * r, 2 + sinf(a) * r), q = at(f, .7f, lat + cosf(b) * r, 2 + sinf(b) * r), P = at(f, L - .4f, lat + cosf(a) * r, 2 + sinf(a) * r), Q = at(f, L - .4f, lat + cosf(b) * r, 2 + sinf(b) * r);
        quad(p, q, Q, P, shade(c, 0.8f + 0.3f * sinf(a + .4f))); tri(p, q, at(f, .7f, lat, 2), shade(c, .75f)); tri(P, Q, at(f, L - .4f, lat, 2), shade(c, .75f));
    }
    else if (color == 2) { box(f, 0.5f, L - .2f, lat - 1.2f, lat + 1.2f, 1.05f, 2.0f, c); box(f, .8f, L - .5f, lat - .9f, lat + .9f, 2.0f, 2.35f, 0x4A4744); }
    else { box(f, 0.5f, L - .2f, lat - 1.2f, lat + 1.2f, 1.05f, 2.3f, c); for (int i = 0; i < 3; i++) box(f, 1 + i * 2.4f, 2.8f + i * 2.4f, lat - .8f, lat + .8f, 2.3f, 3.0f, 0xB98A55); }
    if (marked) { float y = 4.6f + .2f * sinf(t * 4); V3 p = at(f, L / 2, lat, y - .7f); tri(p, at(f, L / 2, lat - .7f, y + .3f), at(f, L / 2, lat + .7f, y + .3f), 0xFFD23C); }
}
static float RAILCAB;
static void rails(float s0, float s1, float step, int siding, uint32_t rail) {
    for (float s = s0; s < s1; s += step) {
        LIT = light(s + step / 2, RAILCAB); Fr a = frame(s), b = frame(s + step); float o0 = siding < 0 ? 0 : siding_off(siding, s - YARD0), o1 = siding < 0 ? 0 : siding_off(siding, s + step - YARD0);
        if (siding >= 0) { quad(at(&a, 0, o0 - 1.5f, -.14f), at(&a, 0, o0 + 1.5f, -.14f), at(&b, 0, o1 + 1.5f, -.14f), at(&b, 0, o1 - 1.5f, -.14f), 0x8C837A); }
        for (int k = -1; k <= 1; k += 2) {
            float l = k * .72f;
            quad(at(&a, 0, o0 + l - .05f, .16f), at(&a, 0, o0 + l + .05f, .16f), at(&b, 0, o1 + l + .05f, .16f), at(&b, 0, o1 + l - .05f, .16f), rail);
            if (s < s0 + 60) quad(at(&a, 0, o0 + l - k * .05f, 0), at(&a, 0, o0 + l - k * .05f, .16f), at(&b, 0, o1 + l - k * .05f, .16f), at(&b, 0, o1 + l - k * .05f, 0), 0x6A4B3C);
        }
    }
}
static void station(const Mark *m, const Pal *P, float t, bool terminus) {
    Fr f = frame(m->s - 30); float side = SEA > 0 ? -1 : 1; uint32_t id = m->station; bool snow = D->q.weather == W_SNOW;
    static const uint32_t roofs[4] = {0xB3473B, 0x2F6E78, 0x6B4A86, 0xC07A2C};
    uint32_t roof = roofs[id & 3], cream = 0xF1E4C6;
    float a = 1.75f * side, b = 7.5f * side, lo = a < b ? a : b, hi = a < b ? b : a;
    for (int i = 0; i < 6; i++) box(&f, -38 + i * 17, -38 + (i + 1) * 17, lo, hi, -.4f, .9f, snow ? 0xE9EEF2 : 0xB9AE9C);
    float e = a + side * .25f; quad(at(&f, -38, a, .92f), at(&f, 64, a, .92f), at(&f, 64, e, .92f), at(&f, -38, e, .92f), 0xF7F3E6);
    house(&f, 11.0f * side, 1, cream, roof, 6, 16, snow);
    // Canopy with a striped valance.
    box(&f, -9, 9, side > 0 ? 3.6f : -8, side > 0 ? 8 : -3.6f, 4.0f, 4.15f, roof);
    for (int i = 0; i < 9; i++) quad(at(&f, -9 + i * 2, 3.58f * side, 3.6f), at(&f, -7 + i * 2, 3.58f * side, 3.6f), at(&f, -7 + i * 2, 3.58f * side, 4.05f), at(&f, -9 + i * 2, 3.58f * side, 4.05f), i & 1 ? cream : roof);
    for (int i = -1; i <= 1; i += 2) box(&f, i * 8 - .1f, i * 8 + .1f, 4 * side - .1f, 4 * side + .1f, .9f, 4, 0x3F5B52);
    int crowd = m->done ? 2 : 8;
    for (int i = 0; i < crowd; i++) person(&f, -22 + i * 10.5f + hf(id * 31 + i) * 5, (3.4f + hf(id + i * 7) * 2.6f) * side, .9f, id * 13 + i, D->boarding >= 0 ? fabsf(sinf(t * 7 + i)) * .12f : 0);
    for (int i = 0; i < 3; i++) box(&f, -24 + i * 24, -22.8f + i * 24, 6.4f * side - .3f, 6.4f * side + .3f, .9f, 1.5f, i & 1 ? 0xD0587A : 0xE8A23A); // flower tubs
    if (m->value || !terminus) { // stop marker beside the track, chequered
        Fr k = frame(m->s + 2.5f); box(&k, 0, .1f, 1.5f * side - .05f, 1.5f * side + .05f, 0, 3, 0x333333);
        for (int i = 0; i < 4; i++) quad(at(&k, 0, (1.2f + (i & 1) * .35f) * side, 2.6f + (i >> 1) * .35f), at(&k, 0, (1.55f + (i & 1) * .35f) * side, 2.6f + (i >> 1) * .35f), at(&k, 0, (1.55f + (i & 1) * .35f) * side, 2.95f + (i >> 1) * .35f), at(&k, 0, (1.2f + (i & 1) * .35f) * side, 2.95f + (i >> 1) * .35f), ((i ^ (i >> 1)) & 1) ? 0x202020 : 0xFFFFFF);
    }
    (void)P;
}
// ---- tunnels, bridges and crossings
static const float ARCH[7][2] = {{-3.1f, -.3f}, {-3.1f, 3.3f}, {-2.0f, 4.9f}, {0, 5.5f}, {2.0f, 4.9f}, {3.1f, 3.3f}, {3.1f, -.3f}};
static void tunnel(const Feat *t, float cab) {
    static const uint32_t stone[4] = {0xB5A58C, 0xA8705A, 0x9AA0A0, 0xB08A62}; uint32_t c = stone[t->style], cap = D->q.weather == W_SNOW ? 0xF4F8FA : shade(c, 1.12f);
    int n = (int)((t->s1 - t->s0) / 7) + 1; float L = (t->s1 - t->s0) / n;
    for (int i = 0; i < n; i++) {
        float s = t->s0 + i * L; if (fabsf(s - cab) > FAR_) continue;
        Fr a = frame(s), b = frame(s + L); float la = light(s + .1f, cab), lb = light(s + L - .1f, cab);
        for (int k = 0; k < 6; k++) { LIT = (la + lb) / 2 * (i & 1 ? 1 : .88f); quadA(at(&a, 0, ARCH[k][0], ARCH[k][1]), at(&a, 0, ARCH[k + 1][0], ARCH[k + 1][1]), at(&b, 0, ARCH[k + 1][0], ARCH[k + 1][1]), at(&b, 0, ARCH[k][0], ARCH[k][1]), shade(0x9C8372, .8f + .06f * k), 255, false); }
        LIT = 1;
    }
    for (int e = 0; e < 2; e++) { // a stone face at each mouth
        Fr f = frame(e ? t->s1 : t->s0); float o = e ? .06f : -.06f, top = 8.2f;
        for (int k = -1; k <= 1; k += 2) quad(at(&f, 0, k * 3.1f, -1), at(&f, 0, k * 9.5f, -1), at(&f, 0, k * 9.5f, top), at(&f, 0, k * 3.1f, top), c);
        for (int k = 1; k < 5; k++) quad(at(&f, 0, ARCH[k][0], ARCH[k][1]), at(&f, 0, ARCH[k + 1][0], ARCH[k + 1][1]), at(&f, 0, ARCH[k + 1][0], top), at(&f, 0, ARCH[k][0], top), c);
        for (int k = 0; k < 6; k++) quad(at(&f, o, ARCH[k][0], ARCH[k][1]), at(&f, o, ARCH[k + 1][0], ARCH[k + 1][1]), at(&f, o, ARCH[k + 1][0] * 1.17f, k == 5 ? -.3f : ARCH[k + 1][1] * 1.1f), at(&f, o, ARCH[k][0] * 1.17f, k ? ARCH[k][1] * 1.1f : -.3f), shade(c, k & 1 ? .78f : .86f));
        box(&f, -.5f, .5f, -9.9f, 9.9f, top, top + .5f, cap);
        for (int k = -1; k <= 1; k += 2) box(&f, -.5f, .5f, k * 8.6f - .8f, k * 8.6f + .8f, -1, top + 1.1f, shade(c, .92f));
    }
}
static void bridge(const Feat *b, float cab) {
    bool steel = b->style & 1; float base = SEA ? -5.5f : -8; uint32_t stone = b->style & 2 ? 0xB06A50 : 0xB9AB92, iron = b->style & 2 ? 0xA8402F : 0x3F7C6C;
    int n = (int)((b->s1 - b->s0) / 9) + 1; float L = (b->s1 - b->s0) / n;
    for (int i = 0; i < n; i++) {
        float s = b->s0 + i * L; if (fabsf(s - cab) > FAR_) continue;
        Fr f = frame(s), g = frame(s + L);
        #define SPAN(la, ha, lb, hb, c) quad(at(&f, 0, la, ha), at(&f, 0, lb, hb), at(&g, 0, lb, hb), at(&g, 0, la, ha), c)
        SPAN(-2.7f, -.09f, 2.7f, -.09f, steel ? 0x6B625A : 0x9C9287); // deck
        for (int k = -1; k <= 1; k += 2) {
            float x = k * 2.7f, y = k * 3.0f;
            if (steel) {
                SPAN(x, -1.3f, x, .5f, shade(iron, .8f)); SPAN(x, .5f, y, .5f, iron); SPAN(x, 2.5f, y, 2.5f, iron); SPAN(x, 2.25f, x, 2.5f, shade(iron, .85f));
                box(&f, 0, .3f, x < y ? x : y, x < y ? y : x, .5f, 2.4f, iron);
                float d = .3f; V3 p = at(&f, 0, x, i & 1 ? .5f : 2.3f), q = at(&g, 0, x, i & 1 ? 2.3f : .5f), P = p, Q = q; P.y += d; Q.y += d; quad(p, q, Q, P, shade(iron, .9f)); // zigzag bracing
            } else { SPAN(x, -1.6f, x, .75f, shade(stone, .82f)); SPAN(y, -1.6f, y, .75f, shade(stone, .7f)); SPAN(x, .75f, y, .75f, D->q.weather == W_SNOW ? 0xF4F8FA : shade(stone, 1.1f)); }
        }
        if (i) { float w = steel ? .5f : .9f; box(&f, -w, w, -2.5f, 2.5f, base, -1.2f, shade(stone, .9f)); }
        #undef SPAN
    }
    for (int e = 0; e < 2; e++) { Fr f = frame(e ? b->s1 : b->s0); float o = e ? -1 : 0; box(&f, o - .6f, o + 1.6f, -3.6f, -2.6f, -2, 1.4f, stone); box(&f, o - .6f, o + 1.6f, 2.6f, 3.6f, -2, 1.4f, stone); }
}
static void crossing(const Feat *c, float t) {
    Fr f = frame((c->s0 + c->s1) / 2); float mid = (c->s0 + c->s1) / 2, w = 3.2f; uint32_t road = D->q.weather == W_SNOW ? 0xC4CBD2 : 0x5E5C5E; uint32_t h = hsh((uint32_t)(c->style * 31 + D->q.line * 7 + 3));
    for (int k = -1; k <= 1; k += 2) {
        float end = SEA == k ? 23 : 110, l = 2.3f, ph = -.05f;
        while (l < end) { float m = l + (l < 20 ? 6 : 15); if (m > end) m = end; float q = ground(mid, k * m) + .22f; quad(at(&f, -w, k * l, ph), at(&f, w, k * l, ph), at(&f, w, k * m, q), at(&f, -w, k * m, q), road); if (l > 5) quad(at(&f, -.12f, k * l, ph + .04f), at(&f, .12f, k * l, ph + .04f), at(&f, .12f, k * (l + (m - l) * .5f), (ph + q) / 2 + .04f), at(&f, -.12f, k * (l + (m - l) * .5f), (ph + q) / 2 + .04f), 0xF1E9D2); l = m; ph = q; }
        quad(at(&f, -w, k * .85f, .12f), at(&f, w, k * .85f, .12f), at(&f, w, k * 2.4f, -.02f), at(&f, -w, k * 2.4f, -.02f), 0x7D6148);
        // Gate shut across the road, with its red target and a pair of winking lamps.
        float g = k * 4.3f; for (int i = 0; i < 3; i++) box(&f, -w - .3f, w + .3f, g - .05f, g + .05f, .3f + i * .42f, .45f + i * .42f, 0xF7F4EA);
        for (int i = -1; i <= 1; i++) box(&f, i * w - .1f, i * w + .1f, g - .09f, g + .09f, -.3f, i ? 1.7f : 1.35f, 0xF7F4EA);
        for (int i = 0; i < 8; i++) { float a = i * .7854f, b = a + .7854f; tri(at(&f, 0, g + k * .08f, .85f), at(&f, cosf(a) * .45f, g + k * .08f, .85f + sinf(a) * .45f), at(&f, cosf(b) * .45f, g + k * .08f, .85f + sinf(b) * .45f), 0xD8362C); tri(at(&f, 0, g - k * .08f, .85f), at(&f, cosf(a) * .45f, g - k * .08f, .85f + sinf(a) * .45f), at(&f, cosf(b) * .45f, g - k * .08f, .85f + sinf(b) * .45f), 0xD8362C); }
        float ps = -k * (w + .9f); box(&f, ps - .07f, ps + .07f, g - .07f, g + .07f, -.3f, 2.9f, 0x3A3A3A); box(&f, ps - .08f, ps + .08f, g - .65f, g + .65f, 2.3f, 2.95f, 0x222222);
        bool blink = fmodf(t, 1) < .5f; for (int i = -1; i <= 1; i += 2) for (int v = -1; v <= 1; v += 2) disc(&f, ps + v * .1f, g + i * .33f, 2.62f, .2f, (i > 0) == blink ? 0xFF4030 : 0x5A1C18);
        // Somebody waiting: a car, a tractor or a delivery van.
        uint32_t who = hsh(h + k + 1); static const uint32_t paint[5] = {0x2F7FD0, 0xE8A23A, 0x4A9A55, 0xC8483C, 0xF1E4C6}; uint32_t col = paint[who % 5]; int kind = (who >> 4) % 3; float x = -k * 1.4f, n = k * 6.0f, o = k * (kind == 1 ? 9.2f : 10.2f), lo = n < o ? n : o, hi = n < o ? o : n, y = ground(mid, k * 8) + .2f;
        for (int i = 0; i < 2; i++) for (int v = -1; v <= 1; v += 2) { float r = kind == 1 && i ? .75f : .38f, wl = i ? o - k * 1.0f : n + k * .8f; box(&f, x + v * .8f - .14f, x + v * .8f + .14f, wl - r, wl + r, y, y + r * 1.8f, 0x242424); }
        if (kind == 0) { box(&f, x - .85f, x + .85f, lo, hi, y + .35f, y + 1.05f, col); box(&f, x - .7f, x + .7f, lo + 1.1f, hi - .8f, y + 1.05f, y + 1.65f, 0x86AFC0); box(&f, x - .72f, x + .72f, lo + 1.1f, hi - .8f, y + 1.65f, y + 1.75f, col); }
        else if (kind == 1) { box(&f, x - .4f, x + .4f, lo, hi, y + .6f, y + 1.4f, 0xC8483C); float cx_ = o - k * .9f; box(&f, x - .6f, x + .6f, cx_ - .65f, cx_ + .65f, y + 2.4f, y + 2.5f, 0x7A2A22); box(&f, x - .2f, x + .2f, cx_ - .2f, cx_ + .2f, y + 1.4f, y + 2.4f, 0x2F6E78); }
        else { box(&f, x - .95f, x + .95f, lo, hi, y + .4f, y + 1.3f, col); float a = n + k * 1.0f; box(&f, x - .95f, x + .95f, a < o ? a : o, a < o ? o : a, y + 1.3f, y + 2.5f, col); box(&f, x - .8f, x + .8f, (n + k * .3f) < a ? n + k * .3f : a, (n + k * .3f) < a ? a : n + k * .3f, y + 1.3f, y + 2.0f, 0x86AFC0); }
    }
    quad(at(&f, -w, -.6f, .12f), at(&f, w, -.6f, .12f), at(&f, w, .6f, .12f), at(&f, -w, .6f, .12f), 0x7D6148);
    float hs = SEA > 0 ? -1 : 1; Fr k = frame(mid + 11); house(&k, hs * 11, -.3f, 0xF1E4C6, 0x54707C, 5, 7, D->q.weather == W_SNOW); // keeper's cottage
}
static void signal_post(const Mark *m) {
    Fr f = frame(m->s); float l = -2.6f; bool go = m->clear;
    box(&f, -.1f, .1f, l - .1f, l + .1f, -.3f, 6.2f, 0xEDEDE6); box(&f, -.13f, .13f, l - .13f, l + .13f, -.3f, 1.2f, 0x2B2B2B);
    float dx = go ? 1.15f : 1.5f, dy = go ? 1.0f : 0; // arm drops to clear
    V3 a = at(&f, -.15f, l, 5.6f), b = at(&f, -.15f, l - dx, 5.6f - dy), c = at(&f, -.15f, l - dx, 6.0f - dy), d = at(&f, -.15f, l, 6.0f);
    quad(a, b, c, d, 0xD8362C);
    float u = .68f, v = .84f;
    quad(at(&f, -.17f, l - dx * u, 5.6f - dy * u), at(&f, -.17f, l - dx * v, 5.6f - dy * v), at(&f, -.17f, l - dx * v, 6.0f - dy * v), at(&f, -.17f, l - dx * u, 6.0f - dy * u), 0xFFFFFF);
    disc(&f, -.2f, l + .4f, 5.7f, .34f, 0x222222); disc(&f, -.22f, l + .4f, 5.7f, .26f, go ? 0x3CF07A : 0xFF4030);
}
// A flat eight-sided puff facing the camera, for steam and clouds.
static void puff(V3 p, float cy, float sy, float w, float h, uint32_t c, int al) {
    if (N + 24 > MAXN) return;
    for (int i = 0; i < 8; i++) for (int k = 0; k < 3; k++) {
        float a = (i + (k == 2)) * .785398f + .39f, x = k ? cosf(a) * w : 0, y = k ? sinf(a) * h : 0;
        put((V3){p.x + cy * x, p.y + y, p.z - sy * x}, c, al);
    }
}
// One of our own coaches, 15 m long, starting at the frame.
static void wheel(const Fr *f, float s, float l, float r, float turn, uint32_t c);
static void coach(const Fr *f, uint32_t body) {
    box(f, 0, 14.4f, -1.2f, 1.2f, .8f, 1.0f, 0x2B2624); box(f, 0, 14.4f, -1.3f, 1.3f, 1.0f, 2.0f, body); box(f, 0, 14.4f, -1.3f, 1.3f, 2.0f, 3.3f, 0xF1E4C6); box(f, -.1f, 14.5f, -1.4f, 1.4f, 3.3f, 3.55f, 0x4A4744);
    for (int i = 0; i < 6; i++) for (int k = -1; k <= 1; k += 2) quad(at(f, .8f + i * 2.25f, k * 1.32f, 2.2f), at(f, 2.4f + i * 2.25f, k * 1.32f, 2.2f), at(f, 2.4f + i * 2.25f, k * 1.32f, 3.0f), at(f, .8f + i * 2.25f, k * 1.32f, 3.0f), D->q.weather == W_CLEAR ? 0x4C6E86 : 0xFFD982);
    for (int i = 0; i < 4; i++) { float x = i < 2 ? 1.2f + i * 1.8f : 9.6f + (i - 2) * 1.8f; for (int k = -1; k <= 1; k += 2) wheel(f, x + .45f, k * .98f, .44f, D->wheel / .44f, 0x6B625A); }
    for (int k = 0; k < 2; k++) box(f, .9f + k * 8.4f, 4.4f + k * 8.4f, -1.12f, 1.12f, .5f, .8f, 0x28231F); // bogie frames
}
// ---- engines from outside, the crane, and what it rescues
static void tube(const Fr *f, float s0, float s1, float h, float r, uint32_t c) { // lying along the track
    for (int i = 0; i < 10; i++) {
        float a = i * .62832f, b = a + .62832f; V3 p = at(f, s0, cosf(a) * r, h + sinf(a) * r), q = at(f, s0, cosf(b) * r, h + sinf(b) * r), P = at(f, s1, cosf(a) * r, h + sinf(a) * r), Q = at(f, s1, cosf(b) * r, h + sinf(b) * r);
        quad(p, q, Q, P, shade(c, .72f + .42f * sinf(a + .5f))); tri(P, Q, at(f, s1, 0, h), shade(c, .9f)); tri(p, q, at(f, s0, 0, h), shade(c, .8f));
    }
}
static void post(const Fr *f, float s, float l, float h0, float h1, float r0, float r1, uint32_t c) { // standing up
    for (int i = 0; i < 8; i++) { float a = i * .7854f, b = a + .7854f; V3 p = at(f, s + sinf(a) * r0, l + cosf(a) * r0, h0), q = at(f, s + sinf(b) * r0, l + cosf(b) * r0, h0), P = at(f, s + sinf(a) * r1, l + cosf(a) * r1, h1), Q = at(f, s + sinf(b) * r1, l + cosf(b) * r1, h1); quad(p, q, Q, P, shade(c, .78f + .3f * cosf(a - 1))); tri(P, Q, at(f, s, l, h1), shade(c, 1.1f)); }
}
static void wheel(const Fr *f, float s, float l, float r, float turn, uint32_t c) {
    float o = l > 0 ? .06f : -.06f; V3 m = at(f, s, l, r), n = at(f, s, l + o, r);
    for (int i = 0; i < 10; i++) { float a = i * .62832f, b = a + .62832f; tri(m, at(f, s + cosf(a) * r, l, r + sinf(a) * r), at(f, s + cosf(b) * r, l, r + sinf(b) * r), 0x2B2B2B); tri(n, at(f, s + cosf(a) * r * .84f, l + o, r + sinf(a) * r * .84f), at(f, s + cosf(b) * r * .84f, l + o, r + sinf(b) * r * .84f), c); }
    for (int i = 0; i < 3; i++) { float a = turn + i * 1.0472f, x = cosf(a) * r * .82f, y = sinf(a) * r * .82f, u = -sinf(a) * .05f, v = cosf(a) * .05f; quad(at(f, s - x - u, l + o * 1.6f, r - y - v), at(f, s - x + u, l + o * 1.6f, r - y + v), at(f, s + x + u, l + o * 1.6f, r + y + v), at(f, s + x - u, l + o * 1.6f, r + y - v), shade(c, 1.35f)); }
}
static void fitting(const Fr *f, float s, int kit) { // on the front of an engine, whose buffer beam is at s
    if (kit == KIT_PLOUGH) for (int k = -1; k <= 1; k += 2) {
        quad(at(f, s + 1.5f, 0, .12f), at(f, s + .15f, k * 1.6f, .12f), at(f, s - .1f, k * 1.7f, 1.7f), at(f, s + 1.0f, 0, 1.35f), k > 0 ? 0xE9A92C : 0xD0912A);
        for (int i = 0; i < 3; i++) { float a = i * .33f + .08f, b = a + .14f; quad(at(f, s + 1.52f - 1.35f * a, k * 1.6f * a, .3f), at(f, s + 1.52f - 1.35f * b, k * 1.6f * b, .3f), at(f, s + 1.1f - 1.1f * b, k * 1.66f * b, 1.25f), at(f, s + 1.1f - 1.1f * a, k * 1.66f * a, 1.25f), 0x2B2B2B); }
    } else if (kit == KIT_LAMP) { box(f, s - .5f, s, -.32f, .32f, 1.25f, 1.9f, 0x3A3A3A); disc(f, s + .02f, 0, 1.58f, .3f, 0xFFF3B0); }
    else if (kit == KIT_BRUSH) for (int k = -1; k <= 1; k += 2) { box(f, s, s + .7f, k * .75f - .3f, k * .75f + .3f, .45f, .8f, 0x2F6E78); box(f, s + .05f, s + .65f, k * .75f - .28f, k * .75f + .28f, .02f, .45f, 0xE9B44A); }
}
// A whole engine standing at f, chimney forwards. Returns the length from buffer to buffer.
static float engine_model(const Fr *f, int e, uint32_t body, uint32_t trim, uint32_t rim, float turn, int kit, float dirt) {
    const EngineDef *d = &ENGINES[e]; const char *w = d->wheels; int lead = (w[0] - '0') / 2, n = (w[2] - '0') / 2, trail = (w[4] - '0') / 2; bool tank = strchr(w, 'T') != NULL, saddle = strchr(w, 'S') != NULL;
    float R = d->mph >= 60 ? .85f : d->mph >= 45 ? .72f : d->mph >= 35 ? .62f : .55f, sp = 2 * R + .14f, W = lead * .9f + n * sp + trail * .9f, L = W + 1.2f; if (L < 5.4f) L = 5.4f;
    float tl = tank ? 0 : 3.6f, front = (L + tl) / 2, rear = front - L, p = R + .55f, r = d->mass > 80 ? .85f : .74f, by = p + r + .1f, cabf = rear + 1.8f; uint32_t dark = 0x2E2B2C;
    body = mix(body, 0x6B5A40, dirt * .45f); trim = mix(trim, 0x6B5A40, dirt * .5f); rim = mix(rim, 0x4A4034, dirt * .5f);
    box(f, rear, front, -.7f, .7f, R * .9f, p, dark); box(f, rear, front, -1.28f, 1.28f, p, p + .1f, trim);
    float x = front - .7f - (L - 1.2f - W) / 2;
    for (int i = 0; i < lead; i++, x -= .9f) for (int k = -1; k <= 1; k += 2) wheel(f, x - .4f, k * .86f, .36f, turn * 2, rim);
    float x0 = x - sp / 2; for (int i = 0; i < n; i++, x -= sp) for (int k = -1; k <= 1; k += 2) wheel(f, x - sp / 2, k * .86f, R, turn, rim);
    for (int i = 0; i < trail; i++, x -= .9f) for (int k = -1; k <= 1; k += 2) wheel(f, x - .45f, k * .86f, .36f, turn * 2, rim);
    for (int k = -1; k <= 1; k += 2) { float cx = cosf(turn) * R * .45f, cy = R + sinf(turn) * R * .45f, l = k * 1.0f; box(f, x0 - (n - 1) * sp + cx - .1f, x0 + cx + .1f, l - .04f, l + .04f, cy - .07f, cy + .07f, 0xC9CED2); box(f, front - 1.5f, front - .5f, k * 1.12f - .18f, k * 1.12f + .18f, R * .7f, R * .7f + .5f, body); }
    tube(f, cabf, front - 1.35f, by, r, body); tube(f, front - 1.35f, front - .3f, by, r + .02f, dark); disc(f, front - .28f, 0, by, r * .7f, 0x45403F); for (int i = 0; i < 2; i++) tube(f, cabf + .7f + i * (front - 2.6f - cabf), cabf + .8f + i * (front - 2.6f - cabf), by, r + .03f, trim);
    post(f, front - .85f, 0, by + r - .08f, by + r + .75f, .2f, .28f, dark); post(f, (cabf + front) / 2 - .3f, 0, by + r - .08f, by + r + .38f, .32f, .2f, trim);
    box(f, rear, cabf, -1.2f, 1.2f, p + .1f, p + 1.25f, body); for (int k = -1; k <= 1; k += 2) { box(f, rear, rear + .2f, k * 1.1f - .1f, k * 1.1f + .1f, p + 1.25f, p + 2.15f, body); box(f, cabf - .2f, cabf, k * 1.1f - .1f, k * 1.1f + .1f, p + 1.25f, p + 2.15f, body); }
    box(f, cabf - .1f, cabf, -1.2f, 1.2f, p + 1.25f, p + 2.15f, shade(body, .8f)); box(f, rear - .15f, cabf + .2f, -1.35f, 1.35f, p + 2.15f, p + 2.3f, dark);
    if (saddle) box(f, cabf + .3f, front - 1.6f, -r - .08f, r + .08f, by - .1f, by + r + .1f, body); else if (tank) for (int k = -1; k <= 1; k += 2) { box(f, cabf, front - 1.9f, k * 1.0f - .22f, k * 1.0f + .22f, p + .1f, p + 1.15f, body); box(f, cabf + .2f, front - 2.1f, k * 1.0f - .24f, k * 1.0f + .24f, p + .55f, p + .65f, trim); }
    box(f, front - .1f, front + .05f, -1.28f, 1.28f, p - .35f, p + .1f, 0xC8362C); for (int k = -1; k <= 1; k += 2) { box(f, front + .05f, front + .35f, k * .8f - .1f, k * .8f + .1f, p - .22f, p - .04f, dark); disc(f, front + .36f, k * .8f, p - .13f, .2f, 0x55504C); }
    if (!tank) { float a = rear - .25f - tl + .25f, b = rear - .3f; box(f, a, b, -1.2f, 1.2f, p - .2f, p + 1.2f, body); box(f, a + .2f, b - .2f, -1.22f, 1.22f, p + .55f, p + .65f, trim); box(f, a + .3f, b - .3f, -.95f, .95f, p + 1.2f, p + 1.55f, 0x24211F); for (int i = 0; i < 3; i++) for (int k = -1; k <= 1; k += 2) wheel(f, a + .6f + i * 1.05f, k * .86f, .42f, turn * 1.5f, rim); }
    fitting(f, front + .3f, kit); return L + tl;
}
static void waver(const Fr *f, float s, float l, float h, uint32_t coat, float wave) {
    box(f, s - .14f, s + .14f, l - .2f, l + .2f, h, h + .75f, 0x33485A); box(f, s - .16f, s + .16f, l - .26f, l + .26f, h + .75f, h + 1.35f, coat); box(f, s - .13f, s + .13f, l - .13f, l + .13f, h + 1.38f, h + 1.65f, 0xE3B48C); box(f, s - .16f, s + .16f, l - .16f, l + .16f, h + 1.65f, h + 1.76f, 0x2F5D7C);
    float y = h + 1.3f + .35f * sinf(wave); box(f, s - .07f, s + .07f, l + .26f, l + .4f, y - .1f, y + .5f, coat);
}
static void stray(const Stray *v, float t) {
    Fr f = frame(v->s); f.o = at(&f, 0, v->lat, v->h); f.roll = v->tilt; float L = WAGON_LEN - .7f;
    if (v->kind < 4) wagon(&f, 0, v->kind, false, t);
    else if (v->kind == 4) { box(&f, .4f, L, -1.1f, 1.1f, .75f, 1.05f, 0x2B2624); box(&f, .3f, L, -1.25f, 1.25f, 1.05f, 2.0f, 0x2F6FA8); box(&f, .3f, L, -1.25f, 1.25f, 2.0f, 3.2f, 0xF1E4C6); box(&f, .2f, L + .1f, -1.35f, 1.35f, 3.2f, 3.4f, 0x4A4744); for (int i = 0; i < 4; i++) for (int k = -1; k <= 1; k += 2) { box(&f, .7f + i * 1.9f, 1.9f + i * 1.9f, k * 1.22f - .06f, k * 1.22f + .06f, 2.15f, 2.9f, 0x4C6E86); if (i < 2) wheel(&f, 1.6f + i * 5.2f, k * .8f, .42f, 0, 0x7A7470); } }
    else { f.o = at(&f, WAGON_LEN / 2, 0, 0); engine_model(&f, 2, 0x3F86C6, 0xF6D35B, 0xC8362C, 0, 0, .15f); }
}
static void crane(const Drive *d, float t) { // Derrick
    float front = d->stage == R_FETCH ? d->craneS + CRANE_LEN : d->s + CRANE_LEN; Fr f = frame(front - CRANE_LEN / 2); uint32_t c = 0xE2A21F, k0 = 0x2F2C2B; bool up = d->stage == R_LIFT;
    box(&f, -CRANE_LEN / 2 + .4f, CRANE_LEN / 2 - .3f, -1.2f, 1.2f, .85f, 1.25f, k0); box(&f, -CRANE_LEN / 2 + .4f, CRANE_LEN / 2 - .3f, -1.24f, 1.24f, 1.0f, 1.12f, 0xD8412F);
    for (int i = 0; i < 4; i++) for (int k = -1; k <= 1; k += 2) wheel(&f, (i < 2 ? -5.2f : 3.6f) + (i & 1) * 1.5f, k * .85f, .42f, d->wheel * 2.3f, 0x8A857E);
    if (up) for (int i = 0; i < 2; i++) for (int k = -1; k <= 1; k += 2) { float s = i ? 2.4f : -2.8f; box(&f, s, s + .4f, k > 0 ? 1.1f : -2.6f, k > 0 ? 2.6f : -1.1f, .8f, 1.0f, c); box(&f, s - .1f, s + .5f, k * 2.4f - .25f, k * 2.4f + .25f, -.4f, .85f, 0x6E6A66); }
    // The body turns with the jib.
    float reach = up ? d->reach : 12, a = up ? atan2f(d->hx, reach) : 0; Fr b = frame(front - PIVOT); float yaw = atan2f(b.fx, b.fz) + a; b.fx = sinf(yaw); b.fz = cosf(yaw);
    post(&b, 0, 0, 1.25f, 1.5f, 1.1f, 1.1f, 0x55504C); box(&b, -3.2f, .6f, -1.0f, 1.0f, 1.5f, 2.55f, c); box(&b, -3.3f, .7f, -1.1f, 1.1f, 2.55f, 2.7f, 0xD8412F); post(&b, -2.4f, -.4f, 2.7f, 3.3f, .14f, .18f, k0);
    float R = reach / cosf(a), len = 22, top = up ? 2.2f + sqrtf(len * len > R * R ? len * len - R * R : 1) : d->stage == R_FETCH || d->stage == R_PUSH ? 3.0f : 4.7f; int n = 7;
    for (int i = 0; i < n; i++) {
        float u = i / (float)n, v = (i + 1) / (float)n, s0 = .5f + (R - .5f) * u, s1 = .5f + (R - .5f) * v, h0 = 2.2f + (top - 2.2f) * u, h1 = 2.2f + (top - 2.2f) * v, w0 = .55f - .4f * u, w1 = .55f - .4f * v;
        for (int k = -1; k <= 1; k += 2) { quad(at(&b, s0, k * w0, h0 - .12f), at(&b, s1, k * w1, h1 - .12f), at(&b, s1, k * w1, h1 + .16f), at(&b, s0, k * w0, h0 + .16f), shade(c, k > 0 ? 1 : .85f)); quad(at(&b, s0, k * w0 - .07f, h0), at(&b, s0, k * w0 + .07f, h0), at(&b, s1, -k * w1 + .07f, h1), at(&b, s1, -k * w1 - .07f, h1), shade(c, .7f)); }
    }
    float drop = up ? d->hy : top - .9f, sw = up ? d->sway : sinf(t * 1.3f) * .05f * (fabsf(d->v) > .5f); V3 p = at(&b, R, 0, top), q = at(&b, R, sw, drop);
    quad((V3){p.x - .04f, p.y, p.z}, (V3){p.x + .04f, p.y, p.z}, (V3){q.x + .04f, q.y, q.z}, (V3){q.x - .04f, q.y, q.z}, 0x202020);
    Fr h = b; h.o = q; h.o.y = 0; h.o.y = q.y; box(&h, -.22f, .22f, -.22f, .22f, 0, .5f, 0xD8412F); box(&h, -.08f, .08f, -.08f, .08f, -.35f, 0, 0xC9CED2);
    if (up && d->load >= 0) { const Stray *v = &d->stray[d->load]; Fr w = frame(v->s); for (int i = 0; i < 4; i++) { V3 m = at(&w, i & 1 ? 1.6f : WAGON_LEN - 2.2f, v->lat + (i & 2 ? 1.1f : -1.1f), v->h + 2.6f), o = at(&h, 0, 0, 0); quad((V3){o.x - .03f, o.y, o.z}, (V3){o.x + .03f, o.y, o.z}, (V3){m.x + .03f, m.y, m.z}, (V3){m.x - .03f, m.y, m.z}, 0xF2C230); } }
}
static void rescue_scene(const Drive *d, float t) {
    crane(d, t); for (int i = 0; i < N_STRAYS; i++) stray(&d->stray[i], t);
    float side = (hsh(d->q.seed) & 1) ? 1 : -1; Fr f = frame(d->site); int story = d->q.story % 3; if (fabsf(d->s - d->site) > FAR_) return;
    for (int i = 0; i < N_STRAYS; i++) if (!d->stray[i].on) side = d->stray[i].lat > 0 ? 1 : -1;
    static float keep; if (d->stage < R_COUPLE) keep = side; side = keep ? keep : 1;
    // Something soft to have landed in.
    for (int i = 0; i < 14; i++) {
        float s = hf(i * 5 + 1) * 20 - 1, l = side * (3.0f + hf(i * 5 + 2) * 4.5f), g = -.42f;
        if (story == 0) { box(&f, s - .05f, s + .05f, l - .05f, l + .05f, g, g + .35f, 0x4A9A55); box(&f, s - .16f, s + .16f, l - .16f, l + .16f, g + .35f, g + .43f, 0xFFFFFF); box(&f, s - .07f, s + .07f, l - .07f, l + .07f, g + .43f, g + .5f, 0xF2C230); }
        else if (story == 1 && i < 5) { float w = sinf(t * 1.5f + i) * .3f; s += w; l = side * (6.2f + i * .5f); box(&f, s - .25f, s + .25f, l - .16f, l + .16f, g, g + .28f, 0xF7D548); box(&f, s + .12f, s + .36f, l - .1f, l + .1f, g + .28f, g + .52f, 0xF7D548); box(&f, s + .36f, s + .48f, l - .05f, l + .05f, g + .34f, g + .42f, 0xE8742C); }
        else if (story == 2 && i < 6) box(&f, s - .7f, s + .7f, side * (6.1f + (i & 1) * .9f) - .5f, side * (6.1f + (i & 1) * .9f) + .5f, g, g + .8f + (i % 3 == 0) * .6f, i & 1 ? 0xE3C25A : 0xD6B048);
    }
    if (story == 1) for (int i = 0; i < 8; i++) { float a = i * .7854f, b = a + .7854f; tri(at(&f, 9, side * 5.2f, -.2f), at(&f, 9 + cosf(a) * 9.5f, side * (5.2f + sinf(a) * 2.6f), -.2f), at(&f, 9 + cosf(b) * 9.5f, side * (5.2f + sinf(b) * 2.6f), -.2f), i & 1 ? 0x8A6B48 : 0x80623F); }
    // Everybody is well, and waving.
    quad(at(&f, 5, -side * 6.6f, -.1f), at(&f, 9, -side * 6.6f, -.1f), at(&f, 9, -side * 9, -.1f), at(&f, 5, -side * 9, -.1f), 0xD8412F); box(&f, 6.6f, 7.4f, -side * 7.8f - .3f, -side * 7.8f + .3f, -.1f, .3f, 0xB98A55);
    static const uint32_t coat[5] = {0xE8742C, 0xE8742C, 0x2FA7B0, 0x7A4BA0, 0xF2C230}; for (int i = 0; i < 5; i++) waver(&f, i < 2 ? -1 + i * 19 : 3.5f + i * 1.7f, -side * (i < 2 ? 4.0f : 7 + (i & 1)), -.3f, coat[i], t * 5 + i * 1.7f);
    if (d->stage < R_COUPLE) { Fr g = frame(d->site - 1.2f); float l = -side * 2.6f; box(&g, -.05f, .05f, l - .05f, l + .05f, -.3f, 2.4f, 0xEDE6D6); float w = .12f * sinf(t * 4); quad(at(&g, 0, l, 2.4f), at(&g, 0, l - side * .9f, 2.3f + w), at(&g, 0, l - side * .9f, 1.7f + w), at(&g, 0, l, 1.8f), 0xE0301E); }
    if (d->stage == R_LIFT) { // the hook's shadow, and a green glow where the wheels belong
        const Stray *v = &d->stray[d->cur]; float x = d->hx + d->sway, m = v->s + WAGON_LEN / 2 - d->site; if (d->load >= 0) for (int k = -1; k <= 1; k += 2) quadA(at(&f, m - 4, k * 1.5f - .15f, .22f), at(&f, m + 4, k * 1.5f - .15f, .22f), at(&f, m + 4, k * 1.5f + .15f, .22f), at(&f, m - 4, k * 1.5f + .15f, .22f), 0x7CE07A, 255, false);
        for (int i = 0; i < 8; i++) { float a = i * .7854f, b = a + .7854f; V3 c = at(&f, m, x, .2f), p = at(&f, m + sinf(a) * .5f, x + cosf(a) * .5f, .2f), q = at(&f, m + sinf(b) * .5f, x + cosf(b) * .5f, .2f); quadA(c, p, q, q, 0x1A1A1A, 255, false); }
    }
}
static void drifts(const Drive *d, float cab) {
    for (int i = 0; i < d->nd; i++) { const Drift *q = &d->drift[i]; if (q->done || fabsf(q->s - cab) > FAR_) continue;
        for (int k = 0; k < 7; k++) { float s0 = q->s + k * DRIFT_LEN / 7, s1 = s0 + DRIFT_LEN / 7; if (d->s > s1) continue; static const float H[8] = {.05f, .7f, 1.15f, 1.3f, 1.2f, 1.25f, .7f, .05f}, X[6] = {-5.5f, -3.2f, -1.2f, 1.0f, 3.0f, 5.5f}, Y[6] = {-.3f, .75f, 1, .92f, .7f, -.3f}; Fr f = frame(s0), g = frame(s1); if (k == 0) for (int j = 0; j < 5; j++) quad(at(&f, 0, X[j], -.2f), at(&f, 0, X[j + 1], -.2f), at(&f, 0, X[j + 1], Y[j + 1] * H[k]), at(&f, 0, X[j], Y[j] * H[k]), 0xD5E2EC);
            for (int j = 0; j < 5; j++) quad(at(&f, 0, X[j], Y[j] * H[k]), at(&f, 0, X[j + 1], Y[j + 1] * H[k]), at(&g, 0, X[j + 1], Y[j + 1] * H[k + 1]), at(&g, 0, X[j], Y[j] * H[k + 1]), (j + k) & 1 ? 0xFFFFFF : 0xE6EEF5); } }
}
// An engine we have not met yet stands in shadow with a dashed line sewn round its edge. The outline is traced once
// from where the roundhouse camera rests and kept as a flat shape facing it.
#define SH_W 220
#define SH_H 130
#define SH_CELL .06f
#define SH_PTS 110
typedef struct { V3 p[SH_PTS]; int n; } Shadow;
static float cross2(const float *a, const float *b, const float *c) { return (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0]); }
static void shadow_trace(Shadow *h, const Fr *m, int e) {
    static uint8_t raw[SH_H][SH_W], cell[SH_H][SH_W]; static int16_t path[4000][2]; static uint8_t keep[4000];
    memset(raw, 0, sizeof raw); memset(cell, 0, sizeof cell); N = 0; engine_model(m, e, 0, 0, 0, 0, 0, 0);
    // The picture plane: faces the eye, through the middle of the engine. Everything here is measured from the eye.
    V3 c = at(m, 0, 0, 1.8f); c.x -= E.x; c.y -= E.y; c.z -= E.z; float D0 = sqrtf(c.x * c.x + c.y * c.y + c.z * c.z), g = sqrtf(c.x * c.x + c.z * c.z);
    V3 w = {c.x / D0, c.y / D0, c.z / D0}, r = {c.z / g, 0, -c.x / g}, u = {-w.y * w.x * D0 / g, g / D0, -w.y * w.z * D0 / g};
    for (int i = 0; i + 2 < N; i += 3) {
        float q[3][2], x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
        for (int k = 0; k < 3; k++) { const Vert *v = &O[i + k]; float z = D0 / (v->x * w.x + v->y * w.y + v->z * w.z);
            float *a = q[k]; a[0] = (v->x * r.x + v->z * r.z) * z / SH_CELL + SH_W / 2; a[1] = (v->x * u.x + v->y * u.y + v->z * u.z) * z / SH_CELL + SH_H / 2;
            x0 = fminf(x0, a[0]); x1 = fmaxf(x1, a[0]); y0 = fminf(y0, a[1]); y1 = fmaxf(y1, a[1]); }
        for (int y = y0 < 3 ? 3 : (int)y0; y <= y1 && y < SH_H - 3; y++) for (int x = x0 < 3 ? 3 : (int)x0; x <= x1 && x < SH_W - 3; x++) {
            float o[2] = {x + .5f, y + .5f}, a = cross2(q[0], q[1], o), b = cross2(q[1], q[2], o), d = cross2(q[2], q[0], o);
            if ((a >= 0 && b >= 0 && d >= 0) || (a <= 0 && b <= 0 && d <= 0)) raw[y][x] = 1; }
    }
    // Grow it a little, which closes hairline gaps, then walk round the outside keeping the shape on the left.
    for (int y = 2; y < SH_H - 2; y++) for (int x = 2; x < SH_W - 2; x++) if (raw[y][x]) for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) if (i * i + j * j < 6) cell[y + j][x + i] = 1;
    int sx = -1, sy = 0; for (int y = 0; y < SH_H && sx < 0; y++) for (int x = 0; x < SH_W; x++) if (cell[y][x]) { sx = x; sy = y; break; }
    N = 0; h->n = 0; if (sx < 0) return;
    static const int8_t DX[4] = {1, 0, -1, 0}, DY[4] = {0, 1, 0, -1}, LX[4] = {0, -1, -1, 0}, LY[4] = {0, 0, -1, -1};
    int x = sx, y = sy, dir = 0, n = 0;
    do { path[n][0] = x; path[n][1] = y; n++; x += DX[dir]; y += DY[dir];
        int rt = (dir + 3) & 3; // LX, LY: the cell to the left of an edge leaving this corner
        if (cell[y + LY[rt]][x + LX[rt]]) dir = rt; else if (!cell[y + LY[dir]][x + LX[dir]]) dir = (dir + 1) & 3;
    } while ((x != sx || y != sy) && n < 4000);
    // Straighten the staircase: keep only the corners that stray from a line between their neighbours.
    int far_ = 0, best = 0; for (int i = 0; i < n; i++) { int dx = path[i][0] - sx, dy = path[i][1] - sy; if (dx * dx + dy * dy > best) { best = dx * dx + dy * dy; far_ = i; } }
    for (float eps = 1.1f;; eps *= 1.3f) {
        memset(keep, 0, n); keep[0] = keep[far_] = 1; int st[64][2], top = 0, count = 2; st[top][0] = 0; st[top++][1] = far_; st[top][0] = far_; st[top++][1] = n;
        while (top) { top--; int a = st[top][0], b = st[top][1], at_ = -1; float A[2] = {path[a][0], path[a][1]}, B[2] = {path[b % n][0], path[b % n][1]}, len = hypotf(B[0] - A[0], B[1] - A[1]), most = eps; if (len < .01f) continue;
            for (int i = a + 1; i < b; i++) { float P[2] = {path[i][0], path[i][1]}, d = fabsf(cross2(A, B, P)) / len; if (d > most) { most = d; at_ = i; } }
            if (at_ >= 0 && top < 62) { keep[at_] = 1; count++; st[top][0] = a; st[top++][1] = at_; st[top][0] = at_; st[top++][1] = b; } }
        if (count <= SH_PTS) break;
    }
    float low = 0; for (int i = 0; i < n; i++) if (keep[i]) { float a = (path[i][0] - SH_W / 2) * SH_CELL, b = (path[i][1] - SH_H / 2) * SH_CELL;
        V3 v = {c.x + r.x * a + u.x * b, c.y + u.y * b, c.z + r.z * a + u.z * b}; h->p[h->n++] = v; if (v.y < low) low = v.y; }
    // Slide it towards the eye until its feet are on the floor: from here it looks just the same.
    float k = (.1f - E.y) / low; if (k < 1) for (int i = 0; i < h->n; i++) { h->p[i].x *= k; h->p[i].y *= k; h->p[i].z *= k; }
    for (int i = 0; i < h->n; i++) { h->p[i].x += E.x; h->p[i].y += E.y; h->p[i].z += E.z; }
}
static void shadow_engine(const Fr *m, int e) { // the engine itself, with only a hint of its shape
    int from = N; engine_model(m, e, 0x9AA0A4, 0x8A9094, 0x787E82, 0, 0, 0);
    for (int i = from; i < N; i++) { Vert *v = &O[i]; float l = (v->r + v->g + v->b) / 480.f; uint32_t c = mix(0x141E25, 0x35454F, l); v->r = c >> 16; v->g = c >> 8; v->b = c; }
}
static void shadow_draw(const Shadow *h, int al) {
    float all = 0; for (int i = 0; i < h->n; i++) { V3 p = h->p[i], q = h->p[(i + 1) % h->n]; all += sqrtf((q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y) + (q.z - p.z) * (q.z - p.z)); }
    float step = all / roundf(all / .72f), on = step * .6f, run = 0, W = .055f;
    for (int i = 0; i < h->n; i++) { V3 p = h->p[i], q = h->p[(i + 1) % h->n]; float x = q.x - p.x, y = q.y - p.y, z = q.z - p.z, len = sqrtf(x * x + y * y + z * z); if (len < .001f) continue; x /= len; y /= len; z /= len;
        V3 e = {E.x - p.x, E.y - p.y, E.z - p.z}, s = {y * e.z - z * e.y, z * e.x - x * e.z, x * e.y - y * e.x}; float l = W / sqrtf(s.x * s.x + s.y * s.y + s.z * s.z), f = .004f; s.x *= l; s.y *= l; s.z *= l;
        for (float t = 0; t < len;) { float ph = fmodf(run + t, step), to; if (step - ph < .001f) { t += .002f; continue; } if (ph >= on) { t += step - ph; continue; } to = fminf(len, t + on - ph) + .0005f;
            float t0 = t - (t == 0 ? W * .6f : 0), t1 = to + (to > len ? W * .6f : 0); V3 b = {p.x + x * t0 + e.x * f, p.y + y * t0 + e.y * f, p.z + z * t0 + e.z * f}, d = {p.x + x * t1 + e.x * f, p.y + y * t1 + e.y * f, p.z + z * t1 + e.z * f};
            quadA((V3){b.x - s.x, b.y - s.y, b.z - s.z}, (V3){b.x + s.x, b.y + s.y, b.z + s.z}, (V3){d.x + s.x, d.y + s.y, d.z + s.z}, (V3){d.x - s.x, d.y - s.y, d.z - s.z}, 0xFFF3D6, al, false); t = to; }
        run += len; }
}
int scene_round(Vert *out, int max, const Game *g, int sel, float outx, float turn, float t, Camera *cam) {
    O = out; MAXN = max; N = 0; D = NULL; FAR_ = 1e6f; LIT = 1; float k = outx * outx * (3 - 2 * outx);
    static Shadow shadow[2][N_ENGINES]; // seen from each end of the camera's move
    for (int v = 0; v < 2; v++) for (int i = 0; i < N_ENGINES; i++) if (!g->eng[i].owned && !shadow[v][i].n) { E = v ? (V3){0, 4.9f, -10.8f} : (V3){0, 11.5f, -13.5f}; float a = (i - 3.5f) * .29f; Fr f = {{0, 0, 0}, sinf(a), cosf(a), 0}, m = {at(&f, 19.5f, 0, .08f), -f.fx, -f.fz, 0}; shadow_trace(&shadow[v][i], &m, i); }
    N = 0;
    // The camera leans in when an engine is on the turntable.
    E = (V3){0, 11.5f - 6.6f * k, -13.5f + 2.7f * k}; cam->yaw = 0; cam->pitch = -.33f + .04f * k; cam->sky = 0;
    for (int i = 0; i < 24; i++) { float a = i * .2618f, b = a + .2618f; tri((V3){0, -.06f, 0}, (V3){sinf(a) * 40, -.06f, cosf(a) * 40}, (V3){sinf(b) * 40, -.06f, cosf(b) * 40}, 0xA79B86); quad((V3){sinf(a) * 8.6f, -.02f, cosf(a) * 8.6f}, (V3){sinf(b) * 8.6f, -.02f, cosf(b) * 8.6f}, (V3){sinf(b) * 9.3f, .02f, cosf(b) * 9.3f}, (V3){sinf(a) * 9.3f, .02f, cosf(a) * 9.3f}, 0xC9BDA4); tri((V3){0, -.03f, 0}, (V3){sinf(a) * 8.6f, -.03f, cosf(a) * 8.6f}, (V3){sinf(b) * 8.6f, -.03f, cosf(b) * 8.6f}, i & 1 ? 0x5F5A53 : 0x656058); }
    Fr tb = {{0, 0, 0}, sinf(turn), cosf(turn)}; box(&tb, -8.5f, 8.5f, -1.7f, 1.7f, -.02f, .12f, 0x7D6148); for (int j = -1; j <= 1; j += 2) { box(&tb, -8.5f, 8.5f, j * .75f - .06f, j * .75f + .06f, .12f, .2f, 0xC9CED2); box(&tb, -8.5f, 8.5f, j * 1.7f - .05f, j * 1.7f + .05f, .7f, .8f, 0xE9A92C); for (int i = 0; i < 5; i++) box(&tb, -8.4f + i * 4.15f, -8.3f + i * 4.15f, j * 1.7f - .05f, j * 1.7f + .05f, .1f, .75f, 0xE9A92C); }
    for (int i = 0; i < N_ENGINES; i++) {
        float a = (i - 3.5f) * .29f; Fr f = {{0, 0, 0}, sinf(a), cosf(a)}; bool own = g->eng[i].owned;
        for (int j = -1; j <= 1; j += 2) box(&f, 9, 31, j * .75f - .06f, j * .75f + .06f, 0, .08f, 0xB9BEC4);
        box(&f, 13, 31, -1.6f, 1.6f, -.04f, .0f, 0x7A7062); // stall floor
        float w = 31 * .29f / 2 + .15f; quad(at(&f, 31, -w, 0), at(&f, 31, w, 0), at(&f, 31, w, 8), at(&f, 31, -w, 8), i & 1 ? 0xA9624B : 0xB26A52); // back wall and window
        quad(at(&f, 30.9f, -1.9f, 3.6f), at(&f, 30.9f, 1.9f, 3.6f), at(&f, 30.9f, 1.9f, 6.4f), at(&f, 30.9f, -1.9f, 6.4f), 0xCFE8F0); for (int j = -1; j <= 1; j++) box(&f, 30.7f, 30.85f, j * 1.2f - .07f, j * 1.2f + .07f, 3.5f, 6.5f, 0xF1E4C6); box(&f, 30.7f, 30.85f, -2, 2, 4.9f, 5.05f, 0xF1E4C6);
        quad(at(&f, 31, -w, 8), at(&f, 31, w, 8), at(&f, 21, w * .72f, 9.4f), at(&f, 21, -w * .72f, 9.4f), 0x4F6470); // roof
        Fr s = {{0, 0, 0}, sinf(a + .145f), cosf(a + .145f)}; if (i < N_ENGINES - 1) box(&s, 20.8f, 21.2f, -.2f, .2f, 0, 9.4f, 0x2F5560);
        if (i == sel && own) continue;
        Fr m = {at(&f, 19.5f, 0, .08f), -f.fx, -f.fz, 0};
        if (own) engine_model(&m, i, engine_paint(g, i, 0), engine_paint(g, i, 1), engine_paint(g, i, 2), 0, g->eng[i].kit, 1 - g->care[i].clean / 100);
        else shadow_engine(&m, i);
    }
    if (sel >= 0 && g->eng[sel].owned) { // rolling out of its stall, then turning for a good look
        float a = (sel - 3.5f) * .29f, r = 19.5f * (1 - k), h = a + 3.14159f; float y = k >= .999f ? turn : h; if (k > .6f) { float u = (k - .6f) / .4f, df = remainderf(turn - h, 6.28318f); y = h + df * u; }
        Fr m = {{sinf(a) * r, .12f, cosf(a) * r}, sinf(y), cosf(y), 0}; engine_model(&m, sel, engine_paint(g, sel, 0), engine_paint(g, sel, 1), engine_paint(g, sel, 2), -r / .7f, g->eng[sel].kit, 1 - g->care[sel].clean / 100);
        if (g->care[sel].clean > 95) for (int i = 0; i < 6; i++) { float q = fmodf(t * .7f + i * .37f, 1), z = .28f * sinf(q * 3.1416f); V3 p = at(&m, hf(i + (int)(t * .7f + i * .37f) * 7) * 6 - 3, -1.35f, 1.2f + hf(i * 3 + (int)(t * .7f + i * .37f)) * 1.6f); quad((V3){p.x - z, p.y, p.z - .3f}, (V3){p.x, p.y + z * .25f, p.z - .3f}, (V3){p.x + z, p.y, p.z - .3f}, (V3){p.x, p.y - z * .25f, p.z - .3f}, 0xFFFFFF); quad((V3){p.x, p.y - z, p.z - .3f}, (V3){p.x + z * .25f, p.y, p.z - .3f}, (V3){p.x, p.y + z, p.z - .3f}, (V3){p.x - z * .25f, p.y, p.z - .3f}, 0xFFFFFF); }
    }
    int al = (fabsf(k - .5f) * 2 - .7f) / .3f * 255; // the line only fits from either end, so it fades while the camera moves
    if (al > 0) for (int i = 0; i < N_ENGINES; i++) if (!g->eng[i].owned) shadow_draw(&shadow[k > .5f][i], al);
    return N;
}
// A round cover over a driving wheel, standing on the running plate at height h.
static void splasher(const Fr *f, float c, float l0, float l1, float h, float R, uint32_t body, uint32_t trim) {
    for (int i = 0; i < 8; i++) {
        float a = i * .3927f, b = a + .3927f, x0 = c + cosf(a) * R, x1 = c + cosf(b) * R, y0 = h + sinf(a) * R, y1 = h + sinf(b) * R, q = .86f;
        quad(at(f, x0, l0, y0), at(f, x1, l0, y1), at(f, x1, l1, y1), at(f, x0, l1, y0), shade(body, .72f + .4f * sinf(a + .2f)));
        for (int k = 0; k < 2; k++) { float l = k ? l1 : l0, o = l + (l > 0 ? .01f : -.01f); tri(at(f, c, l, h), at(f, x0, l, y0), at(f, x1, l, y1), shade(body, .88f)); quad(at(f, c + (x0 - c) * q, o, h + (y0 - h) * q), at(f, x0, o, y0), at(f, x1, o, y1), at(f, c + (x1 - c) * q, o, h + (y1 - h) * q), trim); }
    }
}
int scene_build(Vert *out, int max, const Drive *d, float look, float back, float pan, float t, Camera *cam) {
    O = out; MAXN = max; N = 0; D = d; const Pal *P = &PALS[d->q.weather % N_WEATHERS]; FOG = P->haze;
    SEA = d->shunt ? 0 : LINES[d->q.line].coast * (d->q.to > d->q.from ? 1 : -1);
    if (d->q.weather == W_CLEAR) FAR_ = 430; else FAR_ = d->q.weather == W_SUNSET ? 380 : d->q.weather == W_LEAVES ? 400 : d->q.weather == W_FOG ? (d->kit == KIT_LAMP ? 150 : 62) : 280;
    float front = d->s, cab = front - 8.2f, alook = fabsf(look); int road = d->shunt ? drive_siding(d) : -1;
    float lat0 = road >= 0 ? siding_off(road, cab - YARD0) : 0, latF = road >= 0 ? siding_off(road, front - YARD0) : 0;
    Fr ef = frame(cab); ef.o = at(&ef, 0, lat0, 0);
    float yawE = atan2f(ef.fx, ef.fz) + (latF - lat0) / 8.2f; ef.fx = sinf(yawE); ef.fz = cosf(yawE);
    float sway = sinf(d->wheel * .5f) * .012f * (fabsf(d->v) > 1 ? 1 : 0);
    bool rear = back > .5f; float dir = rear ? -1 : 1;
    float el = -.5f + (look * 2.4f + .5f * alook) , eh = 3.05f + sway;
    V3 eye = at(&ef, -.6f + alook * .5f - back * .2f, el, eh); E = eye;
    cam->yaw = yawE + pan + (look < 0 ? -1 : 1) * 3.14159f * back - look * .05f * (1 - back) + .13f * (1 - alook); // keep the track clear of the window bar
    cam->pitch = -.17f - alook * .06f * (1 - back) + sway * .3f;
    bool lift = d->rescue && d->stage == R_LIFT;
    if (lift) { // stand up on the crane, looking along the line
        const Stray *v = &d->stray[d->cur]; float side = d->stray[0].lat + d->stray[1].lat > 0 ? 1 : -1; Fr c = frame(d->s + CRANE_LEN); E = eye = at(&c, -2.5f, -side * 3.2f, 6.6f);
        V3 aim = at(&c, v->s + WAGON_LEN / 2 - d->s - CRANE_LEN, side * 1.3f, 1.8f); cam->yaw = atan2f(aim.x - E.x, aim.z - E.z) + pan; cam->pitch = -.3f; rear = false; dir = 1; back = 0; alook = 0;
    }

    // Sky dome, drawn first and never fogged.
    float hb = -14, hm = 60, ht = 330;
    for (int i = 0; i < 20; i++) {
        float a = i * .31416f, b = a + .31416f; if (cosf(a + .157f - cam->yaw) < .1f) continue;
        V3 p = {E.x + sinf(a) * 520, 0, E.z + cosf(a) * 520}, q = {E.x + sinf(b) * 520, 0, E.z + cosf(b) * 520}; V3 A = p, B = q, C = q, F = p, H = q, I = p;
        A.y = B.y = E.y + hb; C.y = F.y = E.y + hm; H.y = I.y = E.y + ht;
        quadA(A, B, C, F, P->haze, 255, false);
        if (N + 6 <= MAXN) { put(F, P->haze, 255); put(C, P->haze, 255); put(H, P->sky, 255); put(F, P->haze, 255); put(H, P->sky, 255); put(I, P->sky, 255); }
        // Two rows of distant hills.
        for (int r = 0; r < 2; r++) {
            float R = r ? 480 : 505, h0 = (r ? 12 : 26) + hf(i * 3 + r) * (r ? 24 : 40), h1 = (r ? 12 : 26) + hf(((i + 1) % 20) * 3 + r) * (r ? 24 : 40), hmid = (h0 + h1) / 2 + (hf(i * 7 + r) - .3f) * 18;
            float c = a + .157f; V3 u = {E.x + sinf(a) * R, E.y - 14, E.z + cosf(a) * R}, m = {E.x + sinf(c) * R, E.y - 14, E.z + cosf(c) * R}, w = {E.x + sinf(b) * R, E.y - 14, E.z + cosf(b) * R}, U = u, M = m, W = w;
            U.y = E.y + h0 * .7f; M.y = E.y + hmid * .7f; W.y = E.y + h1 * .7f; uint32_t hc = mix(P->far_, P->haze, r ? .45f : .7f);
            quadA(u, m, M, U, hc, 255, false); quadA(m, w, W, M, hc, 255, false);
        }
    }
    // Sun and clouds.
    if (d->q.weather < W_RAIN || d->q.weather == W_LEAVES) for (int i = 0; i < 5; i++) {
        float a = i * 1.3f + .4f + t * .002f; if (cosf(a - cam->yaw) < .3f) continue;
        for (int k = 0; k < 4; k++) { float b = a + k * .055f, w = k == 1 || k == 2 ? 34 : 22; puff((V3){E.x + sinf(b) * 470, E.y + 125 + i * 17 + (k == 1) * 8, E.z + cosf(b) * 470}, cosf(b), sinf(b), w, w * .42f, d->q.weather == W_SUNSET ? 0xFFE2BE : 0xFFFFFF, 255); }
    }
    cam->sky = N;
    // Ground strips, coarser with distance.
    static const float LAT[11] = {-130, -62, -30, -13, -4.4f, -1.7f, 1.7f, 4.4f, 13, 30, 62};
    static const float LATR = 130;
    float s = floorf((cab - 14 * dir) / 5) * 5; V3 prev[12], pe[2]; bool have = false, ptun = false; float ps = 0;
    while ((s - cab) * dir < FAR_) {
        Fr f = frame(s); V3 row[12];
        for (int i = 0; i < 12; i++) { float l = i < 11 ? LAT[i] : LATR; row[i] = at(&f, 0, l, fabsf(l) < 2 ? -.12f : ground(s, l)); }
        // In a tunnel the hillside starts high above the track, which runs on level beneath.
        bool tun = drive_in_tunnel(d, s); V3 ed[2] = {row[4], row[7]}; if (tun) { ed[0].y = ed[1].y = f.o.y + 7.2f; }
        float ms = (s + ps) / 2, hill = within(FT_TUNNEL, ms, 45), dip = valley(ms), glow = light(ms, cab);
        if (have && tun && ptun) { V3 a = pe[0], b = ed[0]; a.x = (pe[0].x + pe[1].x) / 2; a.z = (pe[0].z + pe[1].z) / 2; a.y += .5f; b.x = (ed[0].x + ed[1].x) / 2; b.z = (ed[0].z + ed[1].z) / 2; b.y += .5f; quad(pe[0], a, b, ed[0], P->grass); quad(a, pe[1], ed[1], b, P->grass2); }
        if (have) for (int i = 0; i < 11; i++) {
            float ml = (i < 10 ? LAT[i] + LAT[i + 1] : LAT[10] + LATR) / 2; uint32_t c = ((int)floorf(s / 20) + i) & 1 ? P->grass : P->grass2;
            if (i == 5) c = P->ballast; else if (i == 4 || i == 6) c = mix(P->ballast, P->grass, .45f);
            if (d->shunt && fabsf(ml) < 14) c = mix(P->ballast, 0x6E655C, .3f + .2f * (i & 1));
            if (hill > .06f && fabsf(ml) > 5) c = hill > .5f && fabsf(ml) < 14 ? mix(P->grass2, 0x8A7D68, .25f) : c;
            else if (SEA && ml * SEA > 24) c = d->q.weather == W_SUNSET ? 0xC98A78 : d->q.weather == W_CLEAR || d->q.weather == W_LEAVES ? (((int)floorf(s / 10) + i) & 1 ? 0x3FA3C4 : 0x4BB0CE) : 0x6E93A6;
            else if (SEA && ml * SEA > 12) c = d->q.weather == W_SNOW ? 0xDDE3E6 : 0xE9D59C;
            if (i == 5) { } // the track bed carries on across the deck
            else if (dip > .75f && !(SEA && ml * SEA > 24)) c = d->q.weather == W_SUNSET ? 0xC98A78 : d->q.weather == W_CLEAR || d->q.weather == W_LEAVES ? (((int)floorf(ms / 10) + i) & 1 ? 0x3FA3C4 : 0x4BB0CE) : 0x6E93A6;
            else if (dip > .05f && !(SEA && ml * SEA > 12)) c = mix(P->grass2, 0x8A7050, dip);
            LIT = i > 3 && i < 7 ? glow : 1;
            quad(i == 7 ? pe[1] : prev[i], i == 3 ? pe[0] : prev[i + 1], i == 3 ? ed[0] : row[i + 1], i == 7 ? ed[1] : row[i], c); LIT = 1;
        }
        memcpy(prev, row, sizeof prev); memcpy(pe, ed, sizeof pe); ptun = tun; ps = s; have = true; float gone = (s - cab) * dir; s += dir * (gone < 60 ? 5 : gone < 160 ? 10 : 25);
    }
    RAILCAB = cab;
    // Sleepers and rails.
    for (float k = floorf((cab - (rear ? 42 : 6)) / 1.1f) * 1.1f; k < cab + (rear ? 6 : 42); k += 1.1f) { Fr f = frame(k); LIT = light(k, cab); quad(at(&f, 0, -1.25f, -.05f), at(&f, 0, 1.25f, -.05f), at(&f, .45f, 1.25f, -.05f), at(&f, .45f, -1.25f, -.05f), 0x5B4637); LIT = 1; }
    uint32_t rail = d->q.weather == W_SUNSET ? 0xFFDDB0 : 0xD5DAE0;
    if (d->shunt) for (int k = 0; k < 3; k++) { rails(k == 2 ? (rear ? cab - 200 : cab - 14) : YARD0, YARD0 + YARD_END + 2, 5, k, rail); Fr f = frame(YARD0 + YARD_END + 1); float o = siding_off(k, YARD_END); box(&f, 0, .6f, o - 1.3f, o + 1.3f, .7f, 1.4f, 0xC23A30); box(&f, .6f, 2, o - .9f, o + .9f, 0, 1.2f, 0x55504A); }
    else if (rear) { rails(cab - 60, cab + 14, 5, -1, rail); rails(cab - 240, cab - 60, 15, -1, rail); }
    else { rails(cab - 14, cab + 60, 5, -1, rail); rails(cab + 60, cab + 240, 15, -1, rail); }

    LIT = 1;
    for (int i = 0; i < d->nf; i++) {
        const Feat *q = &d->feat[i]; float a = (q->s0 - cab) * dir, b = (q->s1 - cab) * dir; if ((a > FAR_ * .95f && b > FAR_ * .95f) || (a < -30 && b < -30)) continue;
        if (q->type == FT_TUNNEL) tunnel(q, cab); else if (q->type == FT_BRIDGE) bridge(q, cab); else crossing(q, t);
    }
    // Lineside: everything is placed from a hash of its position, so it never needs storing.
    bool snow = d->q.weather == W_SNOW;
    for (int c = (int)floorf((cab - (rear ? FAR_ * .8f : 20)) / 12), e = (int)floorf((cab + (rear ? 20 : FAR_ * .8f)) / 12); c < e; c++) {
        uint32_t h = hsh(c * 977 + d->q.seed); float cs = c * 12 + 3; bool nearSt = false;
        for (int m = 0; m < d->nm; m++) if (d->mark[m].type == M_STATION && cs > d->mark[m].s - 80 && cs < d->mark[m].s + 20) nearSt = true;
        float hill = within(FT_TUNNEL, cs + 3, 45); bool gone = valley(cs + 5) > .02f || valley(cs - 3) > .02f || within(FT_CROSSING, cs, 16) > 0, nofence = gone || within(FT_TUNNEL, cs + 6, 16) > 0;
        Fr f = frame(cs);
        if (!(c % 4) && !d->shunt && !nofence && !(d->rescue && fabsf(cs - d->site) < 30)) { float l = SEA > 0 ? -5.6f : 5.6f; box(&f, -.1f, .1f, l - .1f, l + .1f, -1, 6.5f, 0x6E5541); box(&f, -.08f, .08f, l - .9f, l + .9f, 5.7f, 5.9f, 0x6E5541); }
        if (d->rescue && cs > d->site - 24 && cs < d->site + 30) continue; // keep the rescue in plain view
        for (int side = -1; side <= 1; side += 2) {
            uint32_t k = hsh(h + side); if (gone) continue; bool sea = SEA && side == SEA && hill < .06f; float base = d->shunt ? 24 : nearSt ? 20 : 9, l = side * (base + hf(k) * 34);
            if (sea) { if (hf(k + 1) < .12f) { float w = side * (45 + hf(k) * 50); box(&f, -2.5f, 2.5f, w - 1, w + 1, -5, -4, 0xF4EBD2); box(&f, -.1f, .1f, w - .1f, w + .1f, -4, 3, 0x6B4A32); tri(at(&f, 0, w, 3), at(&f, 3, w, -3.4f), at(&f, 0, w, -3.4f), hsh(k) & 1 ? 0xE8503A : 0xFFFFFF); } continue; }
            float gh = ground(cs, l), p = hf(k + 2), far_ = fabsf(cs - cab);
            if (p < .55f || (snow && p < .7f)) tree(&f, l, gh - .2f, .9f + hf(k + 3) * .9f, hsh(k) & 1 ? P->leaf : P->leaf2, snow || (k & 8) || LINES[d->q.line].grade > .01f);
            else if (p < .66f && fabsf(l) > 15 && hill <= 0) { static const uint32_t w[4] = {0xF1E4C6, 0xE7B79A, 0xD9E2D0, 0xF4F0E6}, r[4] = {0xA9513F, 0x54707C, 0x8A5A3C, 0x7A3B58}; house(&f, l, gh, w[k & 3], r[(k >> 2) & 3], 6, 8, snow); }
            else if (p < .82f && far_ < 150 && !snow) for (int i = 0; i < 3; i++) { float x = i * 2.2f - 2, y = l + side * hf(k + i + 9) * 4, g = ground(cs + x, y); box(&f, x - .6f, x + .6f, y - .35f, y + .35f, g + .45f, g + 1.15f, 0xF7F4EA); box(&f, x + .5f, x + .95f, y - .2f, y + .2f, g + .8f, g + 1.25f, 0x4A403A); }
            if (far_ < 130 && !nearSt && !d->shunt && !nofence && c % 3) { float y = side * 7.2f, g = ground(cs, y); box(&f, 0, 11.5f, y - .06f, y + .06f, g + .7f, g + .85f, 0x9A7B58); box(&f, 0, .2f, y - .1f, y + .1f, g - .3f, g + 1.1f, 0x8A6B4A); }
        }
    }
    if (d->q.weather == W_LEAVES && !d->shunt) for (int c = (int)floorf((cab - (rear ? 60 : 4)) / 1.3f), e = (int)floorf((cab + (rear ? 4 : 60)) / 1.3f); c < e; c++) { if (d->kit == KIT_BRUSH && c * 1.3f < d->s) continue; Fr f = frame(c * 1.3f); float l = hf(c) * 4.4f - 2.2f, y = -.02f; quad(at(&f, 0, l, y), at(&f, .3f, l + .2f, y), at(&f, .6f, l, y), at(&f, .3f, l - .2f, y), c & 1 ? 0xE0812A : 0xC4452B); }
    // Signs, signals, stations.
    for (int i = d->nm - 1; i >= 0; i--) {
        const Mark *m = &d->mark[i]; float g = (m->s - cab) * dir; if (g < -80 || g > FAR_ * .9f) continue;
        if (m->type == M_STATION) { station(m, P, t, i == d->nm - 1); continue; }
        if (g < -2) continue;
        if (m->type == M_SIGNAL) { signal_post(m); continue; }
        if (m->type > M_WHISTLE) continue;
        Fr f = frame(m->s); float l = -2.9f; if (rear) { disc(&f, .05f, l, 2.9f, .85f, 0x8B8F90); } box(&f, -.06f, .06f, l - .06f, l + .06f, -.5f, 2.4f, 0x777777);
        if (m->type == M_LIMIT) { disc(&f, -.1f, l, 2.9f, .85f, 0xD8362C); disc(&f, -.13f, l, 2.9f, .68f, 0xFFFFFF); digit(&f, -.16f, l - .46f, 2.5f, m->value / 10, .4f, 0x1A1A1A); digit(&f, -.16f, l + .06f, 2.5f, m->value % 10, .4f, 0x1A1A1A); }
        else { // whistle board: a yellow square with a W
            quad(at(&f, -.1f, l - .75f, 2.2f), at(&f, -.1f, l + .75f, 2.2f), at(&f, -.1f, l + .75f, 3.7f), at(&f, -.1f, l - .75f, 3.7f), 0xFFCB2E);
            static const float w[5][2] = {{-.5f, 3.4f}, {-.28f, 2.5f}, {0, 3.1f}, {.28f, 2.5f}, {.5f, 3.4f}};
            for (int k = 0; k < 4; k++) quad(at(&f, -.13f, l + w[k][0] - .08f, w[k][1]), at(&f, -.13f, l + w[k][0] + .08f, w[k][1]), at(&f, -.13f, l + w[k + 1][0] + .08f, w[k + 1][1]), at(&f, -.13f, l + w[k + 1][0] - .08f, w[k + 1][1]), 0x1A1A1A);
        }
    }
    if (d->rescue) rescue_scene(d, t);
    drifts(d, cab);
    // Wagons in the yard, and those we are pushing.
    if (d->shunt) {
        for (int i = 0; i < d->nw; i++) if (d->wag[i].siding >= 0) { Fr f = frame(d->wag[i].s); wagon(&f, siding_off(d->wag[i].siding, d->wag[i].s + 4 - YARD0), d->wag[i].color, d->wag[i].want && d->wag[i].want - 1 != d->wag[i].siding, t); }
        for (int i = d->coupled - 1; i >= 0; i--) { float s0 = d->s + i * WAGON_LEN; Fr f = frame(s0); const Wagon *w = &d->wag[d->order[i]]; wagon(&f, siding_off(road, s0 + 4 - YARD0), w->color, w->want, t); }
        Fr f = frame(YARD0 + 60); house(&f, -15, -.5f, 0xC98F62, 0x54707C, 8, 26, snow);
        for (int k = 0; k < 3; k++) { Fr n = frame(YARD0 + YARD_CLEAR - 6); float o = siding_off(k, 60) + 2.2f; box(&n, -.05f, .05f, o - .05f, o + .05f, 0, 1.6f, 0x777777); quad(at(&n, -.08f, o - .5f, 1.5f), at(&n, -.08f, o + .5f, 1.5f), at(&n, -.08f, o + .5f, 2.7f), at(&n, -.08f, o - .5f, 2.7f), 0x2F6E78); digit(&n, -.1f, o - .2f, 1.7f, k + 1, .4f, 0xFFFFFF); }
    }
    bool dark = drive_in_tunnel(d, cab); if (dark) LIT = fmaxf(.4f, light(cab, cab));
    // Behind the cab: our bunker, then whatever we are pulling.
    if (back > .02f) {
        box(&ef, -2.6f, -1.1f, -1.25f, 1.25f, .9f, 2.35f, shade(d->paint[0], .95f)); box(&ef, -2.5f, -1.2f, -1.05f, 1.05f, 2.35f, 2.6f, 0x24211F);
        bool goods = d->q.type == Q_CARGO; float L = goods ? WAGON_LEN : 15, s0 = cab - 3.2f;
        for (int i = 0; i < d->wagons; i++) { s0 -= L; Fr f = frame(s0); if (goods) wagon(&f, 0, (i + d->q.seed) & 3, false, t); else coach(&f, i & 1 ? 0xB03C34 : shade(d->paint[0], .9f)); }
    }
    // Our own engine, seen from the cab: boiler, dome, chimney and a running plate.
    const Fr *f = &ef; float r = .82f, by = 1.95f; uint32_t body = d->paint[0], trim = d->paint[1];
    bool saddle = strchr(ENGINES[d->engine].wheels, 'S') != NULL, tanks = !saddle && strchr(ENGINES[d->engine].wheels, 'T') != NULL;
    for (int i = 0; i < 12; i++) box(f, -1.6f + i * .8f, -.8f + i * .8f, -1.25f, 1.25f, 1.0f, 1.12f, i & 1 ? 0x66605C : 0x5C5753); // planked running plate
    // The boiler's sides come straight down to the plate, wider at the firebox.
    box(f, 3.0f, 6.0f, -r + .01f, r - .01f, 1.12f, by, body); box(f, -.2f, 3.0f, -.9f, .9f, 1.12f, by + .1f, body);
    for (int k = -1; k <= 1; k += 2) {
        float in = k * .8f, o = k * 1.18f, a = in < o ? in : o, b = in < o ? o : in;
        if (tanks) { // side tanks, lined out, with a filler on top
            box(f, -.4f, 5.3f, a, b, 1.12f, 2.2f, body); float l = k * 1.19f; for (int j = 0; j < 2; j++) box(f, -.2f, 5.1f, l - .012f, l + .012f, j ? 2.02f : 1.24f, j ? 2.08f : 1.3f, trim); for (int j = 0; j < 2; j++) box(f, j ? 5.04f : -.2f, j ? 5.1f : -.14f, l - .012f, l + .012f, 1.24f, 2.08f, trim);
            box(f, -.4f, 5.3f, o - .03f, o + .03f, 2.2f, 2.25f, trim); box(f, 4.2f, 4.6f, k * 1.0f - .14f, k * 1.0f + .14f, 2.2f, 2.34f, trim);
        }
        for (int j = 0; j < 4; j++) box(f, 1.2f + j * 2, 1.28f + j * 2, k * .79f - .06f, k * .79f + .06f, 2.36f, 2.42f, 0xD9A441);
        box(f, .1f, 7.5f, k * .85f - .018f, k * .85f + .018f, 2.37f, 2.41f, 0xF0C860); // handrail
    }
    { // Below the running plate: frames, a deep valance, wheels, rods and cylinders, all standing on the rails.
        const char *w = ENGINES[d->engine].wheels; int n = (w[2] - '0') / 2, lead = (w[0] - '0') / 2; float R = .5f, sp = n > 3 ? 1.12f : 1.35f, last = lead ? 5.3f : 6.2f, tn = d->wheel / R;
        box(f, -1.6f, 7.9f, -.72f, .72f, .3f, 1.0f, 0x2B2A2C); for (int k = -1; k <= 1; k += 2) {
            box(f, -1.6f, 7.9f, k * 1.22f - .03f, k * 1.22f + .03f, .8f, 1.0f, trim);
            box(f, -1.6f, 8, k * 1.25f - .05f, k * 1.25f + .05f, 1.0f, 1.16f, trim);
            if (!tanks) for (int i = 0; i < n; i++) splasher(f, last - i * sp, k * .8f, k * 1.16f, 1.12f, saddle ? .4f : n > 3 ? .5f : .6f, body, trim);
            for (int i = 0; i < n; i++) wheel(f, last - i * sp, k * .94f, R, tn, d->paint[2]);
            for (int i = 0; i < lead; i++) wheel(f, 7.1f - i * .75f, k * .94f, .32f, d->wheel / .32f, d->paint[2]);
            float cx = cosf(tn) * R * .5f, cy = R + sinf(tn) * R * .5f; box(f, last - (n - 1) * sp + cx - .1f, last + cx + .1f, k * 1.1f - .04f, k * 1.1f + .04f, cy - .06f, cy + .06f, 0xC9CED2);
            box(f, 6.3f, 7.5f, k * 1.16f - .17f, k * 1.16f + .17f, .38f, .85f, shade(body, .9f)); box(f, 7.5f, 7.56f, k * 1.16f - .12f, k * 1.16f + .12f, .45f, .78f, 0xC9CED2);
        }
    }
    box(f, 7.8f, 8.1f, -1.25f, 1.25f, .7f, 1.25f, 0xC8362C);
    // The front end: the smokebox sits on a solid saddle, so the boiler never seems to stop in mid-air.
    box(f, 5.9f, 7.62f, -.83f, .83f, 1.12f, 1.95f, 0x2E2B2C); box(f, 5.8f, 7.75f, -.98f, .98f, 1.12f, 1.24f, 0x3F3B3C);
    for (int k = -1; k <= 1; k += 2) {
        box(f, 7.86f, 8.02f, k * .95f - .11f, k * .95f + .11f, 1.25f, 1.58f, 0xF1E4C6); box(f, 7.9f, 7.98f, k * .95f - .05f, k * .95f + .05f, 1.58f, 1.66f, 0x8A857E); // lamps
        box(f, 8.1f, 8.2f, k * .8f - .2f, k * .8f + .2f, .82f, 1.18f, 0x55504C); // buffers
    }
    for (int part = 0; part < 4; part++) {
        float s0 = part == 0 ? -.35f : part == 1 ? 3.2f : part == 2 ? 3.36f : 6.0f, s1 = part == 0 ? 3.2f : part == 1 ? 3.36f : part == 2 ? 6.0f : 7.6f; float rr = part == 1 ? r + .03f : r; if (saddle && part < 3) rr += .1f;
        uint32_t c = part == 1 ? trim : part == 3 ? 0x2E2B2C : body;
        for (int i = 0; i < 10; i++) { float a = i * .31416f, b = a + .31416f; quad(at(f, s0, cosf(a) * rr, by + sinf(a) * rr), at(f, s1, cosf(a) * rr, by + sinf(a) * rr), at(f, s1, cosf(b) * rr, by + sinf(b) * rr), at(f, s0, cosf(b) * rr, by + sinf(b) * rr), shade(c, .62f + .55f * sinf(a + .3f))); }
    }
    for (int k = 0; k < 2; k++) { // brass dome and chimney
        float c0 = k ? 6.8f : 4.4f, R0 = k ? .2f : .3f, R1 = k ? .27f : .18f, y0 = by + r - .06f, y1 = y0 + (k ? .55f : .3f); uint32_t c = k ? 0x2E2B2C : trim;
        for (int i = 0; i < 8; i++) { float a = i * .7854f, b = a + .7854f; quad(at(f, c0 + sinf(a) * R0, cosf(a) * R0, y0), at(f, c0 + sinf(b) * R0, cosf(b) * R0, y0), at(f, c0 + sinf(b) * R1, cosf(b) * R1, y1), at(f, c0 + sinf(a) * R1, cosf(a) * R1, y1), shade(c, .75f + .35f * cosf(a - 1))); if (!k) tri(at(f, c0 + sinf(a) * R1, cosf(a) * R1, y1), at(f, c0 + sinf(b) * R1, cosf(b) * R1, y1), at(f, c0, 0, y1 + .08f), shade(c, 1.15f)); }
    }
    if (saddle) for (int k = -1; k <= 1; k += 2) box(f, .1f, 6.0f, k * .87f - .055f, k * .87f + .055f, 1.5f, by, body);
    if (d->kit && !d->shunt && !(d->rescue && d->stage > R_FETCH)) fitting(f, 8.2f, d->kit);
    LIT = 1; if (lift) return N;
    // Translucent things last: steam, then rain or snow.
    float work = d->regulator * (d->reverser ? 1 : 0), cy = cosf(cam->yaw), sy = sinf(cam->yaw);
    for (int i = 0; i < 7; i++) {
        float age = i + d->puffPhase, w = .3f + age * .34f; int al = (int)((work * 150 + 28) * (1 - age / 7)); if (al < 4) continue;
        V3 p = at(f, 6.8f - age * (.25f + d->v * .06f), .3f * sinf(i * 2.1f + d->puffs) * age * .3f, by + 1.7f + age * .72f);
        puff(p, cy, sy, w, w, 0xFFFFFF, al);
    }
    if (d->spray > 0) for (int i = 0; i < 16; i++) { // snow flying off the plough
        float a = fmodf(t * 2.2f + hf(i), 1), side = i & 1 ? 1 : -1, w = .25f + a * .7f; puff(at(f, 9 - a * 5, side * (1.2f + a * 4), .6f + a * 3.2f - a * a * 3), cy, sy, w, w, 0xFFFFFF, (int)(230 * (1 - a)));
    }
    bool leaves = d->q.weather == W_LEAVES;
    if (d->q.weather >= W_RAIN && d->q.weather != W_FOG && !dark) for (int i = 0; i < (leaves ? 45 : 90); i++) {
        bool sn = snow || leaves; float sp = sn ? 2.2f : 16, x = hf(i * 3) * 24 - 12, z = 2.2f + hf(i * 3 + 1) * 22, y = fmodf(hf(i * 3 + 2) * 12 - t * sp * (.8f + hf(i) * .4f), 12); if (y < 0) y += 12; y -= 5;
        z = fmodf(z - d->wheel, 22); if (z < 0) z += 22; z += 2.2f; if (sn) x += sinf(t + i) * (leaves ? 1.4f : .5f);
        V3 c = {E.x + sy * z + cy * x, E.y + y, E.z + cy * z - sy * x}; float w = leaves ? .02f + .06f * fabsf(sinf(t * 3 + i)) : sn ? .045f : .012f, h = leaves ? .06f : sn ? .045f : .35f; V3 a = {c.x - cy * w, c.y - h, c.z + sy * w}, b = {c.x + cy * w, c.y - h, c.z - sy * w}, e = b, g = a; e.y += 2 * h; g.y += 2 * h;
        quadA(a, b, e, g, leaves ? (i % 3 ? 0xE0812A : 0xC4452B) : sn ? 0xFFFFFF : 0xDDEBF5, sn ? 230 : 130, false);
    }
    return N;
}
