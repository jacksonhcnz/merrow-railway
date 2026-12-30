#include "scene.h"
#include <math.h>
#include <string.h>
typedef struct { float x, y, z; } V3;
// A quick sine, good to about one part in a million: the scene needs thousands each frame, and the 3DS has a slow processor.
static inline float qsin(float x) {
    float q = x * .318309886f; int k = (int)(q + (q < 0 ? -.5f : .5f)); x = (q - k) * 3.14159265f; float y = x * x; x *= 1 + y * (-.16666654f + y * (.0083328f + y * (-.00019800f + y * .0000026f))); return k & 1 ? -x : x;
}
static inline float qcos(float x) { return qsin(x + 1.57079633f); }
#define sinf qsin
#define cosf qcos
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
// ---- light and surfaces
static uint8_t SURF[MAX_VERTS / 3]; // what each triangle is made of
static int MT; static float TS = 1; // surface for what comes next, and how many metres one repeat covers (0: stretch it to fit)
#define ON(surf, metres, ...) do { MT = surf; TS = metres; __VA_ARGS__; MT = PLAIN; TS = 1; } while (0)
static bool BARE; // plain round wheels, for tracing outlines
static V3 SUN; static float SUNC[3], SKYC[3], GNDC[3], SHINE, SHADE_, SLIDE; // SLIDE makes reflections run along as we move
static float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V3 unit(V3 a) { float l = dot(a, a); l = l > 1e-12f ? 1 / sqrtf(l) : 0; return (V3){a.x * l, a.y * l, a.z * l}; }
static V3 sub(V3 a, V3 b) { return (V3){a.x - b.x, a.y - b.y, a.z - b.z}; }
static void sunlight(int w) {
    static const struct { V3 dir; float sun[3], sky[3], gnd[3], shine, shade; } L[N_WEATHERS + 1] = {
        {{-.55f, .68f, -.48f}, {.86f, .80f, .66f}, {.44f, .50f, .60f}, {.30f, .28f, .24f}, 1, .50f},
        {{-.80f, .30f, .52f}, {1.05f, .62f, .34f}, {.52f, .44f, .52f}, {.32f, .24f, .22f}, 1, .42f},
        {{-.30f, .90f, -.30f}, {.22f, .22f, .22f}, {.70f, .74f, .78f}, {.36f, .36f, .36f}, .55f, .26f},
        {{-.40f, .80f, -.45f}, {.34f, .34f, .34f}, {.64f, .69f, .76f}, {.46f, .48f, .52f}, .6f, .24f},
        {{-.30f, .90f, -.30f}, {.16f, .16f, .16f}, {.78f, .80f, .80f}, {.44f, .44f, .44f}, .4f, .16f},
        {{-.62f, .56f, -.45f}, {.92f, .78f, .56f}, {.46f, .48f, .54f}, {.32f, .28f, .22f}, 1, .48f},
        {{-.35f, .75f, -.60f}, {.66f, .62f, .52f}, {.52f, .52f, .54f}, {.34f, .31f, .28f}, .9f, .55f}, // under the roundhouse lamps
    };
    SUN = unit(L[w].dir); memcpy(SUNC, L[w].sun, sizeof SUNC); memcpy(SKYC, L[w].sky, sizeof SKYC); memcpy(GNDC, L[w].gnd, sizeof GNDC); SHINE = L[w].shine; SHADE_ = L[w].shade;
}
static bool EVEN; // signs and signals stay easy to read wherever the sun is
static uint32_t lit(uint32_t c, V3 n) {
    if (EVEN) return shade(c, LIT * (.78f + .2f * SUNC[1]));
    float d = dot(n, SUN), up = .5f + .5f * n.y; if (d < 0) d = 0; uint32_t out = 0;
    for (int i = 0; i < 3; i++) { int v = ((c >> (16 - 8 * i)) & 255) * (SUNC[i] * d + GNDC[i] + (SKYC[i] - GNDC[i]) * up) * LIT; out = out << 8 | (v > 255 ? 255 : v); }
    return out;
}
static float THIN; // 1.05 / FAR_ squared
static void far_is(float m) { FAR_ = m; THIN = 1.05f / (m * m); }
static inline float haze(V3 p) { float x = p.x - E.x, z = p.z - E.z; return (x * x + z * z) * THIN; }
// Light and haze in one go, for each corner of nearly everything.
static uint32_t seen(uint32_t c, V3 n, float fog) {
    if (fog >= 1) return FOG;
    if (EVEN) return mix(lit(c, n), FOG, fog);
    float d = dot(n, SUN), up = .5f + .5f * n.y, k = (1 - fog) * LIT; if (d < 0) d = 0;
    d *= k; up *= k; k -= up; // k is now the share of light from the ground, up from the sky
    int r = (int)((c >> 16) * (SUNC[0] * d + GNDC[0] * k + SKYC[0] * up) + (FOG >> 16) * fog), g = (int)((c >> 8 & 255) * (SUNC[1] * d + GNDC[1] * k + SKYC[1] * up) + (FOG >> 8 & 255) * fog), b = (int)((c & 255) * (SUNC[2] * d + GNDC[2] * k + SKYC[2] * up) + (FOG & 255) * fog);
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return r << 16 | g << 8 | b;
}
// The sides of the view, a little wide of the screen. Whatever lies wholly outside one of them is skipped before any work is done.
static float PL[2][2]; static void view_is(float yaw) { float c = cosf(yaw), s = sinf(yaw), a = .669f, b = .743f; PL[0][0] = c * a + s * b; PL[0][1] = -s * a + c * b; PL[1][0] = -c * a + s * b; PL[1][1] = s * a + c * b; }
static void view_all(void) { memset(PL, 0, sizeof PL); }
static inline bool unseen(V3 p, float r) { float x = p.x - E.x, z = p.z - E.z; return x * PL[0][0] + z * PL[0][1] < -r || x * PL[1][0] + z * PL[1][1] < -r; }
static inline bool side_of(V3 p, int k) { return (p.x - E.x) * PL[k][0] + (p.z - E.z) * PL[k][1] < -.15f; }
static inline Vert corner(V3 p, uint32_t c, int a, float u, float v) { return (Vert){p.x - E.x, p.y - E.y, p.z - E.z, c >> 16, c >> 8, c, a, (int)(u * UV_ONE), (int)(v * UV_ONE)}; }
static inline void put(V3 p, uint32_t c, int a, float u, float v) { if (N % 3 == 0) SURF[N / 3] = MT; O[N++] = (Vert){p.x - E.x, p.y - E.y, p.z - E.z, c >> 16, c >> 8, c, a, u * UV_ONE, v * UV_ONE}; }
// Where in the GLOSS picture a shiny point looks: the higher its reflection points, the nearer the top.
static void mirror(V3 p, V3 n, float *u, float *v) {
    V3 w = unit(sub(E, p)); float k = 2 * dot(n, w); *v = .5f - .485f * (k * n.y - w.y); *u = SLIDE + (k * (n.x - n.z) - w.x + w.z) * .3f;
}
static V3 facing(V3 a, V3 b, V3 c) { // the side of a flat shape that we can see
    V3 p = sub(b, a), q = sub(c, a), n = unit((V3){p.y * q.z - p.z * q.y, p.z * q.x - p.x * q.z, p.x * q.y - p.y * q.x}); if (dot(n, sub(E, a)) < 0) n = (V3){-n.x, -n.y, -n.z}; return n;
}
// Four corners in order round the edge. n: a direction for each corner, for round things, or NULL if it is flat.
static void quadF(V3 a, V3 b, V3 c, V3 d, const V3 *n, const V3 *flat, uint32_t col) { // flat: which way it faces, if already known
    if (N + 6 > MAXN || (side_of(a, 0) && side_of(b, 0) && side_of(c, 0) && side_of(d, 0)) || (side_of(a, 1) && side_of(b, 1) && side_of(c, 1) && side_of(d, 1))) return;
    V3 p[4] = {a, b, c, d}, one; uint32_t k[4]; float u[4] = {0, 0, 0, 0}, v[4] = {0, 0, 0, 0}, fog = haze(a); int al = 255;
    if (n) for (int i = 0; i < 4; i++) k[i] = i && n[i].x == n[i - 1].x && n[i].y == n[i - 1].y && n[i].z == n[i - 1].z ? k[i - 1] : seen(col, n[i], fog);
    else { if (flat) one = *flat; else one = facing(a, b, c); if (one.x == 0 && one.y == 0 && one.z == 0) one = facing(a, c, d); k[0] = k[1] = k[2] = k[3] = seen(col, one, fog); }
    if (MT == GLOSS) { for (int i = 0; i < 4; i++) mirror(p[i], n ? n[i] : one, &u[i], &v[i]); al = 255 * SHINE * LIT * (fog > 1 ? 0 : 1 - fog); }
    else if (MT) { // bricks stay level whichever way round the corners come
        V3 e = sub(b, a), g = sub(c, b); float U = 1, V = 1; bool turn = e.y * e.y > e.x * e.x + e.z * e.z && !(g.y * g.y > g.x * g.x + g.z * g.z); if (TS > 0) { U = sqrtf(dot(e, e)) / TS; V = sqrtf(dot(g, g)) / TS; }
        if (turn) { v[1] = v[2] = U; u[2] = u[3] = V; } else { u[1] = u[2] = U; v[0] = v[1] = V; }
    }
    Vert *o = O + N; SURF[N / 3] = SURF[N / 3 + 1] = MT; N += 6; o[0] = o[3] = corner(a, k[0], al, u[0], v[0]); o[1] = corner(b, k[1], al, u[1], v[1]); o[2] = o[4] = corner(c, k[2], al, u[2], v[2]); o[5] = corner(d, k[3], al, u[3], v[3]);
}
static void quadN(V3 a, V3 b, V3 c, V3 d, const V3 *n, uint32_t col) { quadF(a, b, c, d, n, NULL, col); }
static void quad(V3 a, V3 b, V3 c, V3 d, uint32_t col) { quadN(a, b, c, d, NULL, col); }
// Exactly the colour asked for: sky, lights, shadows and anything see-through.
static void quadA(V3 a, V3 b, V3 c, V3 d, uint32_t col, int al) {
    if (N + 6 > MAXN) return;
    if (LIT < 1) col = shade(col, LIT);
    put(a, col, al, 0, 1); put(b, col, al, 1, 1); put(c, col, al, 1, 0); put(a, col, al, 0, 1); put(c, col, al, 1, 0); put(d, col, al, 0, 0);
}
static void triN(V3 a, V3 b, V3 c, const V3 *n, uint32_t col) {
    if (N + 3 > MAXN || (side_of(a, 0) && side_of(b, 0) && side_of(c, 0)) || (side_of(a, 1) && side_of(b, 1) && side_of(c, 1))) return;
    V3 p[3] = {a, b, c}, one = n ? n[0] : facing(a, b, c); float fog = haze(a), w = TS > 0 ? 1 / TS : 1, U = 0; if (MT && MT != GLOSS) { V3 e = sub(b, a); U = sqrtf(dot(e, e)) * w; }
    uint32_t k = seen(col, one, fog); for (int i = 0; i < 3; i++) { if (n && i) k = seen(col, n[i], fog); float u = i == 1 ? U : i ? U / 2 : 0, v = (a.y - p[i].y) * w; if (MT == GLOSS) mirror(p[i], n ? n[i] : one, &u, &v); put(p[i], k, MT == GLOSS ? (int)(255 * SHINE * LIT) : 255, u, v); }
}
static void tri(V3 a, V3 b, V3 c, uint32_t col) { triN(a, b, c, NULL, col); }
int scene_batches(int n, int sky, uint16_t *idx, Batch *b) {
    int count[N_SURF] = {0}, nb = 0, k = 0; uint16_t *at_[N_SURF];
    for (int i = 0; i < sky; i++) idx[k++] = i;
    for (int i = 0; i < sky; i += 3) { if (!nb || b[nb - 1].surf != SURF[i / 3]) { if (nb >= MAX_BATCHES - N_SURF - 1) break; b[nb++] = (Batch){SURF[i / 3], B_SKY, i, 0}; } b[nb - 1].count += 3; }
    #define SEE 128 // marks a see-through triangle
    int t0 = sky / 3, t1 = n / 3, see = 0; for (int t = t0; t < t1; t++) { int m = SURF[t]; if (m >= SHADOW || (m != GLOSS && O[t * 3].a < 255)) { SURF[t] = m | SEE; see++; } else count[m] += 3; }
    for (int m = 0; m < SHADOW; m++) { at_[m] = idx + k; if (count[m]) b[nb++] = (Batch){m, m == GLOSS ? B_GLOSS : m >= LEAF ? B_CUTOUT : B_SOLID, k, count[m]}; k += count[m]; }
    for (int t = t0, i = sky; t < t1; t++, i += 3) if (SURF[t] < SEE) { uint16_t *q = at_[SURF[t]]; q[0] = i; q[1] = i + 1; q[2] = i + 2; at_[SURF[t]] = q + 3; }
    // Shadows lie on the ground, under everything else that is see-through; the rest keeps its order.
    for (int pass = 0; pass < 2 && see; pass++) for (int t = t0; t < t1; t++) if (SURF[t] >= SEE && (SURF[t] == (SHADOW | SEE)) == !pass) {
        int m = SURF[t] - SEE; if (!nb || b[nb - 1].blend != B_CLEAR || b[nb - 1].surf != m) { if (nb == MAX_BATCHES) return nb; b[nb++] = (Batch){m, B_CLEAR, k, 0}; }
        b[nb - 1].count += 3; for (int j = 0; j < 3; j++) idx[k++] = t * 3 + j; }
    return nb;
}
// A frame that sits on the track: s along, lat to the right, h up.
typedef struct { V3 o; float fx, fz, roll; } Fr; // roll leans everything over about the rails
static Fr frame(float s) {
    Samp p = drive_at(D, s); Fr f = {{p.x, p.y, p.z}, sinf(p.h), cosf(p.h)};
    float end = (D->ns - 1) * STEP, over = s < 0 ? s : s > end ? s - end : 0; // the line runs on straight past both ends
    f.o.x += f.fx * over; f.o.z += f.fz * over; return f;
}
static inline V3 at(const Fr *f, float along, float lat, float h) {
    if (f->roll != 0) { float c = cosf(f->roll), s = sinf(f->roll), l = lat * c + h * s; h = h * c - lat * s; lat = l; }
    return (V3){f->o.x + f->fx * along + f->fz * lat, f->o.y + h, f->o.z + f->fz * along - f->fx * lat};
}
static V3 dirn(const Fr *f, float along, float lat, float h) { V3 p = at(f, along, lat, h); return (V3){p.x - f->o.x, p.y - f->o.y, p.z - f->o.z}; }
static V3 eye_in(const Fr *f) { // where we are looking from, measured along, right of and above a frame
    float x = E.x - f->o.x, y = E.y - f->o.y, z = E.z - f->o.z, l = x * f->fz - z * f->fx, a = x * f->fx + z * f->fz; if (f->roll != 0) { float c = cosf(f->roll), s = sinf(f->roll), q = l * c - y * s; y = l * s + y * c; l = q; } return (V3){a, l, y};
}
static bool afar(const Fr *f, float m) { float x = f->o.x - E.x, z = f->o.z - E.z; return x * x + z * z > m * m; } // far enough off to draw simply
#define PEEK .12f // both eyes of the 3D screen must agree on what is hidden
// Box in a track frame. Sides that face away are left out.
static void box(const Fr *f, float s0, float s1, float l0, float l1, float h0, float h1, uint32_t c) {
    if (unseen(at(f, (s0 + s1) / 2, (l0 + l1) / 2, (h0 + h1) / 2), (fabsf(s1 - s0) + fabsf(l1 - l0)) / 2 + .2f + (f->roll != 0 ? fabsf(h1 - h0) : 0))) return;
    float q; if (s0 > s1) { q = s0; s0 = s1; s1 = q; } if (l0 > l1) { q = l0; l0 = l1; l1 = q; }
    V3 e = eye_in(f), p[8], ds = dirn(f, s1 - s0, 0, 0), dl = dirn(f, 0, l1 - l0, 0), dh = dirn(f, 0, 0, h1 - h0); p[0] = at(f, s0, l0, h0);
    for (int i = 1; i < 8; i++) { const V3 *q = &p[i & (i - 1)], *v = i & 1 ? &ds : i & 2 ? &dl : &dh; p[i] = (V3){q->x + v->x, q->y + v->y, q->z + v->z}; }
    V3 ns = dirn(f, e.x < s0 + PEEK ? -1 : 1, 0, 0), nl = dirn(f, 0, e.y < l0 + PEEK ? -1 : 1, 0), nh = dirn(f, 0, 0, e.z > h1 - PEEK ? 1 : -1);
    if (e.x < s0 + PEEK) quadF(p[0], p[2], p[6], p[4], NULL, &ns, c); else if (e.x > s1 - PEEK) quadF(p[1], p[3], p[7], p[5], NULL, &ns, c);
    if (e.y < l0 + PEEK) quadF(p[0], p[1], p[5], p[4], NULL, &nl, c); else if (e.y > l1 - PEEK) quadF(p[2], p[3], p[7], p[6], NULL, &nl, c);
    if (e.z > h1 - PEEK) quadF(p[4], p[5], p[7], p[6], NULL, &nh, c); else if (e.z < h0 + PEEK) quadF(p[0], p[1], p[3], p[2], NULL, &nh, c);
}
static void disc(const Fr *f, float s, float lat, float h, float r, uint32_t c) {
    if (unseen(at(f, s, lat, h), r + .2f)) return;
    V3 m = at(f, s, lat, h); int n = afar(f, 45) ? 6 : r > .3f ? 16 : 10;
    for (int i = 0; i < n; i++) { float a = i * 6.28319f / n, b = a + 6.28319f / n; tri(m, at(f, s, lat + cosf(a) * r, h + sinf(a) * r), at(f, s, lat + cosf(b) * r, h + sinf(b) * r), c); }
}
// Part of a round bar lying along the track, from angle a0 to a1 (0 is to the right, a quarter turn is up).
static void barrel(const Fr *f, float s0, float s1, float l, float h, float r, float a0, float a1, int n, int parts, uint32_t c) {
    if (unseen(at(f, (s0 + s1) / 2, l, h), fabsf(s1 - s0) / 2 + r + .2f)) return;
    V3 e = eye_in(f); float ey = e.y - l, ez = e.z - h; if (afar(f, 45)) { n = n > 8 ? n / 2 : n > 4 ? 4 : n; parts = 1; }
    for (int i = 0; i < n; i++) {
        float a = a0 + (a1 - a0) * i / n, b = a0 + (a1 - a0) * (i + 1) / n, ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b); if (ey * ca + ez * sa < r - PEEK && ey * cb + ez * sb < r - PEEK) continue;
        V3 na = dirn(f, 0, ca, sa), nb = dirn(f, 0, cb, sb), k[4] = {na, na, nb, nb};
        for (int j = 0; j < parts; j++) { float x = s0 + (s1 - s0) * j / parts, y = s0 + (s1 - s0) * (j + 1) / parts; quadN(at(f, x, l + ca * r, h + sa * r), at(f, y, l + ca * r, h + sa * r), at(f, y, l + cb * r, h + sb * r), at(f, x, l + cb * r, h + sb * r), k, c); }
    }
}
// A ball, or an egg if the radii differ.
static void ball(const Fr *f, float s, float l, float h, float rs, float rl, float rh, uint32_t c) {
    if (unseen(at(f, s, l, h), rs + rl + .2f)) return;
    if (afar(f, 40)) { box(f, s - rs * .8f, s + rs * .8f, l - rl * .8f, l + rl * .8f, h - rh * .85f, h + rh * .85f, c); return; }
    for (int j = 0; j < 3; j++) for (int i = 0; i < 6; i++) {
        V3 p[4], n[4]; for (int k = 0; k < 4; k++) { float a = (i + (k == 1 || k == 2)) * 1.0472f, b = -1.5708f + (j + (k > 1)) * 1.0472f, x = cosf(b) * cosf(a), y = cosf(b) * sinf(a), z = sinf(b); p[k] = at(f, s + x * rs, l + y * rl, h + z * rh); n[k] = unit(dirn(f, x / rs, y / rl, z / rh)); }
        if (dot(n[0], sub(E, p[0])) < -PEEK && dot(n[1], sub(E, p[1])) < -PEEK && dot(n[2], sub(E, p[2])) < -PEEK && dot(n[3], sub(E, p[3])) < -PEEK) continue;
        if (j == 0) triN(p[0], p[2], p[3], (V3[3]){n[0], n[2], n[3]}, c); else if (j == 2) triN(p[0], p[1], p[2], (V3[3]){n[0], n[1], n[2]}, c); else quadN(p[0], p[1], p[2], p[3], n, c);
    }
}
// A flat picture standing up and turned to face us: trees, bushes and grass.
static void sprite(int surf, V3 p, float w, float h, uint32_t c, bool flip) {
    if (unseen(p, w / 2 + .2f)) return;
    if (N + 6 > MAXN) return;
    float x = E.x - p.x, z = E.z - p.z, l = sqrtf(x * x + z * z), fog = haze(p); if (l < .5f) return; float rx = z / l * w / 2, rz = -x / l * w / 2; V3 n = {x / l * .45f, .85f, z / l * .45f}; int was = MT; MT = surf; float u0 = flip, u1 = !flip;
    uint32_t hi = seen(c, n, fog), lo = seen(shade(c, .72f), n, fog); V3 a = {p.x - rx, p.y, p.z - rz}, b = {p.x + rx, p.y, p.z + rz}, C = b, d = a; C.y += h; d.y += h;
    put(a, lo, 255, u0, 1); put(b, lo, 255, u1, 1); put(C, hi, 255, u1, .01f); put(a, lo, 255, u0, 1); put(C, hi, 255, u1, .01f); put(d, hi, 255, u0, .01f); MT = was;
}
// A soft shadow lying on the ground, pushed away from the sun by something `tall` metres high.
static void shadow(const Fr *f, float s0, float s1, float l0, float l1, float h, float tall, float dark) {
    float k = tall * .5f / SUN.y, a = -(SUN.x * f->fx + SUN.z * f->fz) * k, l = -(SUN.x * f->fz - SUN.z * f->fx) * k, fog = haze(f->o); if (fog > .3f) return;
    float ea = fabsf(a) * .8f + .25f, el = fabsf(l) * .8f + .25f; s0 += a - ea; s1 += a + ea; l0 += l - el; l1 += l + el; int al = 255 * dark * SHADE_ * (1 - fog / .3f) * LIT; if (al < 4) return;
    ON(SHADOW, 0, quadA(at(f, s0, l0, h), at(f, s1, l0, h), at(f, s1, l1, h), at(f, s0, l1, h), 0x0C1014, al));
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
    {0x718B46, 0x637F40, 0x6F8F6A, 0x5C7F3C, 0x73904A, 0x3F86CC, 0xCFE2EC, 0x9A938A},
    {0x8A8446, 0x787642, 0x8A6A66, 0x66703C, 0x96683A, 0x5F6FA8, 0xF6C08C, 0x9A8A80},
    {0x5C7848, 0x526E44, 0x6C8078, 0x466540, 0x55733F, 0x7D8E9B, 0xB6C0C5, 0x7E7C7A},
    {0xE4EBF0, 0xD6E0E8, 0xB9C6D2, 0x7C9088, 0xDDE6EC, 0x9FB2C4, 0xDDE5EB, 0xBFC4CA},
    {0x7B8C6C, 0x728466, 0xC3CBCB, 0x687C5E, 0x728568, 0xCDD4D5, 0xC5CDCE, 0x8A857E}, // fog: the hills are lost in it
    {0x918A48, 0x848046, 0x9A7F58, 0xC07A34, 0xB8552F, 0x6FA3CC, 0xE8DAC0, 0x9A8E80}, // autumn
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
    V3 p = at(f, 0, lat, h); uint32_t k = hsh((int)(p.x * 7) + (int)(p.z * 13)); float w = (pine ? 3.6f : 5.2f) * sz * (.88f + (k & 31) / 128.f);
    shadow(f, -w * .4f, w * .4f, lat - w * .4f, lat + w * .4f, h + .3f, 1.6f * sz, .9f);
    sprite(pine ? PINE : LEAF, p, w, (pine ? 6.6f : 5.6f) * sz, shade(c, (pine ? 1.25f : 1.05f) * (.86f + ((k >> 5) & 31) / 110.f)), k & 1024);
}
static void bush(V3 p, float sz, uint32_t c, uint32_t k) { p.y -= .8f * sz; sprite(LEAF, p, 2.6f * sz, 2.4f * sz, shade(c, .85f + (k & 31) / 110.f), k & 64); }
static void house(const Fr *f, float lat, float h, uint32_t wall, uint32_t roof, float w, float l, bool snow) {
    if (unseen(at(f, 0, lat, h), w + l)) return;
    float s0 = -l / 2, s1 = l / 2, a = lat - w / 2, b = lat + w / 2, e = h + 3.0f, top = e + 2.2f; int skin = ((wall >> 16) & 255) - (wall & 255) > 60 ? BRICK : GRAIN; V3 eye = eye_in(f);
    shadow(f, s0 - .3f, s1 + .3f, a - .3f, b + .3f, h + .16f, 4, 1);
    ON(skin, 2.2f, box(f, s0, s1, a, b, h - 1, e, wall)); ON(STONE, 2, box(f, s0 - .06f, s1 + .06f, a - .06f, b + .06f, h - 1, h + .35f, 0xA49C8E));
    if (snow) roof = 0xEEF3F6;
    ON(snow ? GRAIN : SLATE, 2.6f, quad(at(f, s0 - .3f, a - .4f, e - .2f), at(f, s1 + .3f, a - .4f, e - .2f), at(f, s1 + .3f, lat, top), at(f, s0 - .3f, lat, top), roof);
        quad(at(f, s0 - .3f, b + .4f, e - .2f), at(f, s1 + .3f, b + .4f, e - .2f), at(f, s1 + .3f, lat, top), at(f, s0 - .3f, lat, top), roof));
    float g = eye.x < 0 ? s0 : s1, o = eye.x < 0 ? -.32f : .32f; ON(skin, 2.2f, tri(at(f, g, a, e), at(f, g, b, e), at(f, g, lat, top), wall));
    for (int k = -1; k <= 1; k += 2) quad(at(f, g + o, lat + k * (w / 2 + .4f), e - .2f), at(f, g + o, lat + k * (w / 2 + .4f), e - .45f), at(f, g + o, lat, top - .25f), at(f, g + o, lat, top), 0xF0EBDD); // barge boards
    ON(BRICK, 2, box(f, s1 - 1.5f, s1 - .7f, lat - .4f, lat + .4f, top - .8f, top + .8f, 0x9A5B45)); box(f, s1 - 1.55f, s1 - .65f, lat - .45f, lat + .45f, top + .8f, top + .92f, 0x8A8074); if (!afar(f, 90)) for (int k = -1; k <= 1; k += 2) box(f, s1 - 1.22f, s1 - .98f, lat + k * .2f - .11f, lat + k * .2f + .11f, top + .92f, top + 1.3f, 0xB4664A);
    float in = lat > 0 ? a - .05f : b + .05f; int n = l > 12 ? 5 : 3; // windows and door face the railway
    for (int i = 0; i < n; i++) {
        float x = s0 + l * (i + .5f) / n; bool door = i == n / 2; float y0 = h + (door ? 0 : .95f), hw = door ? .5f : .58f;
        ON(door ? WOOD : WINDOW, door ? .9f : 0, quad(at(f, x - hw, in, y0), at(f, x + hw, in, y0), at(f, x + hw, in, h + 2.25f), at(f, x - hw, in, h + 2.25f), door ? shade(snow ? 0x54707C : roof, .8f) : D->q.weather == W_CLEAR || D->q.weather == W_LEAVES ? 0x8FA2AE : 0xFFD48A));
        if (!door && !afar(f, 70)) box(f, x - hw - .08f, x + hw + .08f, in - .07f, in + .07f, y0 - .1f, y0, 0xC9C2B2);
    }
}
static void post(const Fr *f, float s, float l, float h0, float h1, float r0, float r1, uint32_t c);
static void person(const Fr *f, float s, float lat, float h, uint32_t seed, float bob) {
    if (unseen(at(f, s, lat, h), 1.5f)) return;
    static const uint32_t coat[6] = {0xA8443A, 0x3A6CA0, 0xC99A3A, 0x6A3E68, 0x3A7F70, 0xD8CDB2};
    static const uint32_t skin[4] = {0xE6BE9A, 0xC08A60, 0x80563C, 0xD6A47C};
    uint32_t c = coat[hsh(seed) % 6]; shadow(f, s - .2f, s + .2f, lat - .2f, lat + .2f, h + .04f, .9f, .9f); h += bob;
    if (afar(f, 55)) { box(f, s - .14f, s + .14f, lat - .22f, lat + .22f, h, h + 1.25f, c); box(f, s - .12f, s + .12f, lat - .12f, lat + .12f, h + 1.25f, h + 1.55f, skin[hsh(seed + 5) & 3]); return; }
    for (int k = -1; k <= 1; k += 2) box(f, s - .08f, s + .08f, lat + k * .09f - .07f, lat + k * .09f + .07f, h, h + .55f, 0x2F3640);
    post(f, s, lat, h + .45f, h + 1.0f, .23f, .19f, c); post(f, s, lat, h + 1.0f, h + 1.26f, .2f, .1f, c); for (int k = -1; k <= 1; k += 2) box(f, s - .06f, s + .06f, lat + k * .25f - .05f, lat + k * .25f + .05f, h + .6f, h + 1.16f, shade(c, .88f));
    ball(f, s, lat, h + 1.42f, .13f, .13f, .16f, skin[hsh(seed + 5) & 3]); ball(f, s + (seed & 1 ? 0 : .03f), lat, h + 1.5f, .145f, .145f, .1f, seed & 1 ? shade(coat[hsh(seed + 9) % 6], .7f) : 0x4A3626);
}
static void wheel(const Fr *f, float s, float l, float r, float turn, uint32_t c);
static void wagon(const Fr *f, float lat, int color, bool marked, float t) {
    if (unseen(at(f, 4.5f, lat, 0), 7)) return;
    static const uint32_t col[4] = {0x9A4034, 0x3F6C96, 0xB98C32, 0x4C7A50};
    float L = WAGON_LEN - 0.7f; uint32_t c = col[color & 3], iron = 0x35302D;
    shadow(f, 0, L, lat - 1.1f, lat + 1.1f, .03f, 2, 1.1f);
    ON(METAL, 1.5f, box(f, 0.3f, L, lat - 1.1f, lat + 1.1f, 0.78f, 1.05f, iron));
    for (int i = 0; i < 2; i++) for (int k = -1; k <= 1; k += 2) { float s = 1.9f + i * 4.6f; wheel(f, s, lat + k * .8f, .44f, D ? D->wheel / .44f : 0, 0x5A534D); box(f, s - .45f, s + .45f, lat + k * .98f - .04f, lat + k * .98f + .04f, .62f, .8f, iron); box(f, s - .1f, s + .1f, lat + k * 1.0f - .06f, lat + k * 1.0f + .06f, .34f, .62f, iron); }
    for (int k = -1; k <= 1; k += 2) { box(f, .05f, .3f, lat + k * .75f - .06f, lat + k * .75f + .06f, .85f, .97f, iron); box(f, 0, .07f, lat + k * .75f - .17f, lat + k * .75f + .17f, .74f, 1.08f, 0x5C5650); }
    if (color == 0) { ON(WOOD, 1.6f, box(f, 0.5f, L - .2f, lat - 1.2f, lat + 1.2f, 1.05f, 3.0f, c)); for (int k = -1; k <= 1; k += 2) { for (int i = 0; i < 4; i++) { float x = .55f + i * (L - 1.0f) / 3; box(f, x, x + .1f, lat + k * 1.22f - .04f, lat + k * 1.22f + .04f, 1.05f, 3, shade(c, .7f)); } box(f, L / 2 - .8f, L / 2 + .8f, lat + k * 1.22f - .03f, lat + k * 1.22f + .03f, 2.75f, 2.83f, iron); } barrel(f, .35f, L - .05f, lat, 1.42f, 2.05f, .93f, 2.21f, 8, 1, 0xB9B3A6); for (int i = 0; i < 2; i++) quad(at(f, i ? L - .06f : .36f, lat - 1.22f, 3.0f), at(f, i ? L - .06f : .36f, lat + 1.22f, 3.0f), at(f, i ? L - .06f : .36f, lat + .6f, 3.38f), at(f, i ? L - .06f : .36f, lat - .6f, 3.38f), shade(c, .9f)); }
    else if (color == 1) { ON(GLOSS, 1, barrel(f, .7f, L - .4f, lat, 2, 1, 0, 6.28319f, 18, 3, c)); for (int i = 0; i < 2; i++) disc(f, i ? L - .4f : .7f, lat, 2, 1, c); for (int i = 0; i < 3; i++) barrel(f, 1.4f + i * (L - 2.6f) / 2, 1.5f + i * (L - 2.6f) / 2, lat, 2, 1.03f, 0, 6.28319f, 14, 1, iron); post(f, L / 2, lat, 2.95f, 3.2f, .3f, .3f, c); }
    else if (color == 2) { ON(WOOD, 1.3f, box(f, 0.5f, L - .2f, lat - 1.2f, lat + 1.2f, 1.05f, 2.0f, c)); for (int k = -1; k <= 1; k += 2) for (int i = 0; i < 4; i++) { float x = .6f + i * (L - 1.1f) / 3; box(f, x, x + .1f, lat + k * 1.22f - .03f, lat + k * 1.22f + .03f, 1.05f, 2, iron); } ON(BALLAST, 1.6f, for (int i = 0; i < 3; i++) ball(f, 1.7f + i * (L - 3.2f) / 2, lat, 1.95f, 1.35f, 1.05f, .5f, 0x4A4642)); }
    else { ON(WOOD, 1.3f, box(f, 0.5f, L - .2f, lat - 1.2f, lat + 1.2f, 1.05f, 2.3f, c)); ON(WOOD, 1, for (int i = 0; i < 3; i++) box(f, 1 + i * 2.2f, 2.8f + i * 2.2f, lat - .8f, lat + .8f, 2.3f, 3.0f, 0xB08A5C)); }
    if (marked) { float y = 4.6f + .2f * sinf(t * 4); V3 p = at(f, L / 2, lat, y - .7f), q = at(f, L / 2, lat - .7f, y + .3f), r = at(f, L / 2, lat + .7f, y + .3f); quadA(p, q, r, r, 0xFFD23C, 255); }
}
static float RAILCAB;
static void rails(float s0, float s1, float step, int siding, uint32_t rail) {
    for (float s = s0; s < s1; s += step) {
        LIT = light(s + step / 2, RAILCAB); Fr a = frame(s), b = frame(s + step); float o0 = siding < 0 ? 0 : siding_off(siding, s - YARD0), o1 = siding < 0 ? 0 : siding_off(siding, s + step - YARD0);
        if (siding >= 0) { ON(BALLAST, 3, quad(at(&a, 0, o0 - 1.5f, -.1f), at(&a, 0, o0 + 1.5f, -.1f), at(&b, 0, o1 + 1.5f, -.1f), at(&b, 0, o1 - 1.5f, -.1f), 0x8C837A)); }
        for (int k = -1; k <= 1; k += 2) {
            float l = k * .72f;
            ON(GLOSS, 1, quad(at(&a, 0, o0 + l - .045f, .16f), at(&a, 0, o0 + l + .045f, .16f), at(&b, 0, o1 + l + .045f, .16f), at(&b, 0, o1 + l - .045f, .16f), rail));
            if (fabsf(s - RAILCAB) < 60) for (int j = -1; j <= 1; j += 2) quad(at(&a, 0, o0 + l + j * .1f, -.03f), at(&a, 0, o0 + l + j * .045f, .15f), at(&b, 0, o1 + l + j * .045f, .15f), at(&b, 0, o1 + l + j * .1f, -.03f), 0x6B4A38);
        }
    }
}
static void supplies(float s, float side) { // where tenders are filled: a water crane whose arm swings over, and a heap of coal
    Fr f = frame(s); if (afar(&f, 170)) return; static float swing; bool here = fabsf(D->s - 14.5f - s) < 24; float want = here && D->fillWater ? 1 : 0; if (here) swing += (want - swing) * .06f;
    float a = here ? swing * 1.5f : 0, l = 2.9f * side, r = 2.8f, c = -cosf(a) * r, q = -sinf(a) * r * side; uint32_t iron = 0x2F5D50;
    shadow(&f, -.4f, .4f, l - .4f, l + .4f, .02f, 3, .7f); ON(METAL, 1, post(&f, 0, l, -.3f, .5f, .3f, .24f, 0x3A3F40); post(&f, 0, l, .5f, 3.5f, .15f, .12f, iron); post(&f, 0, l, 3.5f, 3.75f, .2f, .1f, 0xC9A04A));
    for (int i = 0; i < 2; i++) quad(at(&f, 0, l, 3.3f + i * .2f), at(&f, c, l + q, 3.3f + i * .2f), at(&f, c, l + q, 3.36f + i * .2f), at(&f, 0, l, 3.36f + i * .2f), iron); quad(at(&f, 0, l, 3.3f), at(&f, c, l + q, 3.3f), at(&f, c, l + q, 3.56f), at(&f, 0, l, 3.56f), iron); quad(at(&f, 0, l - .1f, 3.56f), at(&f, c, l + q - .1f, 3.56f), at(&f, c, l + q + .1f, 3.56f), at(&f, 0, l + .1f, 3.56f), shade(iron, 1.2f));
    post(&f, c, l + q, 2.75f, 3.45f, .12f, .12f, 0x3A3634); if (here && D->fillWater && swing > .9f) post(&f, c, l + q, 1.9f, 2.75f, .09f, .07f, 0xBFE4F2);
    float o = 4.3f * side; ON(WOOD, 1, box(&f, -10, -6, o - 1.1f, o + 1.1f, -.3f, .9f, 0x7A5A40)); ON(BALLAST, 1.2f, ball(&f, -8, o, .85f, 1.8f, 1, .8f, 0x3A3634));
}
static void station(const Mark *m, const Pal *P, float t, bool terminus) {
    Fr f = frame(m->s - 30); float side = SEA > 0 ? -1 : 1; uint32_t id = m->station; bool snow = D->q.weather == W_SNOW;
    static const uint32_t roofs[4] = {0xB3473B, 0x2F6E78, 0x6B4A86, 0xC07A2C};
    uint32_t roof = roofs[id & 3], cream = 0xF1E4C6;
    float a = 1.75f * side, b = 7.5f * side, lo = a < b ? a : b, hi = a < b ? b : a;
    for (int i = 0; i < 6; i++) { float x = -38 + i * 17; ON(BRICK, 2, box(&f, x, x + 17, lo, hi, -.4f, .78f, 0x9A6A54)); ON(STONE, 2.4f, box(&f, x, x + 17, lo - .06f, hi + .06f, .78f, .9f, snow ? 0xE4EAEF : 0xACA79C)); }
    float e = a + side * .25f; quad(at(&f, -38, a, .92f), at(&f, 64, a, .92f), at(&f, 64, e, .92f), at(&f, -38, e, .92f), 0xF7F3E6);
    house(&f, 11.0f * side, 1, cream, roof, 6, 16, snow);
    // Canopy with a striped valance.
    shadow(&f, -9, 9, side > 0 ? 3.6f : -8, side > 0 ? 8 : -3.6f, .94f, 4, .9f); ON(WOOD, 2, box(&f, -9, 9, side > 0 ? 3.6f : -8, side > 0 ? 8 : -3.6f, 4.0f, 4.15f, snow ? 0xEEF3F6 : shade(roof, .8f)));
    for (int i = 0; i < 9; i++) quad(at(&f, -9 + i * 2, 3.58f * side, 3.6f), at(&f, -7 + i * 2, 3.58f * side, 3.6f), at(&f, -7 + i * 2, 3.58f * side, 4.05f), at(&f, -9 + i * 2, 3.58f * side, 4.05f), i & 1 ? cream : roof);
    for (int i = -1; i <= 1; i++) { post(&f, i * 8, 4 * side, .9f, 4, .1f, .07f, 0x3F5B52); post(&f, i * 8, 4 * side, .9f, 1.3f, .17f, .12f, 0x3F5B52); for (int k = -1; k <= 1; k += 2) quad(at(&f, i * 8, 4 * side, 3.2f), at(&f, i * 8, 4 * side, 3.32f), at(&f, i * 8 + k * .8f, 4 * side, 4), at(&f, i * 8 + k * .68f, 4 * side, 4), 0x3F5B52); }
    int crowd = m->done ? 2 : 8;
    for (int i = 0; i < crowd; i++) person(&f, -22 + i * 10.5f + hf(id * 31 + i) * 5, (3.4f + hf(id + i * 7) * 2.6f) * side, .9f, id * 13 + i, D->boarding >= 0 ? fabsf(sinf(t * 7 + i)) * .12f : 0);
    for (int i = 0; i < 3; i++) box(&f, -24 + i * 24, -22.8f + i * 24, 6.4f * side - .3f, 6.4f * side + .3f, .9f, 1.35f, 0x7A5A40), ball(&f, -23.4f + i * 24, 6.4f * side, 1.45f, .65f, .38f, .3f, i & 1 ? 0xC0587A : 0xD89A40); // flower tubs
    for (int i = 0; i < 2; i++) ON(WOOD, .8f, box(&f, 14 + i * 14, 16 + i * 14, 6.2f * side - .25f, 6.2f * side + .25f, 1.3f, 1.38f, 0x8A6A44); box(&f, 14 + i * 14, 16 + i * 14, 6.5f * side - .04f, 6.5f * side + .04f, 1.5f, 1.85f, 0x8A6A44); box(&f, 14.2f + i * 14, 14.35f + i * 14, 6.2f * side - .2f, 6.2f * side + .2f, .9f, 1.3f, 0x3A3F40); box(&f, 15.65f + i * 14, 15.8f + i * 14, 6.2f * side - .2f, 6.2f * side + .2f, .9f, 1.3f, 0x3A3F40)); // benches
    if (m->value || !terminus) { // stop marker beside the track, chequered
        Fr k = frame(m->s + 2.5f); box(&k, 0, .1f, 1.5f * side - .05f, 1.5f * side + .05f, 0, 3, 0x333333);
        for (int i = 0; i < 4; i++) quad(at(&k, 0, (1.2f + (i & 1) * .35f) * side, 2.6f + (i >> 1) * .35f), at(&k, 0, (1.55f + (i & 1) * .35f) * side, 2.6f + (i >> 1) * .35f), at(&k, 0, (1.55f + (i & 1) * .35f) * side, 2.95f + (i >> 1) * .35f), at(&k, 0, (1.2f + (i & 1) * .35f) * side, 2.95f + (i >> 1) * .35f), ((i ^ (i >> 1)) & 1) ? 0x202020 : 0xFFFFFF);
    }
    (void)P; supplies(m->s - 14.5f, -side);
}
// ---- tunnels, bridges and crossings
static const float ARCH[7][2] = {{-3.1f, -.3f}, {-3.1f, 3.3f}, {-2.0f, 4.9f}, {0, 5.5f}, {2.0f, 4.9f}, {3.1f, 3.3f}, {3.1f, -.3f}};
static void tunnel(const Feat *t, float cab) {
    static const uint32_t stone[4] = {0xB5A58C, 0xA8705A, 0x9AA0A0, 0xB08A62}; uint32_t c = stone[t->style], cap = D->q.weather == W_SNOW ? 0xF4F8FA : shade(c, 1.12f);
    int n = (int)((t->s1 - t->s0) / 7) + 1; float L = (t->s1 - t->s0) / n;
    for (int i = 0; i < n; i++) {
        float s = t->s0 + i * L; if (fabsf(s - cab) > FAR_) continue;
        Fr a = frame(s), b = frame(s + L); float la = light(s + .1f, cab), lb = light(s + L - .1f, cab);
        for (int k = 0; k < 6; k++) { LIT = (la + lb) / 2; ON(BRICK, 2, quadN(at(&a, 0, ARCH[k][0], ARCH[k][1]), at(&a, 0, ARCH[k + 1][0], ARCH[k + 1][1]), at(&b, 0, ARCH[k + 1][0], ARCH[k + 1][1]), at(&b, 0, ARCH[k][0], ARCH[k][1]), (V3[4]){{0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}}, shade(0x9A7C68, .72f + .06f * k))); }
        LIT = 1;
    }
    MT = STONE; TS = 2.4f; for (int e = 0; e < 2; e++) { // a stone face at each mouth
        Fr f = frame(e ? t->s1 : t->s0); float o = e ? .06f : -.06f, top = 8.2f;
        for (int k = -1; k <= 1; k += 2) quad(at(&f, 0, k * 3.1f, -1), at(&f, 0, k * 9.5f, -1), at(&f, 0, k * 9.5f, top), at(&f, 0, k * 3.1f, top), c);
        MT = GRAIN; for (int k = 1; k < 5; k++) quad(at(&f, 0, ARCH[k][0], ARCH[k][1]), at(&f, 0, ARCH[k + 1][0], ARCH[k + 1][1]), at(&f, 0, ARCH[k + 1][0], top), at(&f, 0, ARCH[k][0], top), c);
        for (int k = 0; k < 6; k++) quad(at(&f, o, ARCH[k][0], ARCH[k][1]), at(&f, o, ARCH[k + 1][0], ARCH[k + 1][1]), at(&f, o, ARCH[k + 1][0] * 1.17f, k == 5 ? -.3f : ARCH[k + 1][1] * 1.1f), at(&f, o, ARCH[k][0] * 1.17f, k ? ARCH[k][1] * 1.1f : -.3f), shade(c, k & 1 ? .78f : .86f));
        MT = STONE; box(&f, -.5f, .5f, -9.9f, 9.9f, top, top + .5f, cap);
        for (int k = -1; k <= 1; k += 2) box(&f, -.5f, .5f, k * 8.6f - .8f, k * 8.6f + .8f, -1, top + 1.1f, shade(c, .92f));
    }
    MT = PLAIN; TS = 1;
}
static void bridge(const Feat *b, float cab) {
    bool steel = b->style & 1; float base = SEA ? -5.5f : -8; uint32_t stone = b->style & 2 ? 0xB06A50 : 0xB9AB92, iron = b->style & 2 ? 0xA8402F : 0x3F7C6C;
    int n = (int)((b->s1 - b->s0) / 9) + 1; float L = (b->s1 - b->s0) / n;
    for (int i = 0; i < n; i++) {
        float s = b->s0 + i * L; if (fabsf(s - cab) > FAR_) continue;
        Fr f = frame(s), g = frame(s + L);
        #define SPAN(la, ha, lb, hb, c) quad(at(&f, 0, la, ha), at(&f, 0, lb, hb), at(&g, 0, lb, hb), at(&g, 0, la, ha), c)
        ON(steel ? WOOD : BALLAST, 2.5f, SPAN(-2.7f, -.09f, 2.7f, -.09f, steel ? 0x6B625A : 0x9C9287)); // deck
        MT = steel ? METAL : STONE; TS = 2.2f;
        for (int k = -1; k <= 1; k += 2) {
            float x = k * 2.7f, y = k * 3.0f;
            if (steel) {
                SPAN(x, -1.3f, x, .5f, shade(iron, .8f)); SPAN(x, .5f, y, .5f, iron); SPAN(x, 2.5f, y, 2.5f, iron); SPAN(x, 2.25f, x, 2.5f, shade(iron, .85f));
                box(&f, 0, .3f, x < y ? x : y, x < y ? y : x, .5f, 2.4f, iron);
                float d = .3f; V3 p = at(&f, 0, x, i & 1 ? .5f : 2.3f), q = at(&g, 0, x, i & 1 ? 2.3f : .5f), P = p, Q = q; P.y += d; Q.y += d; quad(p, q, Q, P, shade(iron, .9f)); // zigzag bracing
            } else { SPAN(x, -1.6f, x, .75f, shade(stone, .82f)); SPAN(y, -1.6f, y, .75f, shade(stone, .7f)); SPAN(x, .75f, y, .75f, D->q.weather == W_SNOW ? 0xF4F8FA : shade(stone, 1.1f)); }
        }
        TS = 2.2f; MT = STONE; if (i) { float w = steel ? .5f : .9f; box(&f, -w, w, -2.5f, 2.5f, base, -1.2f, shade(stone, .9f)); }
        #undef SPAN
        MT = PLAIN;
    }
    MT = STONE; TS = 1.8f; for (int e = 0; e < 2; e++) { Fr f = frame(e ? b->s1 : b->s0); float o = e ? -1 : 0; box(&f, o - .6f, o + 1.6f, -3.6f, -2.6f, -2, 1.4f, stone); box(&f, o - .6f, o + 1.6f, 2.6f, 3.6f, -2, 1.4f, stone); }
    MT = PLAIN; TS = 1;
}
static void crossing(const Feat *c, float t) {
    Fr f = frame((c->s0 + c->s1) / 2); float mid = (c->s0 + c->s1) / 2, w = 3.2f; uint32_t road = D->q.weather == W_SNOW ? 0xC4CBD2 : 0x5E5C5E; uint32_t h = hsh((uint32_t)(c->style * 31 + D->q.line * 7 + 3));
    for (int k = -1; k <= 1; k += 2) {
        float end = SEA == k ? 23 : 110, l = 2.3f, ph = -.05f;
        while (l < end) { float m = l + (l < 20 ? 6 : 15); if (m > end) m = end; float q = ground(mid, k * m) + .22f; ON(GRAIN, 3, quad(at(&f, -w, k * l, ph), at(&f, w, k * l, ph), at(&f, w, k * m, q), at(&f, -w, k * m, q), road)); if (l > 5) quad(at(&f, -.12f, k * l, ph + .04f), at(&f, .12f, k * l, ph + .04f), at(&f, .12f, k * (l + (m - l) * .5f), (ph + q) / 2 + .04f), at(&f, -.12f, k * (l + (m - l) * .5f), (ph + q) / 2 + .04f), 0xF1E9D2); l = m; ph = q; }
        ON(WOOD, 1.5f, quad(at(&f, -w, k * .85f, .12f), at(&f, w, k * .85f, .12f), at(&f, w, k * 2.4f, -.02f), at(&f, -w, k * 2.4f, -.02f), 0x7D6148));
        // Gate shut across the road, with its red target and a pair of winking lamps.
        float g = k * 4.3f; for (int i = 0; i < 3; i++) box(&f, -w - .3f, w + .3f, g - .05f, g + .05f, .3f + i * .42f, .45f + i * .42f, 0xF7F4EA);
        for (int i = -1; i <= 1; i++) box(&f, i * w - .1f, i * w + .1f, g - .09f, g + .09f, -.3f, i ? 1.7f : 1.35f, 0xF7F4EA);
        for (int i = 0; i < 8; i++) { float a = i * .7854f, b = a + .7854f; tri(at(&f, 0, g + k * .08f, .85f), at(&f, cosf(a) * .45f, g + k * .08f, .85f + sinf(a) * .45f), at(&f, cosf(b) * .45f, g + k * .08f, .85f + sinf(b) * .45f), 0xD8362C); tri(at(&f, 0, g - k * .08f, .85f), at(&f, cosf(a) * .45f, g - k * .08f, .85f + sinf(a) * .45f), at(&f, cosf(b) * .45f, g - k * .08f, .85f + sinf(b) * .45f), 0xD8362C); }
        float ps = -k * (w + .9f); post(&f, ps, g, -.3f, 2.9f, .07f, .06f, 0x3A3A3A); box(&f, ps - .08f, ps + .08f, g - .65f, g + .65f, 2.3f, 2.95f, 0x222222);
        bool blink = fmodf(t, 1) < .5f; for (int i = -1; i <= 1; i += 2) for (int v = -1; v <= 1; v += 2) disc(&f, ps + v * .1f, g + i * .33f, 2.62f, .2f, (i > 0) == blink ? 0xFF5038 : 0x5A1C18);
        // Somebody waiting: a car, a tractor or a delivery van.
        uint32_t who = hsh(h + k + 1); static const uint32_t paint[5] = {0x2F7FD0, 0xE8A23A, 0x4A9A55, 0xC8483C, 0xF1E4C6}; uint32_t col = shade(paint[who % 5], .85f); int kind = (who >> 4) % 3; float x = -k * 1.4f, n = k * 6.0f, o = k * (kind == 1 ? 9.2f : 10.2f), lo = n < o ? n : o, hi = n < o ? o : n, y = ground(mid, k * 8) + .2f;
        for (int i = 0; i < 2; i++) for (int v = -1; v <= 1; v += 2) { float r = kind == 1 && i ? .75f : .38f, wl = i ? o - k * 1.0f : n + k * .8f; Fr q = {at(&f, x + v * .8f, wl, y), f.fz, -f.fx, 0}; wheel(&q, 0, v > 0 ? -.14f : .14f, r, 0, 0xB9BCBE); }
        shadow(&f, x - .9f, x + .9f, lo, hi, y + .03f, 1.2f, 1.2f); MT = GLOSS;
        if (kind == 0) { box(&f, x - .85f, x + .85f, lo, hi, y + .35f, y + 1.05f, col); box(&f, x - .7f, x + .7f, lo + 1.1f, hi - .8f, y + 1.05f, y + 1.65f, 0x3E5560); box(&f, x - .72f, x + .72f, lo + 1.1f, hi - .8f, y + 1.65f, y + 1.75f, col); }
        else if (kind == 1) { box(&f, x - .4f, x + .4f, lo, hi, y + .6f, y + 1.4f, 0xC8483C); float cx_ = o - k * .9f; box(&f, x - .6f, x + .6f, cx_ - .65f, cx_ + .65f, y + 2.4f, y + 2.5f, 0x7A2A22); box(&f, x - .2f, x + .2f, cx_ - .2f, cx_ + .2f, y + 1.4f, y + 2.4f, 0x2F6E78); }
        else { box(&f, x - .95f, x + .95f, lo, hi, y + .4f, y + 1.3f, col); float a = n + k * 1.0f; box(&f, x - .95f, x + .95f, a < o ? a : o, a < o ? o : a, y + 1.3f, y + 2.5f, col); box(&f, x - .8f, x + .8f, (n + k * .3f) < a ? n + k * .3f : a, (n + k * .3f) < a ? a : n + k * .3f, y + 1.3f, y + 2.0f, 0x3E5560); }
        MT = PLAIN;
    }
    ON(WOOD, 1.5f, quad(at(&f, -w, -.6f, .12f), at(&f, w, -.6f, .12f), at(&f, w, .6f, .12f), at(&f, -w, .6f, .12f), 0x7D6148));
    float hs = SEA > 0 ? -1 : 1; Fr k = frame(mid + 11); house(&k, hs * 11, -.3f, 0xF1E4C6, 0x54707C, 5, 7, D->q.weather == W_SNOW); // keeper's cottage
}
static void signal_post(const Mark *m) {
    Fr f = frame(m->s); float l = -2.6f; bool go = m->clear;
    shadow(&f, -.1f, .1f, l - .1f, l + .1f, -.02f, 6, .6f); post(&f, 0, l, -.3f, 6.2f, .13f, .09f, 0xE2E2DA); post(&f, 0, l, 6.2f, 6.6f, .13f, .02f, 0xB03A2E); post(&f, 0, l, -.3f, 1.2f, .16f, .15f, 0x2B2B2B); for (int k = -1; k <= 1; k += 2) box(&f, .22f, .26f, l + k * .14f - .02f, l + k * .14f + .02f, -.3f, 5.4f, 0x3A3A3A); if (!afar(&f, 60)) for (int k = 0; k < 9; k++) box(&f, .22f, .26f, l - .14f, l + .14f, .3f + k * .56f, .34f + k * .56f, 0x3A3A3A);
    float dx = go ? 1.15f : 1.5f, dy = go ? 1.0f : 0; // arm drops to clear
    V3 a = at(&f, -.15f, l, 5.6f), b = at(&f, -.15f, l - dx, 5.6f - dy), c = at(&f, -.15f, l - dx, 6.0f - dy), d = at(&f, -.15f, l, 6.0f);
    EVEN = true; quad(a, b, c, d, 0xD8362C);
    float u = .68f, v = .84f;
    quad(at(&f, -.17f, l - dx * u, 5.6f - dy * u), at(&f, -.17f, l - dx * v, 5.6f - dy * v), at(&f, -.17f, l - dx * v, 6.0f - dy * v), at(&f, -.17f, l - dx * u, 6.0f - dy * u), 0xFFFFFF);
    disc(&f, -.2f, l + .4f, 5.7f, .34f, 0x222222); disc(&f, -.22f, l + .4f, 5.7f, .26f, go ? 0x50FF90 : 0xFF5038); EVEN = false;
}
// A soft puff facing the camera, for steam and clouds. Turning the picture round makes each one different.
static void puff(V3 p, float cy, float sy, float w, float h, float turn, uint32_t c, int al) {
    if (N + 6 > MAXN) return;
    static const int8_t K[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}; static const uint8_t I[6] = {0, 1, 2, 0, 2, 3}; float a = cosf(turn), b = sinf(turn); int was = MT; MT = PUFF;
    for (int i = 0; i < 6; i++) { const int8_t *k = K[I[i]]; float x = (k[0] * a - k[1] * b) * w * 1.35f, y = (k[0] * b + k[1] * a) * h * 1.35f; put((V3){p.x + cy * x, p.y + y, p.z - sy * x}, k[1] < 0 ? shade(c, .84f) : c, al, .5f + k[0] * .49f, .5f - k[1] * .49f); }
    MT = was;
}
// One of our own coaches, 15 m long, starting at the frame.
static void wheel(const Fr *f, float s, float l, float r, float turn, uint32_t c);
static void coach(const Fr *f, uint32_t body) {
    if (unseen(at(f, 7.2f, 0, 0), 9.5f)) return;
    bool plain = afar(f, 55); uint32_t dark = 0x2B2624, glass = D->q.weather == W_CLEAR || D->q.weather == W_LEAVES ? 0x33444E : 0xF0C070; shadow(f, 0, 14.4f, -1.2f, 1.2f, .03f, 3, 1.2f);
    ON(METAL, 2, box(f, 0, 14.4f, -1.15f, 1.15f, .8f, 1.0f, dark)); if (!afar(f, 40)) for (int i = 0; i < 4; i++) box(f, 5.6f + i * .8f, 6.3f + i * .8f, -1.0f, 1.0f, .5f, .8f, dark);
    MT = GLOSS; for (int i = 0, n = plain ? 1 : 3; i < n; i++) { float w = 14.4f / n; box(f, i * w, i * w + w, -1.3f, 1.3f, 1.0f, 2.02f, body); box(f, i * w, i * w + w, -1.3f, 1.3f, 2.02f, 3.3f, 0xE6D8B8); } MT = PLAIN;
    barrel(f, -.1f, 14.5f, 0, 1.55f, 2.2f, .9f, 2.24f, 10, 2, 0x5A5855); for (int i = 0; i < 2; i++) quad(at(f, i ? 14.42f : -.02f, -1.35f, 3.28f), at(f, i ? 14.42f : -.02f, 1.35f, 3.28f), at(f, i ? 14.42f : -.02f, .8f, 3.6f), at(f, i ? 14.42f : -.02f, -.8f, 3.6f), 0xCFC2A4);
    if (!plain) for (int i = 0; i < 5; i++) post(f, 1.8f + i * 2.7f, 0, 3.7f, 3.9f, .14f, .2f, 0x4A4744);
    for (int k = -1; k <= 1; k += 2) {
        box(f, .05f, 14.35f, k * 1.31f - .012f, k * 1.31f + .012f, 1.98f, 2.05f, 0xC9A04A); if (!plain) box(f, .05f, 14.35f, k * 1.31f - .012f, k * 1.31f + .012f, 1.1f, 1.14f, 0xC9A04A);
        for (int i = 0; i < 6; i++) { float x = .8f + i * 2.25f; if (!plain) box(f, x - .06f, x + 1.66f, k * 1.31f - .015f, k * 1.31f + .015f, 2.16f, 3.06f, 0x6A4A30); ON(GLOSS, 1, quad(at(f, x, k * 1.332f, 2.22f), at(f, x + 1.6f, k * 1.332f, 2.22f), at(f, x + 1.6f, k * 1.332f, 3.0f), at(f, x, k * 1.332f, 3.0f), glass)); if (!plain && !(i % 3)) { box(f, x + 1.76f, x + 1.79f, k * 1.31f - .01f, k * 1.31f + .01f, 1.05f, 3.2f, dark); box(f, x + 1.9f, x + 1.94f, k * 1.35f - .03f, k * 1.35f + .03f, 1.8f, 2.1f, 0xC9A04A); } }
    }
    for (int i = 0; i < 4; i++) { float x = i < 2 ? 1.2f + i * 1.8f : 9.6f + (i - 2) * 1.8f; for (int k = -1; k <= 1; k += 2) wheel(f, x + .45f, k * .98f, .44f, D->wheel / .44f, 0x5A534D); }
    for (int k = 0; k < 2; k++) box(f, .9f + k * 8.4f, 4.4f + k * 8.4f, -1.12f, 1.12f, .5f, .74f, dark); // bogie frames
}
// ---- engines from outside, the crane, and what it rescues
static void tube(const Fr *f, float s0, float s1, float h, float r, uint32_t c) { // lying along the track
    barrel(f, s0, s1, 0, h, r, 0, 6.28319f, r > .5f ? 18 : 10, s1 - s0 > 2 ? 3 : 1, c); float ex = eye_in(f).x; if (ex > s1 - PEEK) disc(f, s1, 0, h, r, c); else if (ex < s0 + PEEK) disc(f, s0, 0, h, r, c);
}
static void post(const Fr *f, float s, float l, float h0, float h1, float r0, float r1, uint32_t c) { // standing up
    if (unseen(at(f, s, l, h0), r0 + r1 + .3f)) return;
    V3 e = eye_in(f); float es = e.x - s, el = e.y - l; if (afar(f, 40)) { float r = (r0 + r1) * .45f; box(f, s - r, s + r, l - r, l + r, h0, h1, c); return; } int n = r0 + r1 > .3f ? 12 : 6; float big = fmaxf(r0, r1), top = e.z > h1 - PEEK;
    for (int i = 0; i < n; i++) {
        float a = i * 6.28319f / n, b = a + 6.28319f / n, sa = sinf(a), ca = cosf(a), sb = sinf(b), cb = cosf(b), tilt = (r0 - r1) / (h1 - h0);
        if (top) triN(at(f, s + sa * r1, l + ca * r1, h1), at(f, s + sb * r1, l + cb * r1, h1), at(f, s, l, h1), NULL, c);
        if (fabsf(tilt) < .6f && es * sa + el * ca < big * .5f - PEEK && es * sb + el * cb < big * .5f - PEEK) continue;
        V3 na = unit(dirn(f, sa, ca, tilt)), nb = unit(dirn(f, sb, cb, tilt)); quadN(at(f, s + sa * r0, l + ca * r0, h0), at(f, s + sb * r0, l + cb * r0, h0), at(f, s + sb * r1, l + cb * r1, h1), at(f, s + sa * r1, l + ca * r1, h1), (V3[4]){na, nb, nb, na}, c);
    }
}
// Something turned on a lathe: heights and widths, bottom to top. Domes, chimneys and safety valves.
static void turned(const Fr *f, float s, const float (*v)[2], int n, float h, uint32_t c) {
    if (unseen(at(f, s, 0, h), .8f)) return;
    for (int j = 0; j + 1 < n; j++) for (int i = 0; i < 16; i++) {
        float a = i * .392699f, b = a + .392699f, sa = sinf(a), ca = cosf(a), sb = sinf(b), cb = cosf(b), t[2]; for (int k = 0; k < 2; k++) { int lo = j + k > 0 ? j + k - 1 : 0, hi = j + k + 1 < n ? j + k + 1 : n - 1; t[k] = (v[lo][1] - v[hi][1]) / (v[hi][0] - v[lo][0] + .001f); }
        V3 p[4] = {at(f, s + sa * v[j][1], ca * v[j][1], h + v[j][0]), at(f, s + sb * v[j][1], cb * v[j][1], h + v[j][0]), at(f, s + sb * v[j + 1][1], cb * v[j + 1][1], h + v[j + 1][0]), at(f, s + sa * v[j + 1][1], ca * v[j + 1][1], h + v[j + 1][0])}, q[4] = {unit(dirn(f, sa, ca, t[0])), unit(dirn(f, sb, cb, t[0])), unit(dirn(f, sb, cb, t[1])), unit(dirn(f, sa, ca, t[1]))};
        if (dot(q[0], sub(E, p[0])) < -PEEK && dot(q[1], sub(E, p[1])) < -PEEK && dot(q[2], sub(E, p[2])) < -PEEK && dot(q[3], sub(E, p[3])) < -PEEK) continue;
        quadN(p[0], p[1], p[2], p[3], q, c);
    }
}
static const float DOME[6][2] = {{0, .36f}, {.06f, .3f}, {.22f, .29f}, {.36f, .25f}, {.44f, .15f}, {.47f, .01f}}, CHIMNEY[7][2] = {{-.02f, .34f}, {.07f, .22f}, {.2f, .185f}, {.5f, .2f}, {.53f, .27f}, {.6f, .27f}, {.63f, .22f}};
static void wheel(const Fr *f, float s, float l, float r, float turn, uint32_t c) {
    if (unseen(at(f, s, l, r), r + .2f)) return;
    float o = l > 0 ? .05f : -.05f;
    if (BARE) { for (int i = 0; i < 14; i++) { float a = i * .4488f, b = a + .4488f; tri(at(f, s, l, r), at(f, s + cosf(a) * r, l, r + sinf(a) * r), at(f, s + cosf(b) * r, l, r + sinf(b) * r), c); } return; }
    if ((eye_in(f).y - l) * o < -PEEK * .05f) o = -o; // seen from inside, it looks the same
    if (N + 12 > MAXN) return;
    float x = cosf(turn), y = sinf(turn), g = haze(f->o); V3 n = unit((V3){f->fz * o * 14, .45f, -f->fx * o * 14}); uint32_t k0 = seen(0xC4C8CC, n, g), k1 = seen(c, n, g);
    static const int8_t K[4][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}}; static const uint8_t I[6] = {0, 1, 2, 0, 2, 3}; int was = MT; V3 p[4];
    MT = TYRE; for (int i = 0; i < 4; i++) p[i] = at(f, s + K[i][0] * r, l + o * .6f, r + K[i][1] * r); for (int i = 0; i < 6; i++) { const int8_t *k = K[I[i]]; put(p[I[i]], k0, 255, .5f + k[0] * .5f, .5f - k[1] * .5f); }
    // The crank pin in the picture points along (cos turn, sin turn), where the rods expect it.
    MT = WHEEL; for (int i = 0; i < 4; i++) { float u = K[i][0], v = K[i][1]; p[i] = at(f, s + (v * x - u * y) * r, l + o, r + (v * y + u * x) * r); } for (int i = 0; i < 6; i++) { const int8_t *k = K[I[i]]; put(p[I[i]], k1, 255, .5f + k[0] * .5f, .5f + k[1] * .5f); }
    MT = was;
}
static void fitting(const Fr *f, float s, int kit) { // on the front of an engine, whose buffer beam is at s
    if (kit == KIT_PLOUGH) for (int k = -1; k <= 1; k += 2) {
        quad(at(f, s + 1.5f, 0, .12f), at(f, s + .15f, k * 1.6f, .12f), at(f, s - .1f, k * 1.7f, 1.7f), at(f, s + 1.0f, 0, 1.35f), k > 0 ? 0xE9A92C : 0xD0912A);
        for (int i = 0; i < 3; i++) { float a = i * .33f + .08f, b = a + .14f; quad(at(f, s + 1.52f - 1.35f * a, k * 1.6f * a, .3f), at(f, s + 1.52f - 1.35f * b, k * 1.6f * b, .3f), at(f, s + 1.1f - 1.1f * b, k * 1.66f * b, 1.25f), at(f, s + 1.1f - 1.1f * a, k * 1.66f * a, 1.25f), 0x2B2B2B); }
    } else if (kit == KIT_LAMP) { box(f, s - .5f, s, -.32f, .32f, 1.25f, 1.9f, 0x3A3A3A); disc(f, s + .02f, 0, 1.58f, .3f, 0xFFF3B0); }
    else if (kit == KIT_BRUSH) for (int k = -1; k <= 1; k += 2) { box(f, s, s + .7f, k * .75f - .3f, k * .75f + .3f, .45f, .8f, 0x2F6E78); box(f, s + .05f, s + .65f, k * .75f - .28f, k * .75f + .28f, .02f, .45f, 0xE9B44A); }
}
// A whole engine standing at f, chimney forwards. Returns the length from buffer to buffer.
static float COALS = 1, FUNNEL; // how full the tender is, and how high the last engine's chimney reaches
static float engine_model(const Fr *f, int e, uint32_t body, uint32_t trim, uint32_t rim, float turn, int kit, float dirt) {
    const EngineDef *d = &ENGINES[e]; const char *w = d->wheels; int lead = (w[0] - '0') / 2, n = (w[2] - '0') / 2, trail = (w[4] - '0') / 2; bool tank = strchr(w, 'T') != NULL, saddle = strchr(w, 'S') != NULL;
    float R = d->mph >= 60 ? .85f : d->mph >= 45 ? .72f : d->mph >= 35 ? .62f : .55f, sp = 2 * R + .14f, W = lead * .9f + n * sp + trail * .9f, L = W + 1.2f; if (L < 5.4f) L = 5.4f;
    float tl = tank ? 0 : 3.6f, front = (L + tl) / 2, rear = front - L, p = R + .55f, r = d->mass > 80 ? .85f : .74f, by = p + r + .1f, cabf = rear + 1.8f; uint32_t dark = 0x2E2B2C;
    body = mix(body, 0x6B5A40, dirt * .45f); trim = mix(trim, 0x6B5A40, dirt * .5f); rim = mix(rim, 0x4A4034, dirt * .5f);
    shadow(f, rear - tl, front, -1.1f, 1.1f, .03f, 2.4f, 1.3f); ON(METAL, 1.2f, box(f, rear, front, -.7f, .7f, R * .9f, p, dark)); box(f, rear, front, -1.28f, 1.28f, p, p + .1f, trim); MT = GLOSS;
    float x = front - .7f - (L - 1.2f - W) / 2;
    for (int i = 0; i < lead; i++, x -= .9f) for (int k = -1; k <= 1; k += 2) wheel(f, x - .4f, k * .86f, .36f, turn * 2, rim);
    float x0 = x - sp / 2; for (int i = 0; i < n; i++, x -= sp) for (int k = -1; k <= 1; k += 2) wheel(f, x - sp / 2, k * .86f, R, turn, rim);
    for (int i = 0; i < trail; i++, x -= .9f) for (int k = -1; k <= 1; k += 2) wheel(f, x - .45f, k * .86f, .36f, turn * 2, rim);
    for (int k = -1; k <= 1; k += 2) { float cx = cosf(turn) * R * .44f, cy = R + sinf(turn) * R * .44f, l = k * 1.0f; box(f, x0 - (n - 1) * sp + cx - .1f, x0 + cx + .1f, l - .04f, l + .04f, cy - .07f, cy + .07f, 0xC9CED2); box(f, front - 1.5f, front - .5f, k * 1.12f - .18f, k * 1.12f + .18f, R * .7f, R * .7f + .5f, body); }
    tube(f, cabf, front - 1.35f, by, r, body); ON(METAL, 1.4f, tube(f, front - 1.35f, front - .3f, by, r + .02f, dark); disc(f, front - .28f, 0, by, r * .8f, 0x3E3A39)); disc(f, front - .25f, 0, by, r * .16f, 0xC9CED2); for (int k = -1; k <= 1; k += 2) box(f, front - .28f, front - .24f, k > 0 ? 0 : -r * .74f, k > 0 ? r * .2f : 0, by + k * .22f - .03f, by + k * .22f + .03f, 0x8A8E90); for (int i = 0; i < 2; i++) tube(f, cabf + .7f + i * (front - 2.6f - cabf), cabf + .8f + i * (front - 2.6f - cabf), by, r + .03f, trim);
    FUNNEL = by + r + .55f; turned(f, front - .85f, CHIMNEY, 7, by + r - .05f, dark); turned(f, (cabf + front) / 2 - .3f, DOME, 6, by + r - .05f, trim); post(f, cabf + .5f, 0, by + r - .05f, by + r + .3f, .13f, .1f, 0xC9A04A);
    for (int k = -1; k <= 1; k += 2) barrel(f, cabf, front - .6f, k * (r * .86f), by + r * .6f, .022f, 0, 6.28319f, 5, 1, 0xDDD6B8);
    box(f, rear, cabf, -1.2f, 1.2f, p + .1f, p + 1.25f, body); for (int k = -1; k <= 1; k += 2) { box(f, rear, rear + .2f, k * 1.1f - .1f, k * 1.1f + .1f, p + 1.25f, p + 2.15f, body); box(f, cabf - .2f, cabf, k * 1.1f - .1f, k * 1.1f + .1f, p + 1.25f, p + 2.15f, body); }
    box(f, cabf - .1f, cabf, -1.2f, 1.2f, p + 1.25f, p + 2.15f, shade(body, .8f)); MT = PLAIN; barrel(f, rear - .15f, cabf + .2f, 0, p + .82f, 1.92f, .79f, 2.35f, 8, 1, dark); for (int i = 0; i < 2; i++) { float x = i ? cabf : rear; quad(at(f, x, -1.2f, p + 2.12f), at(f, x, 1.2f, p + 2.12f), at(f, x, .75f, p + 2.58f), at(f, x, -.75f, p + 2.58f), shade(body, .9f)); } MT = GLOSS; for (int k = -1; k <= 1; k += 2) ON(GLOSS, 1, disc(f, cabf + .02f, k * .82f, p + 1.75f, .23f, 0xC9A04A); disc(f, cabf + .04f, k * .82f, p + 1.75f, .18f, 0x2C3A42)); MT = GLOSS;
    if (saddle) box(f, cabf + .3f, front - 1.6f, -r - .08f, r + .08f, by - .1f, by + r + .1f, body); else if (tank) for (int k = -1; k <= 1; k += 2) { box(f, cabf, front - 1.9f, k * 1.0f - .22f, k * 1.0f + .22f, p + .1f, p + 1.15f, body); box(f, cabf + .2f, front - 2.1f, k * 1.0f - .24f, k * 1.0f + .24f, p + .55f, p + .65f, trim); }
    box(f, front - .1f, front + .05f, -1.28f, 1.28f, p - .35f, p + .1f, 0xB4322A); for (int k = -1; k <= 1; k += 2) { barrel(f, front + .05f, front + .34f, k * .8f, p - .13f, .09f, 0, 6.28319f, 8, 1, dark); barrel(f, front + .3f, front + .37f, k * .8f, p - .13f, .22f, 0, 6.28319f, 12, 1, 0x6A6662); disc(f, front + .37f, k * .8f, p - .13f, .22f, 0x8A8682); box(f, front + .06f, front + .22f, k * .95f - .1f, k * .95f + .1f, p + .1f, p + .4f, 0xE6DCC0); disc(f, front + .23f, k * .95f, p + .25f, .075f, 0xFFF6D0); }
    if (!tank) { float a = rear - .25f - tl + .25f, b = rear - .3f; box(f, a, b, -1.2f, 1.2f, p - .2f, p + 1.2f, body); box(f, a + .2f, b - .2f, -1.22f, 1.22f, p + .55f, p + .65f, trim); ON(BALLAST, 1.2f, ball(f, (a + b) / 2, 0, p + .95f + .2f * COALS, ((b - a) / 2 - .15f) * (.7f + .3f * COALS), .75f + .25f * COALS, .16f + .4f * COALS, 0x3A3634)); MT = GLOSS; for (int i = 0; i < 3; i++) for (int k = -1; k <= 1; k += 2) wheel(f, a + .6f + i * 1.05f, k * .86f, .42f, turn * 1.5f, rim); }
    MT = PLAIN; fitting(f, front + .3f, kit); return L + tl;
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
    float front = d->stage == R_FETCH ? d->craneS + CRANE_LEN : d->s + CRANE_LEN; Fr f = frame(front - CRANE_LEN / 2); uint32_t c = 0xD0982A, k0 = 0x2F2C2B; bool up = d->stage == R_LIFT;
    shadow(&f, -CRANE_LEN / 2, CRANE_LEN / 2, -1.2f, 1.2f, .03f, 2.4f, 1.2f); MT = GLOSS; box(&f, -CRANE_LEN / 2 + .4f, CRANE_LEN / 2 - .3f, -1.2f, 1.2f, .85f, 1.25f, k0); box(&f, -CRANE_LEN / 2 + .4f, CRANE_LEN / 2 - .3f, -1.24f, 1.24f, 1.0f, 1.12f, 0xD8412F);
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
    MT = PLAIN; float drop = up ? d->hy : top - .9f, sw = up ? d->sway : sinf(t * 1.3f) * .05f * (fabsf(d->v) > .5f); V3 p = at(&b, R, 0, top), q = at(&b, R, sw, drop);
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
        else if (story == 2 && i < 6) ON(WOOD, .7f, box(&f, s - .7f, s + .7f, side * (6.1f + (i & 1) * .9f) - .5f, side * (6.1f + (i & 1) * .9f) + .5f, g, g + .8f + (i % 3 == 0) * .6f, i & 1 ? 0xD8B860 : 0xC8A650));
    }
    if (story == 1) for (int i = 0; i < 8; i++) { float a = i * .7854f, b = a + .7854f; tri(at(&f, 9, side * 5.2f, -.2f), at(&f, 9 + cosf(a) * 9.5f, side * (5.2f + sinf(a) * 2.6f), -.2f), at(&f, 9 + cosf(b) * 9.5f, side * (5.2f + sinf(b) * 2.6f), -.2f), i & 1 ? 0x8A6B48 : 0x80623F); }
    // Everybody is well, and waving.
    quad(at(&f, 5, -side * 6.6f, -.1f), at(&f, 9, -side * 6.6f, -.1f), at(&f, 9, -side * 9, -.1f), at(&f, 5, -side * 9, -.1f), 0xD8412F); box(&f, 6.6f, 7.4f, -side * 7.8f - .3f, -side * 7.8f + .3f, -.1f, .3f, 0xB98A55);
    static const uint32_t coat[5] = {0xE8742C, 0xE8742C, 0x2FA7B0, 0x7A4BA0, 0xF2C230}; for (int i = 0; i < 5; i++) waver(&f, i < 2 ? -1 + i * 19 : 3.5f + i * 1.7f, -side * (i < 2 ? 4.0f : 7 + (i & 1)), -.3f, coat[i], t * 5 + i * 1.7f);
    if (d->stage < R_COUPLE) { Fr g = frame(d->site - 1.2f); float l = -side * 2.6f; box(&g, -.05f, .05f, l - .05f, l + .05f, -.3f, 2.4f, 0xEDE6D6); float w = .12f * sinf(t * 4); quad(at(&g, 0, l, 2.4f), at(&g, 0, l - side * .9f, 2.3f + w), at(&g, 0, l - side * .9f, 1.7f + w), at(&g, 0, l, 1.8f), 0xE0301E); }
    if (d->stage == R_LIFT) { // the hook's shadow, and a green glow where the wheels belong
        const Stray *v = &d->stray[d->cur]; float x = d->hx + d->sway, m = v->s + WAGON_LEN / 2 - d->site; if (d->load >= 0) for (int k = -1; k <= 1; k += 2) quadA(at(&f, m - 4, k * 1.5f - .15f, .22f), at(&f, m + 4, k * 1.5f - .15f, .22f), at(&f, m + 4, k * 1.5f + .15f, .22f), at(&f, m - 4, k * 1.5f + .15f, .22f), 0x7CE07A, 255);
        for (int i = 0; i < 8; i++) { float a = i * .7854f, b = a + .7854f; V3 c = at(&f, m, x, .2f), p = at(&f, m + sinf(a) * .5f, x + cosf(a) * .5f, .2f), q = at(&f, m + sinf(b) * .5f, x + cosf(b) * .5f, .2f); quadA(c, p, q, q, 0x1A1A1A, 255); }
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
    memset(raw, 0, sizeof raw); memset(cell, 0, sizeof cell); N = 0; BARE = true; view_all(); engine_model(m, e, 0, 0, 0, 0, 0, 0); BARE = false;
    // The picture plane: faces the eye, through the middle of the engine. Everything here is measured from the eye.
    V3 c = at(m, 0, 0, 1.8f); c.x -= E.x; c.y -= E.y; c.z -= E.z; float D0 = sqrtf(c.x * c.x + c.y * c.y + c.z * c.z), g = sqrtf(c.x * c.x + c.z * c.z);
    V3 w = {c.x / D0, c.y / D0, c.z / D0}, r = {c.z / g, 0, -c.x / g}, u = {-w.y * w.x * D0 / g, g / D0, -w.y * w.z * D0 / g};
    for (int i = 0; i + 2 < N; i += 3) {
        if (SURF[i / 3] == SHADOW) continue;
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
    int from = N; BARE = true; engine_model(m, e, 0x9AA0A4, 0x8A9094, 0x787E82, 0, 0, 0); BARE = false;
    for (int i = from; i < N; i++) { Vert *v = &O[i]; if (SURF[i / 3] == SHADOW) continue; if (!(i % 3)) SURF[i / 3] = PLAIN; v->a = 255; float l = (v->r + v->g + v->b) / 480.f; uint32_t c = mix(0x141E25, 0x35454F, l); v->r = c >> 16; v->g = c >> 8; v->b = c; }
}
static void shadow_draw(const Shadow *h, int al) {
    float all = 0; for (int i = 0; i < h->n; i++) { V3 p = h->p[i], q = h->p[(i + 1) % h->n]; all += sqrtf((q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y) + (q.z - p.z) * (q.z - p.z)); }
    float step = all / roundf(all / .72f), on = step * .6f, run = 0, W = .055f;
    for (int i = 0; i < h->n; i++) { V3 p = h->p[i], q = h->p[(i + 1) % h->n]; float x = q.x - p.x, y = q.y - p.y, z = q.z - p.z, len = sqrtf(x * x + y * y + z * z); if (len < .001f) continue; x /= len; y /= len; z /= len;
        V3 e = {E.x - p.x, E.y - p.y, E.z - p.z}, s = {y * e.z - z * e.y, z * e.x - x * e.z, x * e.y - y * e.x}; float l = W / sqrtf(s.x * s.x + s.y * s.y + s.z * s.z), f = .004f; s.x *= l; s.y *= l; s.z *= l;
        for (float t = 0; t < len;) { float ph = fmodf(run + t, step), to; if (step - ph < .001f) { t += .002f; continue; } if (ph >= on) { t += step - ph; continue; } to = fminf(len, t + on - ph) + .0005f;
            float t0 = t - (t == 0 ? W * .6f : 0), t1 = to + (to > len ? W * .6f : 0); V3 b = {p.x + x * t0 + e.x * f, p.y + y * t0 + e.y * f, p.z + z * t0 + e.z * f}, d = {p.x + x * t1 + e.x * f, p.y + y * t1 + e.y * f, p.z + z * t1 + e.z * f};
            quadA((V3){b.x - s.x, b.y - s.y, b.z - s.z}, (V3){b.x + s.x, b.y + s.y, b.z + s.z}, (V3){d.x + s.x, d.y + s.y, d.z + s.z}, (V3){d.x - s.x, d.y - s.y, d.z - s.z}, 0xFFF3D6, al); t = to; }
        run += len; }
}
int scene_round(Vert *out, int max, const Game *g, int sel, float outx, float turn, float t, Camera *cam) {
    O = out; MAXN = max; N = 0; D = NULL; far_is(1e6f); LIT = 1; MT = PLAIN; SLIDE = 0; sunlight(N_WEATHERS); float k = outx * outx * (3 - 2 * outx);
    static Shadow outline[2][N_ENGINES]; // seen from each end of the camera's move
    for (int v = 0; v < 2; v++) for (int i = 0; i < N_ENGINES; i++) if (!g->eng[i].owned && !outline[v][i].n) { E = v ? (V3){0, 4.9f, -10.8f} : (V3){0, 11.5f, -13.5f}; float a = (i - 3.5f) * .29f; Fr f = {{0, 0, 0}, sinf(a), cosf(a), 0}, m = {at(&f, 19.5f, 0, .08f), -f.fx, -f.fz, 0}; shadow_trace(&outline[v][i], &m, i); }
    N = 0;
    // The camera leans in when an engine is on the turntable.
    E = (V3){0, 11.5f - 6.6f * k, -13.5f + 2.7f * k}; cam->yaw = 0; cam->pitch = -.33f + .04f * k; cam->sky = 0; view_is(0);
    static Vert still[MAX_VERTS]; static uint8_t stillS[MAX_VERTS / 3]; static int stillN; static uint32_t stillKey; uint32_t key = hsh((uint32_t)(k * 65536) + 1) + sel * 77; // kept while the camera rests
    for (int i = 0; i < N_ENGINES; i++) { key = hsh(key ^ (g->eng[i].owned | g->eng[i].kit << 1 | (uint32_t)(g->care[i].clean * 100) << 8)); for (int j = 0; j < 3; j++) key = hsh(key + engine_paint(g, i, j)); }
    if (key == stillKey && stillN) { N = stillN; memcpy(O, still, N * sizeof *O); memcpy(SURF, stillS, N / 3); goto moving; }
    ON(GRAIN, 4, for (int i = -4; i < 4; i++) for (int j = -2; j < 5; j++) quad((V3){i * 8, -.06f, j * 8}, (V3){i * 8 + 8, -.06f, j * 8}, (V3){i * 8 + 8, -.06f, j * 8 + 8}, (V3){i * 8, -.06f, j * 8 + 8}, 0x8E8678));
    for (int i = 0; i < 32; i++) { float a = i * .19635f, b = a + .19635f; V3 up[4] = {{0, 1, 0}, {0, 1, 0}, {0, 1, 0}, {0, 1, 0}};
        ON(STONE, 1.6f, quad((V3){sinf(a) * 8.6f, .0f, cosf(a) * 8.6f}, (V3){sinf(b) * 8.6f, .0f, cosf(b) * 8.6f}, (V3){sinf(b) * 9.4f, .02f, cosf(b) * 9.4f}, (V3){sinf(a) * 9.4f, .02f, cosf(a) * 9.4f}, 0xB4AA96));
        ON(BALLAST, 3, quadN((V3){sinf(a) * 8.6f, -.03f, cosf(a) * 8.6f}, (V3){sinf(b) * 8.6f, -.03f, cosf(b) * 8.6f}, (V3){sinf(b) * .5f, -.03f, cosf(b) * .5f}, (V3){sinf(a) * .5f, -.03f, cosf(a) * .5f}, up, 0x5E5850)); }
    for (int i = 0; i < N_ENGINES; i++) {
        float a = (i - 3.5f) * .29f; Fr f = {{0, 0, 0}, sinf(a), cosf(a)}; bool own = g->eng[i].owned;
        for (int j = -1; j <= 1; j += 2) ON(GLOSS, 1, for (int q = 0; q < 4; q++) box(&f, 9 + q * 5.5f, 14.5f + q * 5.5f, j * .75f - .06f, j * .75f + .06f, 0, .08f, 0xB9BEC4));
        ON(WOOD, 2, box(&f, 13, 31, -1.5f, 1.5f, -.04f, .0f, 0x6A5C4C)); // stall floor
        float w = 31 * .29f / 2 + .15f; ON(BRICK, 2.2f, quad(at(&f, 31, -w, 0), at(&f, 31, w, 0), at(&f, 31, w, 8), at(&f, 31, -w, 8), i & 1 ? 0x94563F : 0x9C5E46)); // back wall and window
        quad(at(&f, 30.9f, -1.9f, 3.6f), at(&f, 30.9f, 1.9f, 3.6f), at(&f, 30.9f, 1.9f, 6.4f), at(&f, 30.9f, -1.9f, 6.4f), 0xF4FBFF); for (int j = -1; j <= 1; j++) box(&f, 30.7f, 30.85f, j * 1.2f - .07f, j * 1.2f + .07f, 3.5f, 6.5f, 0xF1E4C6); box(&f, 30.7f, 30.85f, -2, 2, 4.9f, 5.05f, 0xF1E4C6);
        ON(WOOD, 2.4f, quad(at(&f, 31, -w, 8), at(&f, 31, w, 8), at(&f, 21, w * .72f, 9.4f), at(&f, 21, -w * .72f, 9.4f), 0x8A8478)); // roof
        Fr s = {{0, 0, 0}, sinf(a + .145f), cosf(a + .145f)}; if (i < N_ENGINES - 1) { post(&s, 21, 0, 0, 9.4f, .2f, .16f, 0x3A5A60); post(&s, 21, 0, 0, .6f, .34f, .26f, 0x3A5A60); }
        if (i == sel && own) continue;
        Fr m = {at(&f, 19.5f, 0, .08f), -f.fx, -f.fz, 0};
        if (own) engine_model(&m, i, engine_paint(g, i, 0), engine_paint(g, i, 1), engine_paint(g, i, 2), 0, g->eng[i].kit, 1 - g->care[i].clean / 100);
        else shadow_engine(&m, i);
    }
    memcpy(still, O, N * sizeof *O); memcpy(stillS, SURF, N / 3); stillN = N; stillKey = key;
moving:;
    Fr tb = {{0, 0, 0}, sinf(turn), cosf(turn)}; shadow(&tb, -8.5f, 8.5f, -1.8f, 1.8f, .02f, 1, .8f); ON(WOOD, 2, box(&tb, -8.5f, 8.5f, -1.7f, 1.7f, -.02f, .12f, 0x7D6148)); for (int j = -1; j <= 1; j += 2) { ON(GLOSS, 1, for (int i = 0; i < 4; i++) box(&tb, -8.5f + i * 4.25f, -4.25f + i * 4.25f, j * .75f - .06f, j * .75f + .06f, .12f, .2f, 0xC9CED2)); barrel(&tb, -8.5f, 8.5f, j * 1.7f, .75f, .045f, 0, 6.28319f, 6, 1, 0xD09A34); for (int i = 0; i < 5; i++) post(&tb, -8.35f + i * 4.15f, j * 1.7f, .1f, .75f, .045f, .04f, 0xD09A34); }
    if (sel >= 0 && g->eng[sel].owned) { // rolling out of its stall, then turning for a good look
        float a = (sel - 3.5f) * .29f, r = 19.5f * (1 - k), h = STALL_FACING(sel); float y = k >= .999f ? turn : h; // the table waits in line until the whole engine is on it
        Fr m = {{sinf(a) * r, .12f, cosf(a) * r}, sinf(y), cosf(y), 0}; engine_model(&m, sel, engine_paint(g, sel, 0), engine_paint(g, sel, 1), engine_paint(g, sel, 2), -r / .7f, g->eng[sel].kit, 1 - g->care[sel].clean / 100);
        if (g->care[sel].clean > 95) for (int i = 0; i < 6; i++) { float q = fmodf(t * .7f + i * .37f, 1), z = .28f * sinf(q * 3.1416f); V3 p = at(&m, hf(i + (int)(t * .7f + i * .37f) * 7) * 6 - 3, -1.35f, 1.2f + hf(i * 3 + (int)(t * .7f + i * .37f)) * 1.6f); quad((V3){p.x - z, p.y, p.z - .3f}, (V3){p.x, p.y + z * .25f, p.z - .3f}, (V3){p.x + z, p.y, p.z - .3f}, (V3){p.x, p.y - z * .25f, p.z - .3f}, 0xFFFFFF); quad((V3){p.x, p.y - z, p.z - .3f}, (V3){p.x + z * .25f, p.y, p.z - .3f}, (V3){p.x, p.y + z, p.z - .3f}, (V3){p.x - z * .25f, p.y, p.z - .3f}, 0xFFFFFF); }
    }
    int al = (fabsf(k - .5f) * 2 - .7f) / .3f * 255; // the line only fits from either end, so it fades while the camera moves
    if (al > 0) for (int i = 0; i < N_ENGINES; i++) if (!g->eng[i].owned) shadow_draw(&outline[k > .5f][i], al);
    return N;
}
// A round cover over a driving wheel, standing on the running plate at height h.
static void splasher(const Fr *f, float c, float l0, float l1, float h, float R, uint32_t body, uint32_t trim) {
    for (int i = 0; i < 8; i++) {
        float a = i * .3927f, b = a + .3927f, x0 = c + cosf(a) * R, x1 = c + cosf(b) * R, y0 = h + sinf(a) * R, y1 = h + sinf(b) * R, q = .86f;
        { V3 na = dirn(f, cosf(a), 0, sinf(a)), nb = dirn(f, cosf(b), 0, sinf(b)); quadN(at(f, x0, l0, y0), at(f, x1, l0, y1), at(f, x1, l1, y1), at(f, x0, l1, y0), (V3[4]){na, nb, nb, na}, body); }
        for (int k = 0; k < 2; k++) { float l = k ? l1 : l0, o = l + (l > 0 ? .01f : -.01f); tri(at(f, c, l, h), at(f, x0, l, y0), at(f, x1, l, y1), body); quad(at(f, c + (x0 - c) * q, o, h + (y0 - h) * q), at(f, x0, o, y0), at(f, x1, o, y1), at(f, c + (x1 - c) * q, o, h + (y1 - h) * q), trim); }
    }
}
// ---- the cabs, one for each engine, seen from the footplate
typedef struct { uint32_t wall, desk, metal, ceiling; uint8_t wallmat, deskmat; float low, high; /* window corners: 2 is round, 6 nearly square */ float hw, hh; float pillar, sheet; /* post width, height of the side sheet */ float roof, rise; /* how far back the roof reaches (0: none), and its curve */ uint8_t extra; } CabDef;
enum { X_PIPES = 1, X_BOARDS = 2, X_BLIND = 4, X_FLOWERS = 8, X_CORD = 16 };
static const CabDef CABS[N_ENGINES] = {
    {0xD9CBA6, 0x6A4630, 0xC9A04A, 0xE6DEC8, METAL, WOOD, 5, 5, .50f, .40f, .24f, 2.42f, 1.9f, .34f, X_CORD | X_BLIND},       // Juniper: neat, cream, everything in its place
    {0x3F5A46, 0x3A3230, 0xB88A3C, 0x4A5A4C, METAL, METAL, 2, 2, .45f, .42f, .14f, 2.30f, 1.2f, .26f, X_PIPES},               // Bramwell: round spectacles in green steel
    {0xC4523C, 0x7A5234, 0xD8B45C, 0, METAL, WOOD, 2, 2, .36f, .34f, 0, 2.05f, 0, .22f, X_FLOWERS},                          // Pocket: only a weatherboard, and the sky for a roof
    {0x8A5E3C, 0x74482C, 0xC98A4A, 0xB08A60, WOOD, WOOD, 2, 2, .40f, .40f, .07f, 2.15f, .7f, .16f, X_BOARDS},                // Old Hester: varnished planks and copper
    {0x2F6E72, 0x5A3020, 0xD2A648, 0xE8E0CC, METAL, WOOD, 7, 2, .47f, .42f, .16f, 2.36f, 1.5f, .42f, X_CORD},                 // Corrie: arched windows and mahogany
    {0xB9A98A, 0x3E3A36, 0xB9803C, 0xD8D0BC, METAL, METAL, 9, 9, .50f, .38f, .34f, 2.46f, 2.0f, .20f, X_PIPES | X_BLIND},     // Tamsin: snug and square, built for hills
    {0x5A6066, 0x2E3032, 0x9AA0A4, 0x6E747A, METAL, METAL, 6, 6, .53f, .40f, .30f, 2.44f, 2.0f, .30f, X_PIPES | X_CORD},      // Magnus: grey plate and pipes, all of it big
    {0xE9DDBE, 0x7A4A28, 0xE0B850, 0xF2ECDA, GLOSS, GLOSS, 4, 3, .54f, .42f, .20f, 2.40f, 1.9f, .48f, X_CORD | X_BLIND | X_FLOWERS}, // Celandine: ivory, gold and polished teak
};
float cab_spot[N_SPOTS][2]; static float SPOT_YAW, SPOT_PITCH;
static void spot(int i, V3 p) { // where a point in the cab lands on the screen, for the lettering
    float x = p.x - E.x, y = p.y - E.y, z = p.z - E.z, c = cosf(SPOT_YAW), s = sinf(SPOT_YAW), cp = cosf(SPOT_PITCH), sp = sinf(SPOT_PITCH), Z = cp * s * x + sp * y + cp * c * z; if (Z < .1f) Z = .1f;
    cab_spot[i][0] = 200 + 200 * (c * x - s * z) / Z / .88618f; cab_spot[i][1] = 120 - 120 * (-sp * s * x + cp * y - sp * c * z) / Z / .53171f;
}
static void hoop(const Fr *f, float x, float l, float h, const float (*v)[2], int n, float w, uint32_t c) { // a rounded metal rim standing off a sheet, round the outline v
    ON(GLOSS, 1, for (int i = 0; i < n; i++) { const float *a = v[i], *b = v[(i + 1) % n]; float la = 1 / hypotf(a[0], a[1]), lb = 1 / hypotf(b[0], b[1]), ax = a[0] * la, ay = a[1] * la, bx = b[0] * lb, by = b[1] * lb;
        for (int j = 0; j < 2; j++) { float r0 = j * w / 2, r1 = r0 + w / 2, o0 = j ? w * .6f : 0, o1 = j ? 0 : w * .6f, t0 = j ? 0 : -1, t1 = j ? 1 : 0; V3 nr[4]; const float q[4][3] = {{ax, ay, t0}, {bx, by, t0}, {bx, by, t1}, {ax, ay, t1}}; for (int k = 0; k < 4; k++) nr[k] = unit(dirn(f, q[k][2] ? -.35f : -1, q[k][0] * q[k][2], q[k][1] * q[k][2]));
            quadN(at(f, x - o0, l + a[0] + ax * r0, h + a[1] + ay * r0), at(f, x - o0, l + b[0] + bx * r0, h + b[1] + by * r0), at(f, x - o1, l + b[0] + bx * r1, h + b[1] + by * r1), at(f, x - o1, l + a[0] + ax * r1, h + a[1] + ay * r1), nr, c); } });
}
static void dial(const Fr *f, float x, float l, float h, float r, float v, float red, uint32_t metal) {
    float ring[20][2]; for (int i = 0; i < 20; i++) { ring[i][0] = cosf(i * .314159f) * r; ring[i][1] = sinf(i * .314159f) * r; } hoop(f, x, l, h, (const float (*)[2])ring, 20, r * .2f, metal);
    EVEN = true; for (int i = 0; i < 20; i++) { const float *a = ring[i], *b = ring[(i + 1) % 20]; tri(at(f, x - .002f, l, h), at(f, x - .002f, l + a[0], h + a[1]), at(f, x - .002f, l + b[0], h + b[1]), 0xF6ECD2); }
    #define ANG(q) (3.92699f - (q) * 4.71239f)
    #define MARK(a, r0, r1, w, d, c) do { float ca = cosf(a), sa = sinf(a), p = (w) * r; quad(at(f, x - d, l + ca * r * (r0) - sa * p, h + sa * r * (r0) + ca * p), at(f, x - d, l + ca * r * (r0) + sa * p, h + sa * r * (r0) - ca * p), at(f, x - d, l + ca * r * (r1) + sa * p, h + sa * r * (r1) - ca * p), at(f, x - d, l + ca * r * (r1) - sa * p, h + sa * r * (r1) + ca * p), c); } while (0)
    for (int i = 0; i <= 8; i++) MARK(ANG(i / 8.f), i & 1 ? .82f : .74f, .94f, i & 1 ? .018f : .03f, .004f, i / 8.f >= red - .001f ? 0xD8412F : 0x17323B);
    if (v < 0) v = 0; if (v > 1) v = 1; MARK(ANG(v), -.2f, .74f, .034f, .012f, 0xC8321F); disc(f, x - .014f, l, h, r * .13f, 0x17323B); EVEN = false;
}
static void sheet(const Fr *f, float x, const float q[4][2], int mat, uint32_t c) { // part of an upright wall whose picture carries on from piece to piece
    V3 n = dirn(f, -1, 0, 0), p[4]; for (int i = 0; i < 4; i++) p[i] = at(f, x, q[i][0], q[i][1]);
    if (mat == GLOSS) { ON(GLOSS, 1, quadN(p[0], p[1], p[2], p[3], (V3[4]){n, n, n, n}, c)); return; }
    if (N + 6 > MAXN) return;
    uint32_t col = lit(c, n); static const uint8_t I[6] = {0, 1, 2, 0, 2, 3}; MT = mat; for (int i = 0; i < 6; i++) put(p[I[i]], col, 255, q[I[i]][0] * .8f, -q[I[i]][1] * .8f); MT = PLAIN;
}
// The cab clock. We are due when the minute hand reaches twelve; the slice is the time in hand, green, or red once we are late.
#define CLOCK_RATE 2 // clock minutes to a minute of driving, so the hand is seen to move
static void clock_face(const Fr *f, float x, float l, float h, float r, const Drive *d, const CabDef *c) {
    float left = (d->par - d->time) / 60 * CLOCK_RATE; if (left > 59) left = 59; if (left < -59) left = -59;
    float hour = 8 + d->q.seed % 4 - left / 60, tick = floorf(d->time) * .104720f; const float TAU = 6.28319f, UP = 1.57080f;
    ON(GLOSS, 1, for (int k = -1; k <= 1; k += 2) { ball(f, x - .03f, l + k * r * .62f, h + r * 1.17f, .03f, .034f, .026f, c->metal); box(f, x - .045f, x, l + k * r * .72f - .014f, l + k * r * .72f + .014f, h - r * 1.32f, h - r * .85f, c->metal); } box(f, x - .035f, x - .025f, l - .006f, l + .006f, h + r, h + r * 1.42f, c->metal)); // two bells, a striker and feet
    float ring[20][2]; for (int i = 0; i < 20; i++) { ring[i][0] = cosf(i * .314159f) * r; ring[i][1] = sinf(i * .314159f) * r; } hoop(f, x - .02f, l, h, (const float (*)[2])ring, 20, r * .2f, c->metal);
    float X0 = x - .022f; EVEN = true; for (int i = 0; i < 20; i++) { const float *a = ring[i], *b = ring[(i + 1) % 20]; tri(at(f, X0, l, h), at(f, X0, l + a[0], h + a[1]), at(f, X0, l + b[0], h + b[1]), 0xF6ECD2); }
    int n = 1 + (int)(fabsf(left) / 5); float step = left / 60 * TAU / n; uint32_t col = left < 0 ? 0xE0604C : left < CLOCK_RATE ? 0xF0B040 : 0x86C07A;
    for (int i = 0; i < n; i++) { float a = UP + step * i, b = a + step; tri(at(f, X0 - .003f, l, h), at(f, X0 - .003f, l + cosf(a) * r * .8f, h + sinf(a) * r * .8f), at(f, X0 - .003f, l + cosf(b) * r * .8f, h + sinf(b) * r * .8f), col); }
    #define HAND(a, r0, r1, w, d, c) MARK(a, r0, r1, w, (.022f + d), c)
    for (int i = 0; i < 12; i++) HAND(UP - i * TAU / 12, i % 3 ? .82f : .7f, .94f, i ? i % 3 ? .02f : .035f : .06f, .006f, i ? 0x17323B : 0xD8412F);
    HAND(UP - hour * TAU / 12, -.12f, .48f, .06f, .009f, 0x17323B); HAND(UP + left / 60 * TAU, -.16f, .8f, .042f, .012f, 0x17323B); HAND(UP - tick, -.22f, .84f, .016f, .015f, 0xC8321F);
    disc(f, X0 - .017f, l, h, r * .1f, c->metal); EVEN = false;
}
static void cab_view(const Fr *f, const Drive *d, float t) {
    const CabDef *c = &CABS[d->engine]; const float X = .3f, W = 1.28f, H = 3.42f, base = 2.3f, wh = 2.97f; uint32_t body = d->paint[0], trim = d->paint[1]; float full = LIT;
    // Soft light inside, coming over our shoulder, as bright as the day outside.
    V3 sun = SUN; float keep[3][3], day = (SUNC[1] + SKYC[1]) * .62f; memcpy(keep[0], SUNC, sizeof SUNC); memcpy(keep[1], SKYC, sizeof SKYC); memcpy(keep[2], GNDC, sizeof GNDC);
    SUN = unit(dirn(f, -.72f, -.35f, .55f)); for (int i = 0; i < 3; i++) { float tint = (keep[0][i] + keep[1][i]) / (keep[0][1] + keep[1][1]); SUNC[i] = day * .62f * tint; SKYC[i] = day * .5f * tint; GNDC[i] = day * .34f * tint; }
    // The front sheet, with a window each side of the boiler.
    for (int k = -1; k <= 1; k += 2) {
        float mid = k * .64f, v[24][2], o[24][2];
        for (int i = 0; i < 24; i++) { int side = i / 6; float q = (i % 6) / 3.f - 1, x = side == 0 ? 1 : side == 1 ? -q : side == 2 ? -1 : q, y = side == 0 ? q : side == 1 ? 1 : side == 2 ? -q : -1, p = y > 0 ? c->high : c->low, m = powf(powf(fabsf(x), p) + powf(fabsf(y), p), -1 / p);
            v[i][0] = x * m * c->hw; v[i][1] = y * m * c->hh; o[i][0] = mid + x * .64f; o[i][1] = y > 0 ? wh + y * (H - wh) : wh + y * (wh - base); }
        for (int i = 0; i < 24; i++) { int j = (i + 1) % 24; sheet(f, X, (const float[4][2]){{o[i][0], o[i][1]}, {o[j][0], o[j][1]}, {mid + v[j][0], wh + v[j][1]}, {mid + v[i][0], wh + v[i][1]}}, c->wallmat, c->wall); }
        hoop(f, X - .004f, mid, wh, (const float (*)[2])v, 24, .045f, c->metal);
        if (c->extra & X_BLIND) ON(GRAIN, 1, barrel(f, X - .05f, X - .02f, mid, H - .03f, .03f, 0, 6.28f, 6, 1, 0x8A7448); box(f, X - .04f, X - .02f, mid - c->hw * .8f, mid + c->hw * .8f, wh + c->hh - .02f, H - .04f, shade(body, .8f)));
        // Side sheet, posts and grab rail. The gap between the posts is where we lean out.
        float a = k * W, b = k * (W + .035f); ON(GLOSS, 1, for (int i = 0; i < 2; i++) box(f, -1.65f + i * .98f, -.67f + i * .98f, a, b, 1.12f, c->sheet, body)); box(f, -1.65f, X, k * (W - .02f), k * (W + .055f), c->sheet, c->sheet + .035f, c->metal);
        for (int j = 0; j < 2; j++) ON(GLOSS, 1, box(f, -1.5f, X - .1f, k * (W + .03f), k * (W + .042f), j ? c->sheet - .12f : 1.28f, j ? c->sheet - .09f : 1.31f, trim));
        if (c->pillar > 0) { ON(GLOSS, 1, box(f, X - c->pillar, X + .02f, a, b, c->sheet, H, body)); if (c->roof > 1.4f) ON(GLOSS, 1, box(f, -1.65f, -1.65f + c->pillar, a, b, c->sheet, H, body)); else if (c->roof > .8f) post(f, -.95f, k * W, c->sheet, H, .03f, .03f, c->metal); }
        ON(GLOSS, 1, post(f, X - .06f, k * (W + .1f), 1.5f, 3.15f, .02f, .02f, c->metal); post(f, -1.6f, k * (W + .1f), 1.5f, c->roof > 1.4f ? 3.15f : 2.7f, .02f, .02f, c->metal)); for (int j = 0; j < 2; j++) box(f, X - .075f, X - .045f, b, k * (W + .11f), j ? 3.05f : 1.6f, j ? 3.08f : 1.63f, c->metal);
    }
    // Above the windows: the curve of the roof, or just the top of the weatherboard.
    float hw = W + (c->roof > 0 ? .14f : 0), R = (hw * hw + c->rise * c->rise) / (2 * c->rise), hc = H + c->rise - R;
    for (int i = 0; i < 10; i++) {
        float l0 = -hw + hw * .2f * i, l1 = l0 + hw * .2f, h0 = hc + sqrtf(R * R - l0 * l0), h1 = hc + sqrtf(R * R - l1 * l1);
        sheet(f, X, (const float[4][2]){{l0, H}, {l1, H}, {l1, h1}, {l0, h0}}, c->wallmat, c->wall);
        if (c->roof > 0) { ON(c->wallmat == WOOD ? WOOD : PLAIN, .8f, quad(at(f, X + .22f, l0, h0), at(f, X + .22f, l1, h1), at(f, X - c->roof, l1, h1), at(f, X - c->roof, l0, h0), c->ceiling)); for (int j = 0; j < 2; j++) { float x = j ? X - c->roof : X + .22f; quad(at(f, x, l0, h0), at(f, x, l1, h1), at(f, x, l1, h1 + .05f), at(f, x, l0, h0 + .05f), 0x35383A); } }
        else ON(GLOSS, 1, quad(at(f, X - .02f, l0, h0 - .025f), at(f, X - .02f, l1, h1 - .025f), at(f, X - .02f, l1, h1 + .02f), at(f, X - .02f, l0, h0 + .02f), c->metal));
    }
    if (c->roof > 0) for (int k = -1; k <= 1; k += 2) box(f, X - c->roof, X + .22f, k * hw, k * (hw + .03f), H - .03f, H + .05f, 0x35383A);
    // The back of the boiler, then the desk with its dials.
    ON(METAL, .9f, barrel(f, .15f, X, 0, 1.95f, .69f, .5f, 2.64f, 14, 1, 0x4A4642)); for (int i = 0; i < 14; i++) { float a = .5f + i * .15286f, b = a + .15286f; tri(at(f, .15f, 0, 1.95f), at(f, .15f, cosf(a) * .69f, 1.95f + sinf(a) * .69f), at(f, .15f, cosf(b) * .69f, 1.95f + sinf(b) * .69f), 0x54504B); }
    const float D0 = .06f, top = 2.525f; ON(c->deskmat, .9f, box(f, D0, X, -W, W, 1.6f, top, c->desk)); ON(GLOSS, 1, box(f, D0 - .02f, D0 + .03f, -W, W, top, top + .025f, c->metal));
    float px = D0 - .004f, mph = fabsf(d->v) * MPH; static const float L[N_SPOTS] = {-.35f, -.79f, .09f, .53f}; const float hy = 2.325f;
    dial(f, px, L[SPOT_SPEED], hy, .165f, mph / 80, d->limit / 80.f, c->metal); dial(f, px, L[SPOT_STEAM], hy, .148f, d->pressure / P_MAX, P_HIGH / P_MAX, c->metal); dial(f, px, L[SPOT_WATER], hy, .148f, d->water, 2, c->metal);
    // The fire shows through a little round door: brighter when it burns well.
    float glow = (d->fire > 1 ? 1 : d->fire) * (1 - .65f * d->choke), flick = .9f + .1f * sinf(t * 11) * sinf(t * 7.3f); float ring[20][2]; for (int i = 0; i < 20; i++) { ring[i][0] = cosf(i * .314159f) * .085f; ring[i][1] = sinf(i * .314159f) * .085f; } float fl = L[SPOT_FIRE], fh = hy + .04f;
    hoop(f, px, fl, fh, (const float (*)[2])ring, 20, .03f, 0x5A5450); EVEN = true; uint32_t hot = mix(0x2A1410, 0xFFB040, glow * flick), edge = mix(0x1A0E0C, 0xE0501C, glow); for (int i = 0; i < 20; i++) { const float *a = ring[i], *b = ring[(i + 1) % 20]; if (N + 3 > MAXN) break; put(at(f, px - .002f, fl, fh - .02f), hot, 255, 0, 0); put(at(f, px - .002f, fl + a[0], fh + a[1]), edge, 255, 0, 0); put(at(f, px - .002f, fl + b[0], fh + b[1]), edge, 255, 0, 0); } EVEN = false;
    clock_face(f, px, -1.105f, hy + .05f, .122f, d, c);
    { // the regulator, which follows the slider
        float a = 1.9f - d->regulator * .6f, l = .33f, h = 2.2f, ca = cosf(a), sa = sinf(a), w = .013f, n = .17f; float x = px - .05f; ON(GLOSS, 1, quad(at(f, x, l - sa * w, h + ca * w), at(f, x, l + sa * w, h - ca * w), at(f, x, l + ca * n + sa * w, h + sa * n - ca * w), at(f, x, l + ca * n - sa * w, h + sa * n + ca * w), 0xC9CED2)); disc(f, x - .006f, l, h, .03f, c->metal); disc(f, x - .008f, l + ca * n, h + sa * n, .024f, 0xD0301F);
    }
    if (c->extra & X_PIPES) ON(GLOSS, 1, for (int k = -1; k <= 1; k += 2) { post(f, X - .05f, k * .05f, top, H, .018f, .018f, 0xB87848); post(f, X - .05f, k * .05f, 2.86f, 2.93f, .032f, .032f, c->metal); } disc(f, X - .09f, 0, 3.12f, .05f, 0xB03A2E); disc(f, X - .092f, 0, 3.12f, .018f, c->metal));
    if (c->extra & X_BOARDS) for (int i = -1; i <= 1; i++) box(f, X - .03f, X, i * 1.22f - .035f, i * 1.22f + .035f, top, H, shade(c->wall, .75f));
    if (c->extra & X_CORD) { float pull = d->whistle ? .09f : 0, l = -1.0f, sw = .012f * sinf(t * 2.3f); box(f, X - .16f, X - .155f, l + sw - .004f, l + sw + .004f, 3.2f - pull, H + .12f, 0xD8CDB0); ball(f, X - .157f, l + sw, 3.18f - pull, .018f, .018f, .03f, 0xB03A2E); }
    if (c->extra & X_FLOWERS) { float l = 1.12f, h = top + .025f; post(f, X - .12f, l, h, h + .09f, .035f, .045f, 0x3A6CA0); for (int i = 0; i < 4; i++) { float a = i * 1.7f; ball(f, X - .12f + cosf(a) * .03f, l + sinf(a) * .045f, h + .15f + (i & 1) * .03f, .024f, .024f, .02f, i & 1 ? 0xF2C230 : 0xF4F0E6); box(f, X - .122f, X - .118f, l + sinf(a) * .03f - .003f, l + sinf(a) * .03f + .003f, h + .08f, h + .15f, 0x4A8A48); } }
    for (int i = 0; i < N_SPOTS; i++) spot(i, at(f, px, L[i], hy));
    LIT = full; SUN = sun; memcpy(SUNC, keep[0], sizeof SUNC); memcpy(SKYC, keep[1], sizeof SKYC); memcpy(GNDC, keep[2], sizeof GNDC);
}
// A well kept engine burns cleanly, almost white. A neglected one smokes thick and dark, and any engine does just after coal goes on.
static uint32_t smoke_tint(bool dusk, float soot, float rough) { return mix(dusk ? 0xDCC4B4 : 0xD2D6D9, 0x37383B, fminf(1, rough * .9f + soot * .55f)); }
// Smoke left hanging in the air behind the chimney at `from`, drifting back over the train. A light breeze moves it even at rest.
static void smoke_trail(const Drive *d, float from, float top, float t, float hot, float soot, float rough, float cy, float sy) {
    float wind = 2.6f, going = fabsf(d->v), gap = going > 6 ? 2.6f : 1.7f, air = d->wheel + wind * t, off = fmodf(air, gap); if (off < 0) off += gap; float work = d->regulator * (d->reverser ? 1 : 0);
    bool dusk = d->q.weather == W_SUNSET; int n = 26; float reach = n * gap; long id0 = (long)floorf(air / gap);
    for (int i = n - 1; i >= 0; i--) { // farthest first
        float back = off + i * gap, u = back / reach, s = from - back; int id = (int)((id0 - i) % 97); if (drive_in_tunnel(d, s) || drive_in_tunnel(d, from)) continue;
        float cough = 1 - .5f * rough * (.5f + .5f * sinf(id * 1.1f)), w = (.3f + 2.3f * sqrtf(u)) * (.85f + .5f * rough) * cough, rise = (going > 6 ? 2.6f : 4.2f) * sqrtf(u) + u * 2; bool steam = work > .05f && id & 1 && (rough < .35f || id & 2); uint32_t c = steam ? dusk ? 0xFFE2C8 : 0xF2F4F6 : smoke_tint(dusk, soot, rough);
        int al = (int)(hot * fminf(250, 150 + 60 * soot + 95 * rough) * powf(1 - u, 1.3f) * fminf(1, back * .8f + .3f)); if (al < 4) continue;
        Fr f = frame(s); puff(at(&f, 0, sinf(id * 2.3f) * u * 1.5f, top + rise + .3f * sinf(id * 1.7f) * u), cy, sy, w, w, id * 1.7f + u * 2, c, al);
    }
}
static float SHOW; static V3 SHOWEYE; // when set, we stand beside the line this far ahead of the train and watch it come
int scene_title(Vert *out, int max, const Drive *d, float ahead, float side, float high, float t, Camera *cam) { SHOW = ahead; SHOWEYE = (V3){side, high, 0}; int n = scene_build(out, max, d, 0, 1, 0, t, cam); SHOW = 0; return n; }
int scene_build(Vert *out, int max, const Drive *d, float look, float back, float pan, float t, Camera *cam) {
    O = out; MAXN = max; N = 0; D = d; MT = PLAIN; TS = 1; LIT = 1; SLIDE = fmodf(d->s / 60, 1); sunlight(d->q.weather % N_WEATHERS); const Pal *P = &PALS[d->q.weather % N_WEATHERS]; FOG = P->haze;
    SEA = d->shunt ? 0 : LINES[d->q.line].coast * (d->q.to > d->q.from ? 1 : -1);
    if (d->q.weather == W_CLEAR) far_is(430); else far_is(d->q.weather == W_SUNSET ? 380 : d->q.weather == W_LEAVES ? 400 : d->q.weather == W_FOG ? (d->kit == KIT_LAMP ? 150 : 62) : 280);
    float front = d->s, cab = SHOW ? front + SHOW : front - 8.2f, alook = fabsf(look); int road = d->shunt ? drive_siding(d) : -1;
    float lat0 = road >= 0 ? siding_off(road, cab - YARD0) : 0, latF = road >= 0 ? siding_off(road, front - YARD0) : 0;
    Fr ef = frame(cab); ef.o = at(&ef, 0, lat0, 0);
    float yawE = atan2f(ef.fx, ef.fz) + (latF - lat0) / 8.2f; ef.fx = sinf(yawE); ef.fz = cosf(yawE);
    float sway = sinf(d->wheel * .5f) * .012f * (fabsf(d->v) > 1 ? 1 : 0);
    bool rear = back > .5f; float dir = rear ? -1 : 1;
    float el = -.5f + look * 2.05f + .5f * alook, eh = 3.05f + sway; // leaning out, our head is just past the side of the cab
    V3 eye = at(&ef, -1.15f + alook * .45f - back * .05f, el, eh); E = eye;
    cam->yaw = yawE + pan + (look < 0 ? -1 : 1) * 3.14159f * back - look * .05f * (1 - back) + .13f * (1 - alook); // the dials sit in the middle of the view
    cam->pitch = -.17f - alook * .06f * (1 - back) + sway * .3f;
    bool lift = d->rescue && d->stage == R_LIFT;
    if (lift) { // stand up on the crane, looking along the line
        const Stray *v = &d->stray[d->cur]; float side = d->stray[0].lat + d->stray[1].lat > 0 ? 1 : -1; Fr c = frame(d->s + CRANE_LEN); E = eye = at(&c, -2.5f, -side * 3.2f, 6.6f);
        V3 aim = at(&c, v->s + WAGON_LEN / 2 - d->s - CRANE_LEN, side * 1.3f, 1.8f); cam->yaw = atan2f(aim.x - E.x, aim.z - E.z) + pan; cam->pitch = -.3f; rear = false; dir = 1; back = 0; alook = 0;
    }
    if (SHOW) { Fr c = frame(front - 3); E = eye = at(&ef, 0, SHOWEYE.x, SHOWEYE.y); V3 aim = at(&c, 0, -SHOWEYE.x * .12f, 3.6f); cam->yaw = atan2f(aim.x - E.x, aim.z - E.z); cam->pitch = atan2f(aim.y - E.y, sqrtf((aim.x - E.x) * (aim.x - E.x) + (aim.z - E.z) * (aim.z - E.z))); }
    SPOT_YAW = cam->yaw; SPOT_PITCH = cam->pitch; view_is(cam->yaw);

    // Sky dome, drawn first and never fogged: pale at the horizon, deep overhead.
    static const float SKY[6][2] = {{-14, 0}, {26, .05f}, {75, .3f}, {150, .58f}, {260, .85f}, {420, 1}}; uint32_t sc[6]; for (int i = 0; i < 6; i++) sc[i] = mix(P->haze, P->sky, SKY[i][1]);
    for (int i = 0; i < 20; i++) {
        float a = i * .31416f, b = a + .31416f; if (cosf(a + .157f - cam->yaw) < .1f) continue;
        for (int j = 0; j < 5 && N + 6 <= MAXN; j++) {
            float x0 = E.x + sinf(a) * 520, z0 = E.z + cosf(a) * 520, x1 = E.x + sinf(b) * 520, z1 = E.z + cosf(b) * 520, y0 = E.y + SKY[j][0], y1 = E.y + SKY[j + 1][0];
            V3 p = {x0, y0, z0}, q = {x1, y0, z1}, r = {x1, y1, z1}, u = {x0, y1, z0}; put(p, sc[j], 255, 0, 0); put(q, sc[j], 255, 0, 0); put(r, sc[j + 1], 255, 0, 0); put(p, sc[j], 255, 0, 0); put(r, sc[j + 1], 255, 0, 0); put(u, sc[j + 1], 255, 0, 0); }
    }
    float cy = cosf(cam->yaw), sy = sinf(cam->yaw); bool clear_ = d->q.weather < W_RAIN || d->q.weather == W_LEAVES;
    if (clear_) { float k = 460 / sqrtf(SUN.x * SUN.x + SUN.z * SUN.z), h = SUN.y * k; if (h > 320) h = 320; V3 p = {E.x + SUN.x * k, E.y + h, E.z + SUN.z * k}; float a = atan2f(SUN.x, SUN.z); if (cosf(a - cam->yaw) > 0) for (int i = 0; i < 3; i++) { float w = i == 0 ? 130 : i == 1 ? 62 : 24; puff(p, cosf(a), sinf(a), w, w, 0, d->q.weather == W_SUNSET ? 0xFFE0A8 : 0xFFF8E0, i == 0 ? 70 : i == 1 ? 120 : 255); } }
    // Clouds: heaps of soft puffs, or a grey lid when it rains.
    for (int i = 0; i < 9; i++) {
        float a = i * .7f + .4f + t * .002f + hf(i + 40) * .3f; if (cosf(a - cam->yaw) < .3f || d->q.weather == W_FOG) continue;
        uint32_t cc = d->q.weather == W_SUNSET ? 0xFFD0A8 : clear_ ? 0xFFFFFF : mix(P->haze, P->sky, .75f); float high = 70 + hf(i * 3) * 130, big = .7f + hf(i * 5) * .8f;
        for (int k = 0; k < 6; k++) { float b = a + (k - 2.5f) * .05f * big, w = (20 + 16 * sinf((k + .7f) * .5f)) * big * (clear_ ? 1 : 2), h = w * (clear_ ? .5f : .4f); puff((V3){E.x + sinf(b) * 480, E.y + high + (k & 1) * 6 * big, E.z + cosf(b) * 480}, cosf(b), sinf(b), w, h, 0, cc, clear_ ? 225 : 150); }
    }
    // Two rows of distant hills, paler with distance and at their feet.
    for (int r = 0; r < 2; r++) {
        uint32_t top = mix(P->far_, P->haze, r ? .42f : .68f), foot = mix(P->far_, P->haze, r ? .72f : .88f); float R = r ? 480 : 505; V3 lp = {0}; float lh = 0;
        for (int i = 0; i <= 60; i++) {
            float a = i * .10472f, x = i % 60 * .10472f, h = (r ? 13 : 30) + (r ? 9 : 15) * sinf(x * (r ? 4 : 3) + r) + (r ? 6 : 9) * sinf(x * (r ? 9 : 7) + 2) + 3 * sinf(x * 19 + r * 2) + 1.6f * sinf(x * 31); V3 p = {E.x + sinf(a) * R, E.y - 14, E.z + cosf(a) * R};
            if (i && cosf(a - .05f - cam->yaw) > .2f && N + 6 <= MAXN) { V3 q = lp, u = p; q.y += 14 + lh; u.y += 14 + h; int was = MT; MT = PLAIN; float u0 = i * .5f - .5f, u1 = i * .5f; put(lp, foot, 255, u0, 1); put(p, foot, 255, u1, 1); put(u, top, 255, u1, 0); put(lp, foot, 255, u0, 1); put(u, top, 255, u1, 0); put(q, top, 255, u0, 0); MT = was; }
            lp = p; lh = h;
        }
    }
    cam->sky = N;
    // Ground strips, coarser with distance.
    static const float LAT[11] = {-130, -62, -30, -13, -4.4f, -2.3f, 2.3f, 4.4f, 13, 30, 62};
    static const float LATR = 130; bool snow_ = d->q.weather == W_SNOW;
    float s = floorf((cab - 14 * dir) / 5) * 5; V3 prev[12], pe[2], pn[12]; float pt[12]; bool have = false, ptun = false; float ps = 0;
    while ((s - cab) * dir < FAR_) {
        static struct { float s, ps; V3 row[12], nn[12]; float tn[12]; } kept[128]; static uint32_t where; // rows of ground, remembered while we stay on this route
        uint32_t here = hsh(d->q.seed * 31u + d->q.line * 7 + d->q.from * 1009 + d->q.to * 101 + d->q.type * 53 + d->ns * 7919u + d->nf); if (here != where) { where = here; for (int i = 0; i < 128; i++) kept[i].s = 1e9f; }
        Fr f = frame(s); V3 row[12], nn[12]; float tn[12], hh[13]; int slot = (int)floorf(s / 5) & 127, know = kept[slot].s == s && kept[slot].ps == (have ? ps : 1e9f);
        if (know) { memcpy(row, kept[slot].row, sizeof row); memcpy(nn, kept[slot].nn, sizeof nn); memcpy(tn, kept[slot].tn, sizeof tn); } else {
        for (int i = 0; i < 12; i++) { float l = i < 11 ? LAT[i] : LATR; hh[i] = fabsf(l) < 3 ? -.12f : ground(s, l); row[i] = at(&f, 0, l, hh[i]); tn[i] = 1 + .07f * sinf(s * .11f + l * .3f) + .08f * sinf(s * .037f - l * .17f); }
        for (int i = 0; i < 12; i++) { int a = i ? i - 1 : 0, b = i < 11 ? i + 1 : 11; float sl = (hh[b] - hh[a]) / ((b < 11 ? LAT[b] : LATR) - LAT[a]), al = have ? (row[i].y - prev[i].y) / (s - ps) : 0; if (sl > .8f) sl = .8f; if (sl < -.8f) sl = -.8f; if (al > .5f) al = .5f; if (al < -.5f) al = -.5f; nn[i] = unit((V3){-f.fx * al - f.fz * sl, 1, -f.fz * al + f.fx * sl}); }
        kept[slot].s = s; kept[slot].ps = have ? ps : 1e9f; memcpy(kept[slot].row, row, sizeof row); memcpy(kept[slot].nn, nn, sizeof nn); memcpy(kept[slot].tn, tn, sizeof tn); }
        // In a tunnel the hillside starts high above the track, which runs on level beneath.
        bool tun = drive_in_tunnel(d, s); V3 ed[2] = {row[4], row[7]}; if (tun) { ed[0].y = ed[1].y = f.o.y + 7.2f; }
        float ms = (s + ps) / 2, hill = within(FT_TUNNEL, ms, 45), dip = valley(ms), glow = light(ms, cab), dipA = dip > .02f ? valley(ps) * .8f : 0, dipB = dip > .02f ? valley(s) * .8f : 0;
        if (have && tun && ptun) { MT = snow_ ? GRAIN : GRASS; TS = 4.5f; V3 a = pe[0], b = ed[0]; a.x = (pe[0].x + pe[1].x) / 2; a.z = (pe[0].z + pe[1].z) / 2; a.y += .5f; b.x = (ed[0].x + ed[1].x) / 2; b.z = (ed[0].z + ed[1].z) / 2; b.y += .5f; quad(pe[0], a, b, ed[0], P->grass); quad(a, pe[1], ed[1], b, P->grass); MT = PLAIN; TS = 1; }
        if (have) for (int i = 0; i < 11; i++) {
            float ml = (i < 10 ? LAT[i] + LAT[i + 1] : LAT[10] + LATR) / 2; uint32_t c = fabsf(ml) > 40 ? P->grass2 : P->grass;
            bool bank = false; if (i == 5) c = P->ballast; else if (i == 4 || i == 6) c = mix(P->ballast, P->grass, .7f);
            if (d->shunt && fabsf(ml) < 14) c = mix(P->ballast, 0x6E655C, .3f + .2f * (i & 1));
            if (hill > .06f && fabsf(ml) > 5) c = hill > .5f && fabsf(ml) < 14 ? mix(P->grass2, 0x8A7D68, .25f) : c;
            else if (SEA && ml * SEA > 24) c = d->q.weather == W_SUNSET ? 0xC98A78 : d->q.weather == W_CLEAR || d->q.weather == W_LEAVES ? 0x3A7F96 : 0x5E7C88;
            else if (SEA && ml * SEA > 12) c = d->q.weather == W_SNOW ? 0xDDE3E6 : 0xD2C08E;
            if (i == 5) { } // the track bed carries on across the deck
            else if (dip > .75f && !(SEA && ml * SEA > 24)) c = d->q.weather == W_SUNSET ? 0xC98A78 : d->q.weather == W_CLEAR || d->q.weather == W_LEAVES ? 0x3A7F96 : 0x5E7C88;
            else if (dip > .02f && !(SEA && ml * SEA > 12)) bank = true;
            // What it is made of, then light, tone and haze at each corner so nothing looks like a patchwork.
            bool wet = false, sand = SEA && ml * SEA > 12 && ml * SEA < 24 && hill <= .06f; if ((SEA && ml * SEA > 24 && hill <= .06f) || (dip > .75f && i != 5)) wet = true;
            int sf = wet ? WATER : i == 5 || (d->shunt && fabsf(ml) < 14) ? BALLAST : sand || snow_ ? GRAIN : GRASS; float ts = wet ? 9 : sf == BALLAST ? 2.6f : sf == GRAIN ? 12 : fabsf(ml) > 40 ? 9 : 4.5f, vb = floorf(fminf(s, ps) / ts), drift = wet ? fmodf(t * .05f, 1) : 0;
            LIT = i > 3 && i < 7 ? glow : 1; float la = LAT[i], lb = i < 10 ? LAT[i + 1] : LATR; V3 q[4] = {i == 7 ? pe[1] : prev[i], i == 3 ? pe[0] : prev[i + 1], i == 3 ? ed[0] : row[i + 1], i == 7 ? ed[1] : row[i]}; V3 up = {0, 1, 0}; uint32_t k[4]; float u[4] = {la / ts, lb / ts, lb / ts, la / ts}, v[4] = {ps / ts - vb + drift, ps / ts - vb + drift, s / ts - vb + drift, s / ts - vb + drift};
            if (N + 6 > MAXN) break;
            if ((side_of(q[0], 0) && side_of(q[1], 0) && side_of(q[2], 0) && side_of(q[3], 0)) || (side_of(q[0], 1) && side_of(q[1], 1) && side_of(q[2], 1) && side_of(q[3], 1))) { LIT = 1; continue; }
            for (int j = 0; j < 4; j++) { int m = i + (j == 1 || j == 2); float hz = haze(q[j]), tone = wet ? 1 : j < 2 ? pt[m] : tn[m]; k[j] = seen(shade(bank ? mix(c, 0x8A7050, j < 2 ? dipA : dipB) : !d->shunt && ((i == 4 && (j == 0 || j == 3)) || (i == 6 && (j == 1 || j == 2))) ? P->grass : c, sf == BALLAST ? 1 : tone), wet || i == 5 ? up : j < 2 ? pn[m] : nn[m], wet ? fminf(1, .12f + 3 * hz) : hz); }
            static const uint8_t I[6] = {0, 1, 2, 0, 2, 3}; int was = MT; MT = sf; for (int j = 0; j < 6; j++) { int m = I[j]; put(q[m], k[m], 255, u[m], v[m]); } MT = was; LIT = 1;
        }
        memcpy(prev, row, sizeof prev); memcpy(pe, ed, sizeof pe); memcpy(pn, nn, sizeof pn); memcpy(pt, tn, sizeof pt); ptun = tun; ps = s; have = true; float gone = (s - cab) * dir; s += dir * (gone < 60 ? 5 : gone < 160 ? 10 : 25);
    }
    RAILCAB = cab;
    // Sleepers and rails.
    for (float k = floorf((cab - (rear ? 95 : 6)) / 1.1f) * 1.1f; k < cab + (rear ? 6 : 95); k += 1.1f) {
        Fr f = frame(k); LIT = light(k, cab); uint32_t c = snow_ ? 0x8A8078 : shade(0x6A5848, .85f + hf((int)roundf(k / 1.1f)) * .3f); ON(WOOD, 1.3f, if (fabsf(k - cab) < 20) box(&f, 0, .32f, -1.25f, 1.25f, -.14f, -.03f, c); else quad(at(&f, 0, -1.25f, -.05f), at(&f, 0, 1.25f, -.05f), at(&f, .32f, 1.25f, -.05f), at(&f, .32f, -1.25f, -.05f), c));
        if (fabsf(k - cab) < 13) for (int j = -1; j <= 1; j += 2) box(&f, .06f, .26f, j * .72f - .16f, j * .72f + .16f, -.03f, .03f, 0x4A3A32); LIT = 1; // chairs
    }
    uint32_t rail = d->q.weather == W_SUNSET ? 0xC8A888 : 0x8E9296;
    COALS = d->coal / d->coalMax; if (d->shunt) supplies(YARD0 - 44.5f, -1);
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
        if (!(c % 4) && !d->shunt && !nofence && !(d->rescue && fabsf(cs - d->site) < 30)) { float l = SEA > 0 ? -5.6f : 5.6f; shadow(&f, -.1f, .1f, l - .1f, l + .1f, ground(cs, l) + .2f, 6, .6f); post(&f, 0, l, -1, 6.5f, .13f, .09f, 0x6E5B48); box(&f, -.05f, .05f, l - .9f, l + .9f, 5.7f, 5.85f, 0x6E5B48); if (!afar(&f, 60)) for (int k = 0; k < 4; k++) box(&f, -.04f, .04f, l - .78f + k * .5f, l - .7f + k * .5f, 5.85f, 6.02f, 0xD8DAD4); }
        if (d->rescue && cs > d->site - 24 && cs < d->site + 30) continue; // keep the rescue in plain view
        for (int side = -1; side <= 1; side += 2) {
            uint32_t k = hsh(h + side); if (gone) continue; bool sea = SEA && side == SEA && hill < .06f; float base = d->shunt ? 24 : nearSt ? 20 : 9, l = side * (base + hf(k) * 34);
            if (sea) { if (hf(k + 1) < .12f) { float w = side * (45 + hf(k) * 50); box(&f, -2.2f, 2.2f, w - .8f, w + .8f, -5, -4.2f, 0xE4DCC6); box(&f, -2.9f, 2.6f, w - .5f, w + .5f, -4.7f, -4.1f, 0xE4DCC6); box(&f, -1, .6f, w - .5f, w + .5f, -4.1f, -3.5f, 0x7A5A40); post(&f, 0, w, -4, 3, .09f, .06f, 0x7A5C44); tri(at(&f, 0, w, 3), at(&f, 3, w, -3.4f), at(&f, 0, w, -3.4f), hsh(k) & 1 ? 0xB85440 : 0xF0EEE6); } continue; }
            float gh = ground(cs, l), p = hf(k + 2), far_ = fabsf(cs - cab);
            if (p < .55f || (snow && p < .7f)) tree(&f, l, gh - .2f, .9f + hf(k + 3) * .9f, hsh(k) & 1 ? P->leaf : P->leaf2, snow || (k & 8) || LINES[d->q.line].grade > .01f);
            // Woods and hedges further out, and brambles by the fence. Each is a single picture, so there can be plenty.
            for (int i = 0; i < 4 && !d->shunt; i++) { uint32_t q = hsh(k + 77 + i); float a = hf(q) * 12, y = side * (i < 2 ? 46 + hf(q + 1) * 26 : 74 + hf(q + 1) * 45); if (hf(q + 2) < .3f || (SEA && side == SEA)) continue; V3 b = at(&f, a, y, ground(cs + a, y) - .3f); if (i == 0) bush(b, 1.3f + hf(q + 3), P->leaf, q); else sprite((q & 3) == 0 || snow ? PINE : LEAF, b, 6 + hf(q + 3) * 4, 6.5f + hf(q + 4) * 4, shade(q & 4 ? P->leaf : P->leaf2, .85f + hf(q + 5) * .3f), q & 8); }
            if (far_ < 140 && !nearSt && !d->shunt && hill <= 0) for (int i = 0; i < 2; i++) { uint32_t q = hsh(k + 99 + i); if (hf(q) < .45f) continue; float a = hf(q + 1) * 12, y = side * (8.2f + hf(q + 2) * 3); bush(at(&f, a, y, ground(cs + a, y)), .45f + hf(q + 3) * .6f, P->leaf, q); }
            else if (p < .66f && fabsf(l) > 15 && hill <= 0) { static const uint32_t w[4] = {0xF1E4C6, 0xE7B79A, 0xD9E2D0, 0xF4F0E6}, r[4] = {0xA9513F, 0x54707C, 0x8A5A3C, 0x7A3B58}; house(&f, l, gh, w[k & 3], r[(k >> 2) & 3], 6, 8, snow); }
            else if (p < .82f && far_ < 150 && !snow) for (int i = 0; i < 3; i++) { float x = i * 2.2f - 2, y = l + side * hf(k + i + 9) * 4, g = ground(cs + x, y); if (!afar(&f, 60)) shadow(&f, x - .5f, x + .5f, y - .3f, y + .3f, g + .12f, .8f, .9f); ball(&f, x, y, g + .78f, .62f, .38f, .36f, 0xDDD8CA); ball(&f, x + .68f, y, g + .98f, .2f, .13f, .16f, 0x3A3430); if (!afar(&f, 32)) for (int q = 0; q < 4; q++) box(&f, x - .38f + (q & 1) * .7f, x - .3f + (q & 1) * .7f, y - .2f + (q >> 1) * .32f, y - .12f + (q >> 1) * .32f, g, g + .5f, 0x3A3430); }
            if (far_ < 130 && !nearSt && !d->shunt && !nofence && c % 3) { float y = side * 7.2f, g = ground(cs, y); float g2 = ground(cs + 12, y), g1 = ground(cs + 6, y); Fr e2 = frame(cs + 12); ON(WOOD, 1.2f, for (int i = 0; i < 2; i++) { V3 a = at(&f, 0, y, g + .45f + i * .4f), b = at(&e2, 0, y, g2 + .45f + i * .4f), c = b, e = a; c.y += .13f; e.y += .13f; quad(a, b, c, e, 0x9A8468); } box(&f, 0, .16f, y - .08f, y + .08f, g - .3f, g + 1.1f, 0x8A7458); box(&f, 6, 6.16f, y - .08f, y + .08f, g1 - .3f, g1 + 1.1f, 0x8A7458)); }
        }
    }
    // Tufts of grass beside the ballast.
    if (!snow && !d->shunt) for (int c = (int)floorf((cab - (rear ? 48 : 3)) / 1.6f), e = (int)floorf((cab + (rear ? 3 : 48)) / 1.6f); c < e; c++) for (int side = -1; side <= 1; side += 2) {
        uint32_t q = hsh(c * 71 + side); if (hf(q) < .35f) continue; float cs = c * 1.6f, y = side * (2.9f + hf(q + 1) * hf(q + 2) * 4), w = .5f + hf(q + 3) * .7f; if (SEA && side == SEA && fabsf(y) > 6) continue; if (valley(cs) > .01f || within(FT_CROSSING, cs, 3) > 0 || within(FT_TUNNEL, cs, 2) > 0) continue;
        bool st = false; for (int m = 0; m < d->nm; m++) if (d->mark[m].type == M_STATION && cs > d->mark[m].s - 70 && cs < d->mark[m].s + 36) st = true; if (st) continue;
        Fr f = frame(cs); sprite(TUFT, at(&f, 0, y, ground(cs, y) - .03f), w, w * (.45f + hf(q + 4) * .35f), shade(P->grass, .95f + hf(q + 5) * .35f), q & 1); }
    if (d->q.weather == W_LEAVES && !d->shunt) for (int c = (int)floorf((cab - (rear ? 60 : 4)) / 1.3f), e = (int)floorf((cab + (rear ? 4 : 60)) / 1.3f); c < e; c++) { if (d->kit == KIT_BRUSH && c * 1.3f < d->s) continue; Fr f = frame(c * 1.3f); float l = hf(c) * 4.4f - 2.2f, y = -.02f; quad(at(&f, 0, l, y), at(&f, .3f, l + .2f, y), at(&f, .6f, l, y), at(&f, .3f, l - .2f, y), c & 1 ? 0xE0812A : 0xC4452B); }
    // Signs, signals, stations.
    for (int i = d->nm - 1; i >= 0; i--) {
        const Mark *m = &d->mark[i]; float g = (m->s - cab) * dir; if (g < -80 || g > FAR_ * .9f) continue;
        if (m->type == M_STATION) { station(m, P, t, i == d->nm - 1); continue; }
        if (g < -2) continue;
        if (m->type == M_SIGNAL) { signal_post(m); continue; }
        if (m->type > M_WHISTLE) continue;
        EVEN = true;
        Fr f = frame(m->s); float l = -2.9f; if (rear) { disc(&f, .05f, l, 2.9f, .85f, 0x8B8F90); } shadow(&f, -.1f, .1f, l - .4f, l + .4f, .02f, 3, .7f); post(&f, 0, l, -.5f, 2.4f, .055f, .05f, 0x8A8C8C);
        if (m->type == M_LIMIT) { disc(&f, -.1f, l, 2.9f, .85f, 0xD8362C); disc(&f, -.13f, l, 2.9f, .68f, 0xFFFFFF); digit(&f, -.16f, l - .46f, 2.5f, m->value / 10, .4f, 0x1A1A1A); digit(&f, -.16f, l + .06f, 2.5f, m->value % 10, .4f, 0x1A1A1A); }
        else { // whistle board: a yellow square with a W
            quad(at(&f, -.1f, l - .75f, 2.2f), at(&f, -.1f, l + .75f, 2.2f), at(&f, -.1f, l + .75f, 3.7f), at(&f, -.1f, l - .75f, 3.7f), 0xFFCB2E);
            static const float w[5][2] = {{-.5f, 3.4f}, {-.28f, 2.5f}, {0, 3.1f}, {.28f, 2.5f}, {.5f, 3.4f}};
            for (int k = 0; k < 4; k++) quad(at(&f, -.13f, l + w[k][0] - .08f, w[k][1]), at(&f, -.13f, l + w[k][0] + .08f, w[k][1]), at(&f, -.13f, l + w[k + 1][0] + .08f, w[k + 1][1]), at(&f, -.13f, l + w[k + 1][0] - .08f, w[k + 1][1]), 0x1A1A1A);
        }
        EVEN = false;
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
    if (SHOW) { // the whole train, seen from outside
        MT = PLAIN; LIT = 1; COALS = .9f; Fr c = frame(front); float len = engine_model(&c, d->engine, d->paint[0], d->paint[1], d->paint[2], -d->wheel / .7f, 0, .08f), s0 = front - len / 2 - .6f, top = FUNNEL;
        for (int i = 0; i < d->wagons; i++) { s0 -= 15; Fr f = frame(s0); coach(&f, i & 1 ? 0xB03C34 : 0x8E2F2C); }
        LIT = 1; smoke_trail(d, front + len / 2 - .85f, top, t, 1, .3f, 0, cy, sy); return N;
    }
    // Behind the cab: our bunker, then whatever we are pulling.
    if (back > .02f) {
        ON(GLOSS, 1, box(&ef, -2.6f, -1.1f, -1.25f, 1.25f, .9f, 2.35f, d->paint[0])); ON(BALLAST, .9f, ball(&ef, -1.85f, 0, 2.3f, .72f, 1.1f, .42f, 0x3C3836));
        bool goods = d->q.type == Q_CARGO; float L = goods ? WAGON_LEN : 15, s0 = cab - 3.2f;
        for (int i = 0; i < d->wagons; i++) { s0 -= L; Fr f = frame(s0); if (goods) wagon(&f, 0, (i + d->q.seed) & 3, false, t); else coach(&f, i & 1 ? 0xB03C34 : shade(d->paint[0], .9f)); }
    }
    // Our own engine, seen from the cab: boiler, dome, chimney and a running plate.
    const Fr *f = &ef; float r = .82f, by = 1.95f; uint32_t body = d->paint[0], trim = d->paint[1];
    bool saddle = strchr(ENGINES[d->engine].wheels, 'S') != NULL, tanks = !saddle && strchr(ENGINES[d->engine].wheels, 'T') != NULL;
    shadow(f, -2, 8, -1.2f, 1.2f, .0f, 2.8f, 1.5f); ON(METAL, 1.6f, for (int i = 0; i < 6; i++) box(f, -1.6f + i * 1.6f, i * 1.6f, -1.25f, 1.25f, 1.0f, 1.12f, 0x55504D)); // running plate
    MT = GLOSS;
    // The boiler's sides come straight down to the plate, wider at the firebox.
    box(f, 3.0f, 6.0f, -r + .01f, r - .01f, 1.12f, by, body); box(f, .3f, 3.0f, -.9f, .9f, 1.12f, by + .1f, body);
    for (int k = -1; k <= 1; k += 2) {
        float in = k * .8f, o = k * 1.18f, a = in < o ? in : o, b = in < o ? o : in;
        if (tanks) { // side tanks, lined out, with a filler on top
            for (int j = 0; j < 4; j++) box(f, .3f + j * 1.25f, 1.55f + j * 1.25f, a, b, 1.12f, 2.2f, body); float l = k * 1.19f; for (int j = 0; j < 2; j++) box(f, .45f, 5.1f, l - .012f, l + .012f, j ? 2.02f : 1.24f, j ? 2.08f : 1.3f, trim); for (int j = 0; j < 2; j++) box(f, j ? 5.04f : .45f, j ? 5.1f : .51f, l - .012f, l + .012f, 1.24f, 2.08f, trim);
            box(f, .3f, 5.3f, o - .03f, o + .03f, 2.2f, 2.25f, trim); box(f, 4.2f, 4.6f, k * 1.0f - .14f, k * 1.0f + .14f, 2.2f, 2.34f, trim);
        }
        for (int j = 0; j < 4; j++) box(f, 1.2f + j * 2, 1.28f + j * 2, k * .79f - .06f, k * .79f + .06f, 2.36f, 2.42f, 0xD9A441);
        barrel(f, .3f, 7.5f, k * .85f, 2.39f, .02f, 0, 6.28319f, 6, 5, 0xD8C68C); // handrail
    }
    { // Below the running plate: frames, a deep valance, wheels, rods and cylinders, all standing on the rails.
        const char *w = ENGINES[d->engine].wheels; int n = (w[2] - '0') / 2, lead = (w[0] - '0') / 2; float R = .5f, sp = n > 3 ? 1.12f : 1.35f, last = lead ? 5.3f : 6.2f, tn = d->wheel / R;
        ON(METAL, 1.4f, box(f, -1.6f, 7.9f, -.72f, .72f, .3f, 1.0f, 0x2B2A2C)); MT = GLOSS; for (int k = -1; k <= 1; k += 2) {
            box(f, -1.6f, 7.9f, k * 1.22f - .03f, k * 1.22f + .03f, .8f, 1.0f, trim);
            box(f, -1.6f, 8, k * 1.25f - .05f, k * 1.25f + .05f, 1.0f, 1.16f, trim);
            if (!tanks) for (int i = 0; i < n; i++) splasher(f, last - i * sp, k * .8f, k * 1.16f, 1.12f, saddle ? .4f : n > 3 ? .5f : .6f, body, trim);
            for (int i = 0; i < n; i++) wheel(f, last - i * sp, k * .94f, R, tn, d->paint[2]);
            for (int i = 0; i < lead; i++) wheel(f, 7.1f - i * .75f, k * .94f, .32f, d->wheel / .32f, d->paint[2]);
            MT = GLOSS; float cx = cosf(tn) * R * .44f, cy = R + sinf(tn) * R * .44f; box(f, last - (n - 1) * sp + cx - .1f, last + cx + .1f, k * 1.1f - .04f, k * 1.1f + .04f, cy - .06f, cy + .06f, 0xC9CED2);
            box(f, 6.3f, 7.5f, k * 1.16f - .17f, k * 1.16f + .17f, .38f, .85f, shade(body, .9f)); box(f, 7.5f, 7.56f, k * 1.16f - .12f, k * 1.16f + .12f, .45f, .78f, 0xC9CED2);
        }
    }
    box(f, 7.8f, 8.1f, -1.25f, 1.25f, .7f, 1.25f, 0xB4322A);
    // The front end: the smokebox sits on a solid saddle, so the boiler never seems to stop in mid-air.
    ON(METAL, 1.4f, box(f, 5.9f, 7.62f, -.83f, .83f, 1.12f, 1.95f, 0x34302F)); MT = GLOSS; box(f, 5.8f, 7.75f, -.98f, .98f, 1.12f, 1.24f, 0x3F3B3C);
    for (int k = -1; k <= 1; k += 2) {
        box(f, 7.86f, 8.02f, k * .95f - .11f, k * .95f + .11f, 1.25f, 1.58f, 0xF1E4C6); box(f, 7.9f, 7.98f, k * .95f - .05f, k * .95f + .05f, 1.58f, 1.66f, 0x8A857E); // lamps
        box(f, 8.1f, 8.2f, k * .8f - .2f, k * .8f + .2f, .82f, 1.18f, 0x55504C); // buffer stocks
        barrel(f, 8.2f, 8.5f, k * .8f, 1.0f, .09f, 0, 6.28319f, 8, 1, 0x8A8682); barrel(f, 8.48f, 8.55f, k * .8f, 1.0f, .24f, 0, 6.28319f, 14, 1, 0x7A7672);
    }
    for (int part = 0; part < 4; part++) {
        float s0 = part == 0 ? .3f : part == 1 ? 3.2f : part == 2 ? 3.36f : 6.0f, s1 = part == 0 ? 3.2f : part == 1 ? 3.36f : part == 2 ? 6.0f : 7.6f; float rr = part == 1 ? r + .03f : r; if (saddle && part < 3) rr += .1f;
        uint32_t c = part == 1 ? trim : part == 3 ? 0x2E2B2C : body;
        ON(part == 3 ? METAL : GLOSS, 1.4f, barrel(f, s0, s1, 0, by, rr, -.22f, 3.36f, 18, part == 1 ? 1 : 3, c));
    }
    ON(METAL, 1.4f, disc(f, 7.6f, 0, by, r, 0x34302F)); // smokebox front, seen when leaning right out
    ON(GLOSS, 1, for (int k = 0; k < 2; k++) barrel(f, k ? 5.94f : .95f, k ? 6.02f : 1.03f, 0, by, r + (saddle && !k ? .13f : saddle ? .12f : .025f), -.2f, 3.34f, 18, 1, 0xC09A48); // polished bands
        turned(f, 4.5f, DOME, 6, by + r - .05f + (saddle ? .08f : 0), trim); turned(f, 6.8f, CHIMNEY, 7, by + r - .04f, 0x2E2B2C));
    for (int k = -1; k <= 1; k += 2) ON(GLOSS, 1, post(f, 2.2f, k * .14f, by + r - .05f + (saddle ? .08f : 0), by + r + .1f + (saddle ? .08f : 0), .05f, .035f, 0xD8B45C)); // safety valves
    MT = GLOSS;
    if (saddle) for (int k = -1; k <= 1; k += 2) box(f, .3f, 6.0f, k * .87f - .068f, k * .87f + .068f, 1.5f, by - .02f, body);
    MT = PLAIN; TS = 1;
    if (!lift) cab_view(f, d, t);
    if (d->kit && !d->shunt && !(d->rescue && d->stage > R_FETCH)) fitting(f, 8.2f, d->kit);
    LIT = 1; if (lift) return N;
    // Translucent things last: steam, then rain or snow.
    float work = d->regulator * (d->reverser ? 1 : 0);
    // Chimney smoke rolls out all the time the fire is in, and is darker just after coal goes on.
    static float soot; soot += ((d->shovel > 0 ? 1 : 0) - soot) * (d->shovel > 0 ? .12f : .012f); if (soot < d->choke * 1.5f) soot += (fminf(1.5f, d->choke * 1.5f) - soot) * .06f; float top = by + r + .55f, going = fabsf(d->v), hot = fminf(1, d->fire * 1.6f);
    bool dusk = d->q.weather == W_SUNSET; float rough = fmaxf(d->rough, fminf(1, d->choke * 1.6f)); uint32_t grey = smoke_tint(dusk, soot, rough);
    if (rear) smoke_trail(d, d->s - 1.4f, top, t, hot, soot, rough, cy, sy);
    else for (int i = 0; i < 14; i++) {
        float n = t * 3.2f, u = (i + n - floorf(n)) / 14, id = fmodf(floorf(n) - i, 97), cough = 1 - .5f * rough * (.5f + .5f * sinf(id * 1.1f)), w = (.25f + u * 1.8f) * (.85f + .55f * rough) * cough; int al = (int)(hot * fminf(250, 165 + 60 * soot + 85 * rough) * (1 - u) * fminf(1, u * 14 + .35f)); if (al < 4) continue;
        puff(at(f, 6.8f - u * (.8f + going * .5f), sinf(id * 2.3f) * u * 1.1f, top + u * (4.6f - fminf(going, 14) * .13f)), cy, sy, w, w, id * 1.7f + u, grey, al);
    }
    // Every beat of the engine adds a white puff of steam, stronger the harder it works.
    for (int i = 0; i < 8 && work > .02f && !rear; i++) {
        float age = (i + d->puffPhase) * .62f, w = .26f + age * .4f; int al = (int)((work * 170 + 60) * (1 - age / 5) * fminf(1, age * 2 + .3f)); if (al < 4) continue;
        puff(at(f, 6.8f - age * (.25f + going * .06f), .09f * sinf(i * 2.1f + d->puffs) * age, top + .1f + age * .8f), cy, sy, w, w, (i - (int)d->puffs) * 1.7f, dusk ? 0xFFE6CE : 0xF6F8FA, al);
    }
    if (d->flooded && !lift) for (int i = 0; i < 30; i++) { // too much water: the chimney spits
        float age = fmodf(t * 1.5f + hf(i * 5), 1), a = i * 2.4f, out = age * (.7f + hf(i) * 1.1f), w = i & 1 ? .085f : .35f + age * .6f; int al = (int)((i & 1 ? 250 : 210) * (1 - age * age));
        puff(at(f, 6.8f + cosf(a) * out - age * d->v * .3f, sinf(a) * out, top + age * (2.6f + hf(i + 9)) - age * age * 3.4f), cy, sy, w, w, a, i & 1 ? 0x6FB4DC : 0xF2F8FB, al);
    }
    if (d->plume > .02f && !rear && d->burst) for (int i = 0; i < 9; i++) { // the safety valve: straight up from the top of the boiler
        float age = fmodf(t * 1.6f + i / 9.f, 1), w = .2f + age * 1.3f; int al = (int)(235 * d->plume * (1 - age)); if (al < 4) continue;
        puff(at(f, 5.2f - age * (.4f + d->v * .5f), (i & 1 ? .5f : -.5f) + 1.6f * sinf(i * 2.4f) * age, by + r * .7f + age * 2.4f), cy, sy, w, w, i * 1.3f + t, 0xFFFFFF, al);
    } else if (d->plume > .02f && !rear) for (int i = 0; i < 28; i++) { // the Steam button: out sideways from the cylinders, low down by the front wheels
        float age = fmodf(t * 1.3f + (i >> 1) / 14.f, 1), side = i & 1 ? 1 : -1, w = .3f + age * 1.75f; int al = (int)(240 * d->plume * (1 - age) * fminf(1, age * 8 + .3f)); if (al < 4) continue;
        // The steam stops in the air and the train runs on, so it streams back past the cab. It thins out right beside us, to keep the view clear.
        float swift = fminf(1, fabsf(d->v) / 14); V3 p = at(f, 6.9f - age * (.3f + d->v * .68f) + .5f * sinf(i * 1.9f) * age, side * (1.25f + (2.6f - .7f * swift) * sqrtf(age)), .45f + age * (2.3f - .9f * swift) + .25f * sinf(i * 2.7f) * age);
        float dx = p.x - E.x, dy = p.y - E.y, dz = p.z - E.z, near_ = (sqrtf(dx * dx + dy * dy + dz * dz) - 1.2f) / 3; if (near_ < 0) continue; if (near_ < 1) al *= near_;
        puff(p, cy, sy, w, w, i * 1.3f + t * side, 0xFFFFFF, al);
    }
    if (d->plume > .02f && rear && !d->burst) for (int i = 0; i < 24; i++) { // the same steam, rolling back along both sides of the train
        float age = fmodf(t * .9f + (i >> 1) / 12.f, 1), side = i & 1 ? 1 : -1, w = .6f + age * 1.6f; int al = (int)(200 * d->plume * (1 - age) * fminf(1, age * 5 + .1f)); if (al < 4) continue;
        puff(at(f, 1 - age * fmaxf(2, 5 + d->v), side * (2.3f + 1.6f * age), .7f + age * 1.8f + .25f * sinf(i * 2.7f)), cy, sy, w, w, i * 1.3f + t * side, 0xFFFFFF, al);
    }
    if (d->spray > 0) for (int i = 0; i < 16; i++) { // snow flying off the plough
        float a = fmodf(t * 2.2f + hf(i), 1), side = i & 1 ? 1 : -1, w = .25f + a * .7f; puff(at(f, 9 - a * 5, side * (1.2f + a * 4), .6f + a * 3.2f - a * a * 3), cy, sy, w, w, i, 0xFFFFFF, (int)(230 * (1 - a)));
    }
    bool leaves = d->q.weather == W_LEAVES;
    if (d->q.weather >= W_RAIN && d->q.weather != W_FOG && !dark) for (int i = 0; i < (leaves ? 45 : 90); i++) {
        bool sn = snow || leaves; float sp = sn ? 2.2f : 16, x = hf(i * 3) * 24 - 12, z = 2.2f + hf(i * 3 + 1) * 22, y = fmodf(hf(i * 3 + 2) * 12 - t * sp * (.8f + hf(i) * .4f), 12); if (y < 0) y += 12; y -= 5;
        z = fmodf(z - d->wheel, 22); if (z < 0) z += 22; z += 2.2f; if (sn) x += sinf(t + i) * (leaves ? 1.4f : .5f);
        V3 c = {E.x + sy * z + cy * x, E.y + y, E.z + cy * z - sy * x}; float w = leaves ? .02f + .06f * fabsf(sinf(t * 3 + i)) : sn ? .045f : .012f, h = leaves ? .06f : sn ? .045f : .35f; V3 a = {c.x - cy * w, c.y - h, c.z + sy * w}, b = {c.x + cy * w, c.y - h, c.z - sy * w}, e = b, g = a; e.y += 2 * h; g.y += 2 * h;
        quadA(a, b, e, g, leaves ? (i % 3 ? 0xE0812A : 0xC4452B) : sn ? 0xFFFFFF : 0xDDEBF5, sn ? 230 : 130);
    }
    return N;
}
