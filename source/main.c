// Merrow Island Railway: screens and main loop.
#include "platform.h"
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef DEVTOOLS
#define DEV_SPEED 5
#else
#define DEV_SPEED 1
#endif
typedef enum { SC_TITLE, SC_INTRO, SC_ISLAND, SC_DRIVE, SC_RESULT, SC_REPORT, SC_OPTIONS, SC_CARE, SC_TEST } Screen;
typedef enum { T_LINES, T_ENGINES, T_TRACK, T_QUESTS, T_OFFICE } Tab;
static Game g; static Drive d; static Screen sc = SC_TITLE; static Tab tab = T_QUESTS;
static int selLine, selEng = -1, selQuest = -1, speed = 1, gain, frame_no, introPage, carry; static bool paused, briefing, saveFailed; static char fresh[96]; static float look, back, pan, T, saved, devIod;
static const char *const JOBS[N_JOBS] = {"Passengers", "Cargo", "Shunting"};
#define N_SLOTS 3
typedef enum { EMPTY, GOOD, DAMAGED } SlotState;
static Game slots[N_SLOTS]; static SlotState slotState[N_SLOTS]; static int slot, menuSel, asking = -1; static Screen optBack;
static void slot_path(char *o, size_t n, int i, const char *ext) { snprintf(o, n, SAVE_DIR "/save%d.%s", i + 1, ext); }
static SlotState load(Game *o, int i) {
    char p[64]; slot_path(p, sizeof p, i, "bin"); FILE *f = fopen(p, "rb"); if (!f) return EMPTY;
    memset(o, 0, sizeof *o); size_t n = fread(o, 1, sizeof *o, f); fclose(f);
    if (o->version == 1 && n == offsetof(Game, care)) n = sizeof *o; // saved before milestones and weather
    if ((o->version == 2 || o->version == 3) && n == offsetof(Game, quest)) n = sizeof *o; // before each engine had its own job
    if (n == sizeof *o) game_upgrade(o);
    bool ok = n == sizeof *o && game_valid(o); return ok ? GOOD : DAMAGED;
}
static void load_all(void) {
    // Version 0.1 had a single save: it becomes slot 1.
    char p[64]; slot_path(p, sizeof p, 0, "bin"); FILE *f = fopen(p, "rb"); if (f) fclose(f); else if (rename(SAVE_DIR "/save.bin", p) == 0) storage_changed();
    for (int i = 0; i < N_SLOTS; i++) slotState[i] = load(&slots[i], i);
}
static bool write_file(const char *path, const char *tmp, const void *d, size_t n) {
    storage_ready(); FILE *f = fopen(tmp, "wb"); bool ok = f && fwrite(d, n, 1, f) == 1; if (f && fclose(f)) ok = false;
    // Keep the old file until the new one is completely written.
    if (ok) { remove(path); ok = rename(tmp, path) == 0; } storage_changed(); return ok;
}
static void save(void) { char p[64], t[64]; slot_path(p, sizeof p, slot, "bin"); slot_path(t, sizeof t, slot, "new"); saveFailed = !write_file(p, t, &g, sizeof g); saved = 2.5f; }
static void options_load(void) { Options o; FILE *f = fopen(SAVE_DIR "/options.bin", "rb"); if (!f) return; if (fread(&o, sizeof o, 1, f) == 1 && o.version == 1 && o.music <= 5 && o.sfx <= 5 && o.fireman <= 1) opt = o; fclose(f); }
// Testing switches, from the options. They are never saved, so they go off when the game is closed.
enum { TS_SMOKE, TS_WEATHER, TS_STEAM, TS_STOCK, TS_FPS, N_TESTS };
static int test[N_TESTS]; static Screen testBack; static float ownRough; static int ownWeather, ownKit;
static bool testing(void) { for (int i = 0; i < N_TESTS; i++) if (test[i]) return true; return false; }
static void test_apply(void) { // looks can change in the middle of a job
    d.rough = test[TS_SMOKE] ? test[TS_SMOKE] - 1 : ownRough; int w = test[TS_WEATHER]; d.q.weather = w ? w - 1 : ownWeather; d.kit = w ? kit_for(w - 1) : ownKit;
}
static void start_job(int e) {
    int was = g.quest[e].weather, w = test[TS_WEATHER]; ownWeather = was; if (w) g.quest[e].weather = w - 1; // so that snow brings its drifts
    drive_start(&d, &g, e, e); g.quest[e].weather = was; ownRough = d.rough; ownKit = d.kit; test_apply();
}
static void test_step(float dt) { if (test[TS_STEAM] && d.pressure < P_MAX) d.pressure += dt * 9; if (test[TS_STOCK]) { d.coal = d.coalMax; d.tank = d.tankMax; } }
static void go_title(void) { load_all(); menuSel = slot; asking = -1; sc = SC_TITLE; }
static void enter_railway(void) { sc = g.reportReady ? SC_REPORT : g.seenIntro ? SC_ISLAND : SC_INTRO; tab = T_QUESTS; selLine = 0; selEng = selQuest = -1; speed = 1; introPage = 0; }
static void new_railway(int i) { slot = i; game_new(&g, (u32)(clock_seconds() * 1e6) ^ 0x5bd1e995u * (i + 1)); enter_railway(); }
static void bar(float x, float y, float w, float h, float v, u32 c) { rrect(x, y, w, h, h / 2, RGB(0xCDBE98)); if (v > .04f) rrect(x, y, fmaxf(h, w * v), h, h / 2, c); }
static u32 health(float v) { return v >= 70 ? RGB(GREEN) : v >= 45 ? RGB(BRASS) : RGB(RED); }
static void stars(float x, float y, int n) { for (int i = 0; i < 3; i++) star(x + i * 11, y, 5.5f, i < n ? RGB(BRASS) : RGB(0xCDBE98)); }
static void loco(float x, float y, int e, float k, bool flip) { // little side-on engine badge
    u32 c = RGB(engine_paint(&g, e, 0)), o = RGB(INK); float s = flip ? -1 : 1;
    #define BX(a, b, w, h, col) rect(s > 0 ? x + (a) * k : x - ((a) + (w)) * k, y + (b) * k, (w) * k, (h) * k, col)
    BX(-9, -9, 18.5f, 10, o); BX(4, -12, 4, 4, o); BX(-10, -11, 8, 3, o); BX(-8, -8, 5, 8, c); BX(-3, -5, 11, 5, c); BX(1, -5, 1, 5, RGB(engine_paint(&g, e, 1))); BX(-7, -7, 3, 3, RGB(CREAM));
    circle(x - s * 5 * k, y + 1.5f * k, 2.6f * k, o); circle(x + s * 1 * k, y + 1.5f * k, 2.6f * k, o); circle(x + s * 6 * k, y + 1.8f * k, 2.2f * k, o);
}
static u32 lit(u32 c, float k) { int q[3]; for (int i = 0; i < 3; i++) { q[i] = ((c >> (i * 8)) & 255) * k; if (q[i] > 255) q[i] = 255; } return 0xFF000000u | q[2] << 16 | q[1] << 8 | q[0]; }
static void weather_icon(float x, float y, int w) {
    circle(x, y, 9, RGB(INK)); circle(x, y, 7.5f, RGB(w == W_SNOW ? 0x5C8FB8 : w == W_FOG ? 0x8B979B : 0xD07A2C));
    if (w == W_SNOW) for (int i = 0; i < 3; i++) { float a = i * 1.0472f, c = cosf(a) * 5.5f, q = sinf(a) * 5.5f; line(x - c, y - q, x + c, y + q, 1.6f, RGB(WHITE)); }
    else if (w == W_FOG) for (int i = -1; i <= 1; i++) line(x - 4.5f + i, y + i * 3.2f, x + 4 + i, y + i * 3.2f, 1.6f, RGB(WHITE));
    else { tri2(x - 5, y + 3, x + 1, y - 5, x + 4, y + 1, RGB(0xFFE07A)); tri2(x - 5, y + 3, x + 4, y + 1, x - 1, y + 4, RGB(0xF6C44A)); line(x - 5, y + 4, x + 3, y - 2, 1, RGB(0x8A4A1C)); }
}
static const char *const KIT_SHORT[N_KITS] = {"Nothing", "Plough", "Lamp", "Brushes"};
// ---------------------------------------------------------------- top screen: the island
static void top_island(void) {
    image(IMG_MAP, 0, 0, 1, 1);
    int hl = tab == T_LINES || tab == T_TRACK ? selLine : tab == T_QUESTS && selQuest >= 0 ? g.quest[selQuest].line : tab == T_ENGINES && selEng >= 0 ? g.eng[selEng].line : -1;
    for (int pass = 0; pass < 2; pass++) for (int l = 0; l < N_LINES; l++) for (int s = 0; s < LINES[l].stops - 1; s++) {
        const StationDef *a = &STATIONS[LINES[l].st[s]], *b = &STATIONS[LINES[l].st[s + 1]];
        if (!g.line[l].owned) { if (pass) for (int i = 0; i < 8; i++) { float t = i / 8.0f, u = t + .06f; line(a->x + (b->x - a->x) * t, a->y + (b->y - a->y) * t, a->x + (b->x - a->x) * u, a->y + (b->y - a->y) * u, l == hl ? 3 : 1.6f, RGBA(WHITE, l == hl ? 255 : 130)); } continue; }
        if (!pass) line(a->x, a->y, b->x, b->y, l == hl ? 8 : 5.5f, l == hl ? RGB(WHITE) : RGB(INK)); else line(a->x, a->y, b->x, b->y, 3, RGB(LINES[l].color));
        float mx = (a->x + b->x) / 2, my = (a->y + b->y) / 2;
        if (pass && g.line[l].sec[s].blocked && (frame_no / 20) % 2) { circle(mx, my, 8, RGB(RED)); text(SMALL, mx, my - 7, CENTER, RGB(WHITE), "!"); }
        if (pass && tab == T_TRACK && l == selLine) roundel(mx, my - 9, 9, LIMITS[g.line[l].sec[s].limit]);
    }
    for (int l = 0; l < N_LINES; l++) if (g.line[l].owned && kit_for(g.line[l].weather)) { const StationDef *a = &STATIONS[LINES[l].st[LINES[l].stops - 2]], *b = &STATIONS[LINES[l].st[LINES[l].stops - 1]]; weather_icon((a->x + b->x) / 2 + 13, (a->y + b->y) / 2 - 11 + sinf(T * 2 + l), g.line[l].weather); }
    for (int i = 0; i < N_STATIONS; i++) { float r = STATIONS[i].size + 2; circle(STATIONS[i].x, STATIONS[i].y, r + 1.5f, RGB(INK)); circle(STATIONS[i].x, STATIONS[i].y, r, RGB(CREAM)); }
    if (hl >= 0) for (int i = 0; i < LINES[hl].stops; i++) { const StationDef *s = &STATIONS[LINES[hl].st[i]]; float w = text_width(SMALL, s->name), x = s->x, y = s->y + 7; if (x - w / 2 < 4) x = 4 + w / 2; if (x + w / 2 > 396) x = 396 - w / 2; if (i & 1 && y > 60) y = s->y - 21; rrect(x - w / 2 - 4, y, w + 8, 14, 4, RGBA(CREAM, 235)); text(SMALL, x, y, CENTER, RGB(INK), "%s", s->name); }
    for (int e = 0; e < N_ENGINES; e++) if (g.eng[e].owned && g.eng[e].line >= 0) {
        float x, y; engine_xy(&g, e, &x, &y); y -= 4; if (g.eng[e].pos <= 0) x += (e % 4) * 5 - 7;
        if (g.eng[e].firstRate) star(x, y - 15, 5 + sinf(T * 4 + e) * .8f, RGB(0xFFE07A));
        const LineDef *L = &LINES[g.eng[e].line]; int n = g.eng[e].stop + g.eng[e].dir; bool flip = n >= 0 && n < L->stops && STATIONS[L->st[n]].x < STATIONS[L->st[g.eng[e].stop]].x;
        loco(x, y, e, .8f, flip); if (g.eng[e].state == ES_BROKEN || g.eng[e].state == ES_WORKSHOP) text(BODY, x + 6, y - 22, CENTER, RGB(RED), "!");
    }
}
static void top_bars(void) {
    rect(0, 0, 400, 20, RGBA(INK, 235)); rect(0, 20, 400, 1.5f, RGB(BRASS));
    static const char *const dn[5] = {"Mon", "Tue", "Wed", "Thu", "Fri"};
    text(BODY, 8, 0, LEFT, RGB(CREAM), "Week %d  %s  %02d:%02d", g.now.week, dn[(g.day - 1) % 5], (int)g.minute / 60, ((int)g.minute % 60) / 10 * 10);
    int fr = 0; for (int e = 0; e < N_ENGINES; e++) fr += g.eng[e].owned && g.eng[e].firstRate;
    star(208, 10, 7, RGB(0xFFE07A)); text(SMALL, 219, 3, LEFT, RGB(CREAM), "%d First Rate", fr);
    text(SMALL, 338, 3, RIGHT, RGB(CREAM), "Standing"); bar(343, 7, 50, 7, g.rep / 100, health(g.rep));
    if (g.newsAge < 60 * 6 || speed == 0) { rect(0, 222, 400, 18, RGBA(INK, 225)); text(SMALL, 200, 224, CENTER, RGB(CREAM), "%s", g.news); }
}
// ---------------------------------------------------------------- bottom tabs
static void panel(void) { rect(0, 0, 320, 240, RGB(CREAM)); }
static void header(const char *t, const char *r) { text(TITLE, 10, 1, LEFT, RGB(INK), "%s", t); if (r) text(SMALL, 310, 9, RIGHT, RGB(MUTE), "%s", r); rect(10, 27, 300, 1.5f, RGB(BRASS)); }
static void padlock(float x, float y) { circle(x, y - 3, 5, RGB(MUTE)); circle(x, y - 3, 3, RGB(CREAM)); rrect(x - 7, y - 2, 14, 10, 2, RGB(BRASS)); circle(x, y + 2, 1.6f, RGB(INK)); }
static void tab_lines(void) {
    header("Lines", "Jobs open new lines");
    for (int l = 0; l < N_LINES; l++) {
        int y = 31 + l * 28; if (l == selLine) rrect(5, y, 310, 27, 5, RGB(PAPER));
        rrect(10, y + 5, 8, 17, 3, RGB(LINES[l].color)); text(BODY, 24, y - 1, LEFT, RGB(INK), "%s", LINES[l].name);
        if (g.line[l].owned) {
            int n = 0; for (int e = 0; e < N_ENGINES; e++) n += g.eng[e].owned && g.eng[e].line == l;
            int k = kit_for(g.line[l].weather), fit = 0; for (int e = 0; e < N_ENGINES; e++) fit += g.eng[e].owned && g.eng[e].line == l && g.eng[e].kit == k;
            if (!n) text(SMALL, 24, y + 13, LEFT, RGB(RED), "No engines here!");
            else if (k) text(SMALL, 24, y + 13, LEFT, fit ? RGB(GREEN) : RGB(RED), "%s today: %s", weather_name(g.line[l].weather), fit ? "we are ready" : k == KIT_PLOUGH ? "fit a plough!" : k == KIT_LAMP ? "fit a lamp!" : "fit brushes!");
            else if (kit_for(g.line[l].forecast)) text(SMALL, 24, y + 13, LEFT, RGB(0xA86A1C), "%s tomorrow", weather_name(g.line[l].forecast));
            else text(SMALL, 24, y + 13, LEFT, RGB(MUTE), "%d engine%s working", n, n == 1 ? "" : "s");
            text(SMALL, 310, y + 1, RIGHT, RGB(INK), "Carried %d", (int)g.line[l].today); text(SMALL, 310, y + 13, RIGHT, RGB(MUTE), "Yesterday %d", (int)g.line[l].yesterday);
        } else {
            const Need *n = &LINE_NEED[l]; char b[80]; int c = 0; b[0] = 0;
            for (int i = 0; i < 3; i++) if (need_want(n, i)) c += snprintf(b + c, sizeof b - c, "%s%s %d/%d", c ? "   " : "", i ? qtype_name(n->type[i - 1]) : "First Rate", need_have(&g, n, i) > need_want(n, i) ? need_want(n, i) : need_have(&g, n, i), need_want(n, i));
            text(SMALL, 24, y + 13, LEFT, RGB(MUTE), "%s", b); padlock(298, y + 14); if (!line_joins(&g, l)) text(SMALL, 284, y + 1, RIGHT, RGB(MUTE), "Not joined up yet");
        }
        if (hit(0, y, 226, 28)) selLine = l;
    }
}
typedef enum { CLEAN, OIL, PAINT } Care3; static Care3 care; static void care_start(Care3 c);
static void tab_engine_detail(int e) {
    Engine *n = &g.eng[e]; const EngineDef *E = &ENGINES[e]; char b[48];
    header(E->name, NULL); text(SMALL, 310, 9, RIGHT, RGB(MUTE), n->owned ? "%s   carried %d today" : "%s", E->wheels, (int)n->carried);
    if (!n->owned) {
        text(SMALL, 10, 31, LEFT, RGB(MUTE), "%s", E->blurb);
        for (int j = 0; j < N_JOBS; j++) { text(SMALL, 10 + j * 82, 47, LEFT, RGB(INK), "%s", JOBS[j]); stars(16 + j * 82, 68, job_stars(e, j)); }
        text(SMALL, 310, 47, RIGHT, RGB(INK), "%d mph", E->mph); text(BODY, 10, 80, LEFT, RGB(INK), "To welcome %s:", E->name); const Need *q = &ENGINE_NEED[e];
        for (int i = 0, y = 102; i < 3; i++) if (need_want(q, i)) {
            int have = need_have(&g, q, i), want = need_want(q, i); bool ok = have >= want; if (have > want) have = want;
            circle(18, y + 9, 7, ok ? RGB(GREEN) : RGB(0xCDBE98)); if (ok) { line(14, y + 9, 17, y + 12, 2, RGB(WHITE)); line(17, y + 12, 22, y + 5, 2, RGB(WHITE)); }
            if (i) text(BODY, 32, y - 1, LEFT, RGB(INK), "Finish %d %s job%s", want, qtype_name(q->type[i - 1]), want == 1 ? "" : "s"); else text(BODY, 32, y - 1, LEFT, RGB(INK), "Make %d engine%s First Rate", want, want == 1 ? "" : "s");
            text(BODY, 310, y - 1, RIGHT, ok ? RGB(GREEN) : RGB(MUTE), "%d of %d", have, want); y += 22;
        }
        if (button(10, 174, 190, 26, "See the jobs", RGB(RED), true)) { tab = T_QUESTS; selQuest = selEng = -1; }
        if (button(210, 174, 100, 26, "Back", RGB(INK), true)) selEng = -1;
        return;
    }
    const Care *c = &g.care[e];
    text(SMALL, 10, 31, LEFT, RGB(INK), "Useful"); bar(60, 35, 84, 8, n->useful / 100, health(n->useful)); text(SMALL, 10, 46, LEFT, RGB(INK), "Fitness"); bar(60, 50, 84, 8, n->cond / 100, health(n->cond));
    if (n->useful >= FIRST_RATE) star(153, 39, 7, RGB(BRASS)); 
    text(SMALL, 170, 31, LEFT, RGB(INK), "Shine"); bar(212, 35, 84, 8, c->clean / 100, health(c->clean)); text(SMALL, 170, 46, LEFT, RGB(INK), "Oil"); bar(212, 50, 84, 8, c->oil / 100, health(c->oil));
    bool shop = n->state == ES_WORKSHOP, stuck = shop || n->state == ES_BROKEN;
    if (stuck) text(BODY, 160, 84, CENTER, RGB(RED), shop ? "In the workshop until later today" : "Having a rest. A service will help");
    else {
        int l = n->line, step = 0; if (button(10, 64, 30, 25, "<", RGB(INK), true)) step = -1;
        if (button(280, 64, 30, 25, ">", RGB(INK), true)) step = 1;
        rrect(46, 64, 228, 25, 5, RGB(PAPER)); if (l >= 0) rrect(52, 69, 8, 15, 3, RGB(LINES[l].color)); text(BODY, 160, 66, CENTER, RGB(INK), "%s", l < 0 ? "Resting in the roundhouse" : LINES[l].name);
        if (l >= 0 && kit_for(g.line[l].weather)) weather_icon(262, 76, g.line[l].weather);
        if (step) { do { l += step; if (l >= N_LINES) l = -1; if (l < -1) l = N_LINES - 1; } while (l >= 0 && !g.line[l].owned); engine_assign(&g, e, l, n->job); }
        for (int j = 0; j < N_JOBS; j++) { int x = 10 + j * 102; bool on = n->job == j; if (button(x, 94, 96, 32, "", on ? RGB(TEAL) : RGB(0xC9B98F), true)) engine_assign(&g, e, n->line, j); text(SMALL, x + 48, 95, CENTER, on ? RGB(WHITE) : RGB(INK), "%s", JOBS[j]); for (int i = 0; i < 3; i++) star(x + 37 + i * 11, 117, 5, i < job_stars(e, j) ? RGB(on ? 0xFFE07A : 0x8A6026) : RGBA(INK, 50)); }
    }
    snprintf(b, sizeof b, "Fit: %s", KIT_SHORT[n->kit]); if (button(10, 132, 96, 30, b, n->kit ? RGB(TEAL) : RGB(INK), true)) { engine_fit(&g, e, (n->kit + 1) % N_KITS); snd_play(S_CLANK, .5f, 1.2f); }
    if (button(112, 132, 96, 30, "Service", RGB(BRASS), !shop) && service_engine(&g, e)) snd_play(S_CLANK, .7f, 1);
    if (button(214, 132, 96, 30, g.quest[e].live ? "Job" : "Job done", RGB(RED), !stuck && g.quest[e].live)) { tab = T_QUESTS; selQuest = e; selEng = -1; }
    static const char *const cn[3] = {"Clean", "Oil", "Paint"}; for (int i = 0; i < 3; i++) if (button(10 + i * 76, 168, 72, 32, cn[i], RGB(i == 0 ? 0x2F7FA0 : i == 1 ? 0x5A4A40 : 0x7A4BA0), true)) care_start(i);
    if (button(238, 168, 72, 32, "Back", RGB(INK), true)) selEng = -1;
}
static void tab_engines(void) {
    if (selEng >= 0) { tab_engine_detail(selEng); return; }
    header("Roundhouse", "Usefulness");
    for (int e = 0; e < N_ENGINES; e++) {
        int y = 30 + e * 21; const Engine *n = &g.eng[e]; if (e & 1) rect(5, y, 310, 21, RGB(PAPER));
        loco(22, y + 14, e, .9f, false); text(BODY, 40, y, LEFT, n->owned ? RGB(INK) : RGB(MUTE), "%s", ENGINES[e].name);
        if (n->owned) {
            if (n->kit) text(SMALL, 226, y + 3, RIGHT, RGB(TEAL), "%c", KIT_SHORT[n->kit][0]);
            text(SMALL, 122, y + 3, LEFT, n->state >= ES_BROKEN ? RGB(RED) : RGB(MUTE), "%s", n->state == ES_BROKEN ? "Having a rest" : n->state == ES_WORKSHOP ? "In workshop" : n->line < 0 ? "In the roundhouse" : LINES[n->line].name);
            bar(232, y + 7, 60, 8, n->useful / 100, health(n->useful)); if (n->firstRate) star(304, y + 11, 7, RGB(BRASS));
        } else { int have = 0, want = 0; for (int i = 0; i < 3; i++) { int h = need_have(&g, &ENGINE_NEED[e], i), w = need_want(&ENGINE_NEED[e], i); want += w; have += h < w ? h : w; } text(SMALL, 122, y + 3, LEFT, RGB(MUTE), "%d of %d steps", have, want); bar(232, y + 7, 60, 8, have / (float)want, RGB(BRASS)); padlock(304, y + 11); }
        if (hit(0, y, 320, 21)) { selEng = e; snd_play(S_CLICK, .5f, 1); return; }
    }
}
static void tab_track(void) {
    Line *L = &g.line[selLine]; int step = 0, left = gang_left(&g);
    if (button(8, 4, 28, 24, "<", RGB(INK), true)) step = -1;
    if (button(284, 4, 28, 24, ">", RGB(INK), true)) step = 1;
    if (step) do selLine = (selLine + step + N_LINES) % N_LINES; while (!g.line[selLine].owned);
    if (!L->owned) { selLine = 0; return; }
    rrect(42, 4, 236, 24, 5, RGB(LINES[selLine].color)); text(BODY, 160, 6, CENTER, RGB(WHITE), "%s", LINES[selLine].name);
    text(SMALL, 10, 30, LEFT, RGB(MUTE), "Section"); text(SMALL, 157, 30, CENTER, RGB(MUTE), "Sign"); text(SMALL, 206, 30, CENTER, RGB(MUTE), "Signals"); text(SMALL, 280, 30, CENTER, RGB(MUTE), "Track");
    for (int s = 0; s < LINES[selLine].stops - 1; s++) {
        Section *S = &L->sec[s]; int y = 45 + s * 32; bool fast = S->limit > safe_limit(S->cond); rrect(5, y, 310, 30, 5, RGB(PAPER));
        text(SMALL, 10, y + 1, LEFT, RGB(INK), "%s", STATIONS[LINES[selLine].st[s]].name); text(SMALL, 64, y + 14, LEFT, RGB(INK), "to %s", STATIONS[LINES[selLine].st[s + 1]].name); bar(10, y + 19, 48, 6, S->cond / 100, S->blocked ? RGB(RED) : health(S->cond));
        roundel(157, y + 15, 13, LIMITS[S->limit]); if (fast) text(BODY, 176, y + 5, CENTER, RGB(RED), "!"); if (hit(136, y, 44, 30)) { cycle_limit(&g, selLine, s); snd_play(S_CLICK, .5f, 1.2f); }
        if (S->signal) { rect(205, y + 5, 2, 21, RGB(INK)); rect(190, y + 6, 16, 5, RGB(RED)); rect(194, y + 6, 3, 5, RGB(WHITE)); }
        else if (button(184, y + 4, 44, 21, "Build", RGB(TEAL), left) && build_signal(&g, selLine, s)) snd_play(S_BELL, .6f, 1);
        if (button(248, y + 4, 62, 21, S->blocked ? "Clear" : "Relay", S->blocked ? RGB(RED) : RGB(BRASS), left && (S->cond < 99 || S->blocked)) && relay_section(&g, selLine, s)) snd_play(S_CLANK, .7f, 1);
    }
    text(SMALL, 10, 178, LEFT, left ? RGB(INK) : RGB(RED), left ? "Track gang: %d task%s left today" : "Track gang: all done, back tomorrow", left, left == 1 ? "" : "s"); text(SMALL, 10, 189, LEFT, RGB(MUTE), L->crew == 2 ? "The big gang keeps this line smooth" : "The big gang can mind one line");
    if (button(222, 178, 90, 23, L->crew == 2 ? "Here now" : "Send them", L->crew == 2 ? RGB(TEAL) : RGB(INK), true) && L->crew != 2) { gang_send(&g, selLine); snd_play(S_CLANK, .6f, 1); }
}
static bool can_quest(int e) { return g.eng[e].owned && g.eng[e].state != ES_WORKSHOP && g.eng[e].state != ES_BROKEN; }
static const u32 QCOL[N_QTYPES] = {TEAL, 0xB5622F, 0x6B4A86, RED, 0xC9882A, 0xB8860B};
static void tab_quests(void) {
    if (selQuest >= 0 && !g.quest[selQuest].live) selQuest = -1;
    if (selQuest < 0) {
        header("Jobs", "Tap one to see it"); int own = 0, y = 32; for (int e = 0; e < N_ENGINES; e++) own += g.eng[e].owned;
        bool tall = own <= 4; int h = tall ? 42 : 21;
        for (int e = 0; e < N_ENGINES; e++) if (g.eng[e].owned) {
            const Quest *q = &g.quest[e]; bool shop = !can_quest(e); if (tall) rrect(6, y, 308, 39, 6, RGB(PAPER)); else if ((y - 32) / 21 & 1) rect(5, y, 310, 21, RGB(PAPER));
            loco(tall ? 26 : 22, y + (tall ? 25 : 14), e, tall ? 1.3f : .9f, false); text(BODY, tall ? 50 : 40, y + (tall ? 1 : 0), LEFT, RGB(INK), "%s", ENGINES[e].name);
            const char *what = shop ? g.eng[e].state == ES_WORKSHOP ? "In the workshop until later" : "Having a rest. A service will help" : !q->live ? "Job done! A new one in the morning" : quest_title(q);
            if (tall) text(SMALL, 50, y + 20, LEFT, shop ? RGB(RED) : RGB(MUTE), "%s", what); else if (q->live && !shop) text(SMALL, 120, y + 3, LEFT, RGB(MUTE), "%s", what); else text(SMALL, 120, y + 3, LEFT, shop ? RGB(RED) : RGB(MUTE), "%s", shop ? "In the workshop" : "Done! New one tomorrow");
            if (q->live) { int x = tall ? 240 : 252, w = tall ? 68 : 58; rrect(x, y + (tall ? 9 : 2), w, tall ? 21 : 17, 5, RGB(QCOL[q->type])); text(SMALL, x + w / 2, y + (tall ? 12 : 3), CENTER, RGB(WHITE), "%s", qtype_name(q->type));
                if (hit(6, y, 308, h - 1)) { selQuest = e; snd_play(S_CLICK, .5f, 1); return; } }
            y += h;
        }
        return;
    }
    const Quest *q = &g.quest[selQuest]; static const char *const wn[N_WEATHERS] = {"Fair weather", "Golden evening", "Rain: slippery", "Snow: fit a plough", "Fog: fit a lamp", "Leaves: fit brushes"};
    header(quest_title(q), NULL); text_wrap(BODY, 10, 32, 300, 18, RGB(INK), quest_story(q));
    if (q->type == Q_SHUNT) text(SMALL, 10, 70, LEFT, RGB(MUTE), "Yard at %s   %s", STATIONS[LINES[q->line].st[q->from]].name, wn[q->weather]); else text(SMALL, 10, 70, LEFT, RGB(MUTE), "%s to %s   %s", STATIONS[LINES[q->line].st[q->from]].name, STATIONS[LINES[q->line].st[q->to]].name, wn[q->weather]);
    int e = selQuest; bool ok = can_quest(e); rrect(10, 92, 300, 42, 5, RGB(PAPER)); loco(36, 118, e, 1.4f, false); text(BODY, 64, 93, LEFT, RGB(INK), "%s", ENGINES[e].name);
    if (ok) { stars(200, 103, job_stars(e, quest_job(q->type))); bar(64, 119, 124, 8, g.eng[e].useful / 100, health(g.eng[e].useful)); text(SMALL, 193, 115, LEFT, RGB(MUTE), "%d%% useful", (int)g.eng[e].useful); text(SMALL, 304, 95, RIGHT, q->days < 2 ? RGB(RED) : RGB(MUTE), "%d day%s left", q->days, q->days == 1 ? "" : "s"); }
    else text(SMALL, 64, 114, LEFT, RGB(RED), g.eng[e].state == ES_WORKSHOP ? "In the workshop until later today" : "Having a rest. A service will help");
    if (q->type == Q_SHUNT) text(SMALL, 160, 142, CENTER, RGB(MUTE), "Score 70 or more to become a First Rate Engine");
    else {
        int need = kit_for(q->weather); text(SMALL, 10, 143, LEFT, RGB(INK), "On the front");
        for (int i = 0; i < N_KITS; i++) { int x = 84 + i * 57; bool on = ok && g.eng[e].kit == i; if (i == need && need) rrect(x - 2, 136, 57, 27, 6, RGB(RED)); if (button(x, 138, 53, 22, KIT_SHORT[i], on ? RGB(TEAL) : RGB(0xC9B98F), ok)) { engine_fit(&g, e, i); snd_play(S_CLANK, .5f, 1.2f); } }
    }
    if (button(10, 168, 210, 32, "Climb into the cab", RGB(RED), ok)) { start_job(e); look = pan = back = 0; paused = briefing = true; sc = SC_DRIVE; snd_music(false); }
    if (button(228, 168, 82, 32, "Back", RGB(INK), true)) selQuest = -1;
}
static void tab_office(void) {
    header("Director's Office", NULL); text(SMALL, 10, 32, LEFT, RGB(MUTE), "Dame Odette Plume expects, by Friday night:");
    for (int i = 0; i < 2; i++) {
        int v = goal_value(&g, i), t = g.now.target[i], y = 50 + i * 34; rrect(6, y, 308, 31, 5, RGB(PAPER));
        text(BODY, 12, y, LEFT, RGB(INK), "%s", goal_text(g.now.goal[i])); text(BODY, 308, y, RIGHT, v >= t ? RGB(GREEN) : RGB(INK), "%d of %d", v, t); bar(12, y + 20, 296, 6, v < 0 ? 0 : v > t ? 1 : v / (float)t, v >= t ? RGB(GREEN) : RGB(BRASS));
    }
    text(SMALL, 10, 122, LEFT, RGB(INK), "This week   Passengers %d   Cargo %d   Mishaps %d", g.now.pax, g.now.cargo, g.now.incidents);
    static const char *const sn[3] = {"Pause", "Normal", "Fast"}; for (int i = 0; i < 3; i++) if (button(10 + i * 102, 142, 96, 24, sn[i], speed == i ? RGB(TEAL) : RGB(0xC9B98F), true)) speed = i;
    if (button(10, 174, 96, 26, saved > 0 ? saveFailed ? "Not saved!" : "Saved!" : "Save", RGB(INK), true)) save();
    if (button(112, 174, 96, 26, "Options", RGB(INK), true)) { optBack = SC_ISLAND; sc = SC_OPTIONS; }
    if (button(214, 174, 96, 26, "How to play", RGB(BRASS), true)) { introPage = 1; sc = SC_INTRO; }
}
static void bottom_island(void) {
    panel(); static const char *const names[5] = {"Lines", "Engines", "Track", "Jobs", "Office"};
    switch (tab) { case T_LINES: tab_lines(); break; case T_ENGINES: tab_engines(); break; case T_TRACK: tab_track(); break; case T_QUESTS: tab_quests(); break; default: tab_office(); }
    rect(0, 206, 320, 34, RGB(INK));
    for (int i = 0; i < 5; i++) {
        bool on = (int)tab == i; if (on) rrect(i * 64 + 2, 204, 60, 33, 5, RGB(CREAM)); text(SMALL, i * 64 + 32, 215, CENTER, on ? RGB(INK) : RGB(PAPER), "%s", names[i]);
        if (i == T_ENGINES) for (int e = 0; e < N_ENGINES; e++) if (g.eng[e].owned && (g.eng[e].state == ES_BROKEN || g.eng[e].useful < 40)) { circle(i * 64 + 56, 211, 4, RGB(RED)); break; }
        if (i == T_TRACK) for (int k = 0; k < N_LINES * MAX_SEC; k++) if (g.line[k / MAX_SEC].owned && g.line[k / MAX_SEC].sec[k % MAX_SEC].blocked) { circle(i * 64 + 56, 211, 4, RGB(RED)); break; }
        if (sc == SC_ISLAND && hit(i * 64, 206, 64, 34)) { tab = i; selEng = selQuest = -1; snd_play(S_CLICK, .5f, 1); }
    }
    if (kDown & KEY_L) { tab = (tab + 4) % 5; selEng = selQuest = -1; } if (kDown & KEY_R) { tab = (tab + 1) % 5; selEng = selQuest = -1; }
    if (kDown & KEY_X) speed = (speed + 1) % 3;
    if (kDown & KEY_B) selEng = selQuest = -1;
}
// ---------------------------------------------------------------- driving
static bool thick_fog(void) { return d.q.weather == W_FOG && d.kit != KIT_LAMP; }
static void mark_label(char *o, size_t n) {
    if (d.shunt) { snprintf(o, n, "%s", d.coupled ? "Wagons coupled" : "Light engine"); return; }
    if (d.stuck > 0) { snprintf(o, n, "Digging out: %d", (int)d.stuck + 1); return; }
    if (d.rescue && d.stage == R_LIFT) { snprintf(o, n, "%s %d of %d", d.q.story % 3 == 1 ? "Coach" : d.q.story % 3 == 2 && !d.cur ? "Engine" : "Truck", N_STRAYS - d.cur, N_STRAYS); return; }
    if (d.rescue && d.stage == R_COUPLE) { snprintf(o, n, "Couple up in %d m, below 4 mph", (int)fmaxf(0, d.stray[0].s - consist_front(&d)) + 1); return; }
    if (d.boarding >= 0) { snprintf(o, n, "%s", d.rescue ? "Home safe and sound!" : d.q.type == Q_CARGO ? "Unloading..." : "Passengers boarding..."); return; }
    if (d.next < 0) { o[0] = 0; return; }
    const Mark *m = &d.mark[d.next]; int m10 = (int)fabsf(m->s - d.s); if (m10 > 30) m10 = m10 / 10 * 10;
    if (thick_fog() && m10 > 90) { snprintf(o, n, "Thick fog. Steady now"); return; }
    switch (m->type) {
        case M_CRANE: snprintf(o, n, m10 > 60 ? "Derrick in %d m" : "Derrick in %d m, below 4 mph", m10); break;
        case M_SITE: snprintf(o, n, "Stop at the red flag, %d m", m10); break;
        case M_LIMIT: snprintf(o, n, "%d sign in %d m", m->value, m10); break;
        case M_SIGNAL: snprintf(o, n, "Signal %s, %d m", m->clear ? "clear" : "red", m10); break;
        case M_WHISTLE: snprintf(o, n, "Crossing ahead: whistle in %d m", m10); break;
        default: snprintf(o, n, m->s < d.s - 3 ? "%s: %d m too far" : "%s in %d m", STATIONS[m->station].name, m10);
    }
}
static void top_drive(void) {
    if (d.rescue && d.stage == R_LIFT) {
        char a[56]; mark_label(a, sizeof a); float w = text_width(BODY, a); rrect(190 - w / 2, 6, w + 20, 20, 8, RGBA(INK, 200)); text(BODY, 200, 6, CENTER, RGB(CREAM), "%s", a);
        if (d.msgT > 0) { w = text_width(BODY, d.msg); rrect(190 - w / 2, 210, w + 20, 21, 8, RGBA(CREAM, 240)); text(BODY, 200, 210, CENTER, RGB(INK), "%s", d.msg); }
        return;
    }
    // The cab, its dials and its fire are part of the 3D view. Only the lettering is added here, and only while we face the desk.
    char a[56];
    if (fabsf(look) < .03f && back < .03f) {
        static const char *const NAME[3] = {"mph", "steam", "water"}; int val[3] = {(int)(fabsf(d.v) * MPH + .5f), (int)d.pressure, (int)(d.water * 100)};
        for (int i = 0; i < 3; i++) { float x = cab_spot[i][0], y = cab_spot[i][1]; text(SMALL, x, y - 15, CENTER, RGB(MUTE), "%s", NAME[i]); text(SMALL, x, y + (i ? 7 : 9), CENTER, RGB(INK), i == 2 ? "%d%%" : "%d", val[i]); }
        bool low = d.fire < .35f; float x = cab_spot[SPOT_FIRE][0], y = cab_spot[SPOT_FIRE][1] + 12; const char *s = d.choked ? "choked" : low ? "needs coal" : "fire"; float w = text_width(SMALL, s); rrect(x - w / 2 - 5, y, w + 10, 13, 6, RGBA(DARK, 190)); text(SMALL, x, y, CENTER, low && (frame_no / 20) % 2 ? RGB(0xFF9080) : RGB(PAPER), "%s", s);
    }
    mark_label(a, sizeof a);
    if (a[0]) { float w = text_width(BODY, a), x = 200; rrect(x - w / 2 - 10, 20, w + 20, 20, 8, RGBA(INK, 200)); bool red = !d.shunt && d.next >= 0 && d.mark[d.next].type == M_SIGNAL && !d.mark[d.next].clear && d.boarding < 0; text(BODY, x, 20, CENTER, red ? RGB(0xFF9080) : RGB(CREAM), "%s", a); }
    if (d.msgT > 0) { float w = text_width(BODY, d.msg); rrect(200 - w / 2 - 10, 138, w + 20, 21, 8, RGBA(CREAM, 240)); text(BODY, 200, 138, CENTER, RGB(INK), "%s", d.msg); }
}
// ---- the driver's desk: everything here is drawn as something you could take hold of
#define WOODC 0x4B3426
#define STEEL 0x1C2B30
static float mapAmt, cardAmt; // 0 small on the desk, 1 held up to read
static void plate(float x, float y, float w, float h) { // a dark steel plate, screwed to the wood
    rrect(x, y + 1, w, h, 5, RGBA(0, 90)); rrect(x, y, w, h, 5, RGB(STEEL)); for (int i = 0; i < 4; i++) circle(x + (i & 1 ? w - 4 : 4), y + (i & 2 ? h - 4 : 4), 1.3f, RGB(0x6F8086));
}
static void arm(float x, float y, float a, float r, u32 grip) { // a steel lever on a brass boss, a in radians anticlockwise from the right
    float c = cosf(a), q = -sinf(a), gx = x + c * r, gy = y + q * r, hx = x + c * r * .58f, hy = y + q * r * .58f;
    line(x + 1, y + 3, gx + 1, gy + 3, 7, RGBA(0, 90)); line(x, y, gx, gy, 6, RGB(0x7F8C90)); line(x - q, y + c - 2, gx - q, gy + c - 2, 2, RGB(0xD5DDDF));
    line(hx, hy, gx, gy, 11, grip); circle(hx, hy, 5.5f, grip); circle(gx, gy, 7, grip); circle(gx - 2, gy - 2.5f, 2, RGBA(WHITE, 120));
    circle(x, y, 9, RGB(0x8A6026)); circle(x, y, 7.5f, RGB(BRASS)); circle(x, y, 3, RGB(0x8A6026));
}
static void notch(float x, float y, float a, float r0, float r1, float w, u32 c) { line(x + cosf(a) * r0, y - sinf(a) * r0, x + cosf(a) * r1, y - sinf(a) * r1, w, c); }
static float regulator_lever(int x, int y, int w, int h, float v) { // swings up and down in its quadrant
    const float SW = 1.05f; plate(x, y, w, h); float px = x + 12, py = y + 16 + (h - 18) / 2.f, r = fminf(44, (h - 18) / 2.f / .87f - 8);
    if (pressing(x, y, w, h)) { v = (atan2f(py - tp.y, fmaxf(tp.x - px, 6)) + SW) / (2 * SW); v = v < .04f ? 0 : v > .96f ? 1 : v; }
    text(SMALL, x + w / 2, y + 1, CENTER, RGB(PAPER), "Regulator");
    for (int i = 0; i < 12; i++) { float a = -SW + 2 * SW * i / 12, b = a + SW / 6; line(px + cosf(a) * r * .8f, py - sinf(a) * r * .8f, px + cosf(b) * r * .8f, py - sinf(b) * r * .8f, 5, RGB(0x0A181D)); }
    for (int i = 0; i <= 5; i++) notch(px, py, -SW + 2 * SW * i / 5, r - 3, r + 5, 2, i ? RGB(BRASS) : RGB(PAPER));
    arm(px, py, -SW + 2 * SW * v, r, RGB(RED)); return v;
}
static float brake_valve(int x, int y, int w, int h, float v) { // half a turn, from off to hard on
    plate(x, y, w, h); float r = fminf(40, h - 32), px = x + w / 2.f, py = y + 9 + r;
    if (pressing(x, y, w, h)) { float dx = tp.x - px, dy = py - tp.y; v = dy < 0 ? dx > 0 : 1 - atan2f(dy, dx) / 3.14159f; v = v < .05f ? 0 : v > .95f ? 1 : v; }
    for (int i = 0; i <= 8; i++) notch(px, py, 3.14159f * (1 - i / 8.f), r - 9, r + 1, 3, i < 3 ? RGB(GREEN) : i < 6 ? RGB(BRASS) : RGB(RED));
    text(SMALL, x + 7, y + 3, LEFT, RGB(PAPER), "Off"); text(SMALL, x + w - 7, y + 3, RIGHT, RGB(PAPER), "On"); text(SMALL, px, y + h - 14, CENTER, RGB(PAPER), "Brake");
    circle(px, py, 13, RGB(0x8A6026)); circle(px, py, 11.5f, RGB(0xB98A38)); arm(px, py, 3.14159f * (1 - v), r - 2, RGB(TEAL)); return v;
}
static int reverser_lever(int x, int y, int w, int h, int v) { // three notches: back, middle, forward. Returns where it was put
    static float shown; plate(x, y, w, h); float r = fminf(40, h - 32), px = x + w / 2.f, py = y + 9 + r; int to = v;
    if (pressing(x, y, w, h)) { float a = atan2f(fmaxf(py - tp.y, 0), tp.x - px); to = a > 2 ? -1 : a < 1.14f ? 1 : 0; }
    for (int i = -1; i <= 1; i++) { notch(px, py, 1.5708f - i, r - 6, r + 3, 9, RGB(0x0A181D)); }
    text(SMALL, x + 5, y + 2, LEFT, v < 0 ? RGB(BRASS) : RGB(PAPER), "Back"); text(SMALL, x + w - 5, y + 2, RIGHT, v > 0 ? RGB(BRASS) : RGB(PAPER), "Fwd"); text(SMALL, px, y + h - 14, CENTER, RGB(PAPER), "Reverser");
    shown += (v - shown) * .3f; arm(px, py, 1.5708f - shown, r - 2, RGB(BRASS)); return to;
}
static void level_gauge(float x, float y, float r, float v, float low, float high, bool fire) { // red when it needs topping up, and when there is too much
    circle(x, y + 1.5f, r + 3, RGBA(0, 90)); circle(x, y, r + 2.5f, RGB(0x8A6026)); circle(x, y, r + 1.2f, RGB(BRASS)); circle(x, y, r - 1, RGB(CREAM)); v = v < 0 ? 0 : v > 1 ? 1 : v;
    #define GA(q) (3.92699f - 4.71239f * (q))
    for (int i = 0; i < 14; i++) { float a = GA(i / 14.f), b = GA((i + 1) / 14.f), q = r - 3.5f; line(x + cosf(a) * q, y - sinf(a) * q, x + cosf(b) * q, y - sinf(b) * q, r > 15 ? 3.5f : 2.5f, i / 14.f < low || (i + .5f) / 14 > high ? RGB(RED) : fire ? RGB(0xE8963A) : RGB(0x3A8FBF)); }
    if (r > 15) { float iy = y + r * .5f; if (fire) { circle(x, iy + 1, 4, RGB(RED)); tri2(x - 4, iy, x + 4, iy, x + 1, iy - 8, RGB(RED)); circle(x, iy + 2, 2, RGB(0xF2C230)); } else { circle(x, iy + 1, 4, RGB(0x2F7FA0)); tri2(x - 3.8f, iy, x + 3.8f, iy, x, iy - 7, RGB(0x2F7FA0)); } }
    float a = GA(v), c = cosf(a), q = -sinf(a), n = r - 5, t = r > 15 ? 2.2f : 1.5f; tri2(x + c * n, y + q * n, x - q * t, y + c * t, x + q * t, y - c * t, RGB(INK)); circle(x, y, fminf(2.8f, r * .17f), RGB(INK));
}
static void tender_tank(float x, float y, float w, float h, float v, bool coal, bool fill, bool on) { // what is left in the tender, on its wheels
    float hh = h - 7, q = (hh - 4) * (v < 0 ? 0 : v > 1 ? 1 : v), top = y + hh - 2 - q; if ((fill && (frame_no / 20) % 2) || on) rrect(x - 2, y - 2, w + 4, hh + 4, 5, RGB(0xFFD27A));
    for (int i = 0; i < 2; i++) { float cx = x + w * (i ? .76f : .24f); circle(cx, y + h - 5, 5, RGB(0x8A3A30)); circle(cx, y + h - 5, 2, RGB(BRASS)); }
    rrect(x, y, w, hh, 3, v < .2f ? RGB(RED) : RGB(0x8FA0A6)); rect(x + 2, y + 2, w - 4, hh - 4, RGB(0x33454B)); if (q > .5f) rect(x + 2, top, w - 4, q, coal ? RGB(0x14110F) : RGB(0x3A8FBF));
    if (coal) for (int i = 0; i < 4 && q > 3; i++) circle(x + 5 + (w - 10) * i / 3, top + 1, 3, RGB(i & 1 ? 0x2C2623 : 0x14110F)); else if (q > 2) rect(x + 2, top, w - 4, 1.5f, RGB(0xBFE4F2));
    if (on) for (int i = 0; i < 3; i++) { float t = fmodf(T * 2 + i / 3.f, 1), px = x + w * (.35f + .15f * i), py = y - 4 + t * (top - y + 2); if (coal) circle(px, py, 2.2f, RGB(0x4A403A)); else rect(px - 1, py, 2, 5, RGB(0xBFE4F2)); }
}
typedef struct { bool tap, hold, fill; } Feed;
// One supply: the tender, the gauge it feeds, and the button that moves some across.
static Feed supply(int x, int y, int w, int h, bool coal, float have, float level, float low, bool canFill, bool filling) {
    Feed r = {0}; bool wide = h < 50, fill = canFill && have < .985f; int tw = wide ? 28 : 40, th = wide ? h - 8 : h - 36, bx = wide ? x + tw + 7 : x + 4, by = wide ? y + 3 : y + h - 27, bw = wide ? w - tw - 40 : w - 8, bh = wide ? h - 9 : 21; float gr = wide ? fminf(11, h / 2.f - 5) : fminf(18, (h - 38) / 2.f), gx = x + w - gr - 6, gy = wide ? y + h / 2.f - 1 : y + 5 + gr;
    tender_tank(x + 4, y + 4, tw, th, have, coal, fill, filling); level_gauge(gx, gy, gr, level, low, coal ? FIRE_HIGH : WATER_HIGH, coal);
    if (!wide) { float ax = x + tw + 6, ex = gx - gr - 5, ay = gy; tri2(ex, ay, ex - 5, ay - 4, ex - 5, ay + 4, RGB(BRASS)); if (ex - 5 > ax) rect(ax, ay - 1, ex - 5 - ax, 2, RGB(BRASS)); }
    bool ready = have > .001f, need = level < low && ready; u32 col = coal ? 0x7A4A32 : 0x2F7FA0; if (need && (frame_no / 20) % 2) rrect(bx - 2, by - 2, bw + 4, bh + 6, 7, RGB(0xFFD27A));
    r.tap = button(bx, by, bw, bh, wide ? (coal ? "Coal" : "Water") : coal ? "Coal  (Y)" : "Water  (X)", RGB(col), ready); r.hold = pressing(bx, by, bw, bh);
    if (fill || filling) { float cx = x + 4 + tw / 2.f, cy = y + 4 + (th - 7) / 2.f - 7; rrect(cx - 13, cy, 26, 14, 4, RGB(filling ? GREEN : BRASS)); text(SMALL, cx, cy, CENTER, filling ? RGB(WHITE) : RGB(INK), "%s", filling ? "Stop" : "Fill"); }
    r.fill = (fill || filling) && hit(x, y, tw + 6, wide ? h : th + 6); return r;
}
static bool whistle_cord(int x, int y, int w, int h) { // pull it down and hold
    static float pull; bool p = pressing(x, y, w, h), on = p || kHeld & KEY_A; float cx = x + w / 2.f, rest = h * .42f, want = p ? fmaxf(12, fminf(h - rest - 34, tp.y - y - rest - 10)) : on ? 18 : 0; pull += (want - pull) * .4f;
    float sway = on ? 0 : sinf(T * 2.1f) * 1.5f, hy = y + rest + pull; line(cx + 1, y + 8, cx + sway + 1, hy, 3, RGBA(0, 80)); line(cx, y + 6, cx + sway, hy, 2.5f, RGB(0xD8CDB0)); for (float q = y + 12; q < hy - 3; q += 6) line(cx - 1.2f, q + 1, cx + 1.2f, q - 1, 1, RGB(0x9A8E70));
    circle(cx, y + 6, 6, RGB(0x8A6026)); circle(cx, y + 6, 4.5f, RGB(BRASS)); circle(cx, y + 6, 2, RGB(STEEL)); cx += sway;
    circle(cx, hy, 3.5f, RGB(BRASS)); rrect(cx - 6, hy + 3, 14, 27, 6, RGBA(0, 80)); rrect(cx - 7, hy + 1, 14, 27, 6, RGB(RED)); rrect(cx - 4, hy + 4, 3, 19, 1.5f, RGBA(WHITE, 90)); rect(cx - 7, hy + 9, 14, 1.5f, RGB(BRASS)); rect(cx - 7, hy + 20, 14, 1.5f, RGB(BRASS));
    text(SMALL, x + w / 2, y + h - 14, CENTER, RGB(PAPER), "Whistle"); return on;
}
static bool steam_valve(int x, int y, int w, int h) { // press and hold to let steam off. The ring round it is the pressure
    bool p = pressing(x, y, w, h), high = d.pressure > P_HIGH || d.flooded; float cx = x + w / 2.f, cy = y + 21, r = 18; circle(cx, cy + 1.5f, r + 2, RGBA(0, 90)); circle(cx, cy, r + 2, high && (frame_no / 12) % 2 ? RGB(0xFFD27A) : RGB(0x8A6026)); circle(cx, cy, r + .5f, RGB(STEEL));
    for (int i = 0; i < 18; i++) { float a = 3.92699f - 4.71239f * i / 18, b = 3.92699f - 4.71239f * (i + 1) / 18, v = i / 18.f; bool on = v < d.pressure / P_MAX, red = v >= P_HIGH / P_MAX - .02f; line(cx + cosf(a) * 15, cy - sinf(a) * 15, cx + cosf(b) * 15, cy - sinf(b) * 15, 4, on ? red ? RGB(RED) : RGB(0x7CC07E) : red ? RGB(0x6A2A24) : RGB(0x35464C)); }
    circle(cx, cy + (p ? 0 : 1.5f), 11, RGB(0x7A241A)); circle(cx, cy - (p ? 0 : 1), 11, RGB(RED)); circle(cx - 3, cy - 4 - (p ? 0 : 1), 3, RGBA(WHITE, 110));
    text(SMALL, cx, y + h - 14, CENTER, d.flooded ? RGB(0xFFD27A) : RGB(PAPER), d.flooded ? "Drain" : "Steam"); return p;
}
static void points_lever(int x, int y, int i) { // a yard points lever: upright for straight on, over for the turn
    static float lean[2]; bool on = d.points[i]; lean[i] += ((on ? 1 : 0) - lean[i]) * .3f; plate(x, y, 44, 54); rrect(x + 12, y + 28, 20, 6, 3, RGB(0x0A181D));
    arm(x + 15 + 3 * lean[i], y + 31, 1.5708f - .95f * lean[i], 21, on ? RGB(BRASS) : RGB(TEAL)); text(SMALL, x + 22, y + 40, CENTER, on ? RGB(BRASS) : RGB(PAPER), i ? "B" : "A");
    if (hit(x, y, 44, 54) && drive_toggle_points(&d, i)) snd_play(S_CLANK, .6f, 1.3f);
}
static void bull_clip(float x, float y, float k) { // holds the job card; y is the top edge of the card
    for (int i = -1; i <= 1; i += 2) { circle(x + i * 5 * k, y - 7 * k, 4.5f * k, RGB(0xB9C4C8)); circle(x + i * 5 * k, y - 7 * k, 2.5f * k, RGB(WOODC)); } tri2(x - 16 * k, y + 7 * k, x + 16 * k, y + 7 * k, x + 9 * k, y - 4 * k, RGB(0x59666B)); tri2(x - 16 * k, y + 7 * k, x + 9 * k, y - 4 * k, x - 9 * k, y - 4 * k, RGB(0x59666B));
    rrect(x - 18 * k, y + 4 * k, 36 * k, 5 * k, 2 * k, RGB(0x37444A)); line(x - 9 * k, y - 3 * k, x + 9 * k, y - 3 * k, 1.5f * k, RGB(0xB9C4C8));
}
static void lined(float x, float y, float w, float h, float from, float lead) { // ruled card
    rrect(x + 1, y + 2, w, h, 3, RGBA(0, 90)); rrect(x, y, w, h, 3, RGB(0xFBF5E4)); rect(x, y + from - lead, w, 1, RGB(0xE59A90)); for (float q = from; q < h - 3; q += lead) rect(x + 1, y + q, w - 2, 1, RGB(0xBFD3DC));
}
static void map_paper(float m) { // the map, folded or part way open: panels lean alternately to and from the light
    float x = 8 - 4 * m, y = 7 - 3 * m, w = 100 + 212 * m, h = 50 + 44 * m, n = m > .5f ? 6 : 4; rrect(x + 1, y + 2, w, h, 3, RGBA(0, 90));
    for (int i = 0; i < n; i++) rect(x + w * i / n, y, w / n + .5f, h, i & 1 ? RGB(0xE3D6B4) : RGB(0xF1E7CB)); if (m > .5f) rect(x, y + h / 2, w, 1, RGBA(0x8A7A58, 70));
    if (m > 0) return;
    // The cover: the line it shows, in its own colour
    static const int Y[5] = {40, 33, 37, 29, 34}; const LineDef *L = &LINES[d.q.line]; rect(x, y, w, 17, RGB(TEAL)); text(SMALL, x + w / 2, y + 1, CENTER, RGB(CREAM), "%s", L->name);
    for (int i = 0; i < 4; i++) line(18 + i * 20, Y[i] + 8, 38 + i * 20, Y[i + 1] + 8, 3, RGB(L->color)); for (int i = 0; i < 5; i++) { circle(18 + i * 20, Y[i] + 8, 3.5f, RGB(INK)); circle(18 + i * 20, Y[i] + 8, 2, RGB(WHITE)); }
    for (int i = 1; i < 4; i++) rect(x + w * i / 4, y, 1, h, RGBA(0x6A5A3C, 60)); tri2(x + w, y + h, x + w - 11, y + h, x + w, y + h - 11, RGB(WOODC)); tri2(x + w - 11, y + h, x + w, y + h - 11, x + w - 11, y + h - 11, RGB(0xCFC09A)); // a turned-up corner
}
static void whole_line(void) { // along the foot of the open map: the full trip, and how far we have come
    float k = 284 / d.len; rect(18, 84, 284, 3, RGB(LINES[d.q.line].color));
    for (int i = 0; i < d.nm; i++) if (d.mark[i].type == M_STATION) { float x = 18 + d.mark[i].s * k; circle(x, 85.5f, 4.5f, RGB(INK)); circle(x, 85.5f, 3, d.mark[i].value ? d.mark[i].done ? RGB(GREEN) : RGB(WHITE) : RGB(0xA9A084)); }
    float x = 18 + d.s * k; tri2(x + 5, 85.5f, x - 5, 80, x - 5, 91, RGB(RED));
}
static void route_strip(void) {
    float s0 = d.s - 60, k = 292 / 900.0f; rect(12, 46, 296, 3, RGB(INK));
    for (int i = 0; i < d.nf; i++) {
        const Feat *f = &d.feat[i]; float a = 14 + (f->s0 - s0) * k, b = 14 + (f->s1 - s0) * k; if (b < 16 || a > 304) continue; if (a < 14) a = 14; if (b > 306) b = 306;
        if (f->type == FT_TUNNEL) rrect(a, 41, b - a, 12, 4, RGB(0x6E6256));
        else if (f->type == FT_BRIDGE) { rect(a, 49, b - a, 5, RGB(0x4BB0CE)); rect(a, 42, 2, 8, RGB(INK)); rect(b - 2, 42, 2, 8, RGB(INK)); rect(a, 42, b - a, 1.5f, RGB(INK)); }
        else { float m = (a + b) / 2; line(m - 4, 43, m + 4, 52, 2.5f, RGB(RED)); line(m - 4, 52, m + 4, 43, 2.5f, RGB(RED)); }
    }
    for (int i = 0; i < d.nd; i++) if (!d.drift[i].done) { float x = 14 + (d.drift[i].s - s0) * k; if (x > 12 && x < 300) { circle(x + 2, 44, 5, RGB(0x8FB4CC)); circle(x + 2, 44, 4, RGB(WHITE)); circle(x + 6, 45, 3, RGB(WHITE)); } }
    for (int i = 0; i < d.nm; i++) {
        const Mark *m = &d.mark[i]; float x = 14 + (m->s - s0) * k; if (x < 14 || x > 304) continue;
        if (m->type == M_CRANE || m->type == M_SITE) { if (m->done) continue; rect(x - .5f, 22, 1.5f, 25, RGB(INK)); if (m->type == M_SITE) tri2(x + 1, 22, x + 1, 33, x + 12, 27.5f, RGB(RED)); else { line(x, 34, x + 13, 21, 3, RGB(BRASS)); line(x + 13, 21, x + 13, 30, 1, RGB(INK)); circle(x + 13, 31, 2, RGB(RED)); } continue; }
        if (m->type == M_LIMIT) roundel(x, 31, 9.5f, m->value);
        else if (m->type == M_SIGNAL) { rect(x - 1, 14, 2, 33, RGB(INK)); circle(x, 14, 5.5f, m->clear ? RGB(GREEN) : RGB(RED)); }
        else if (m->type == M_WHISTLE) { rect(x - 6, 22, 12, 13, RGB(BRASS)); text(SMALL, x, 21, CENTER, RGB(INK), "W"); rect(x - .5f, 34, 1, 13, RGB(INK)); }
        else { rrect(x - 26, 42, 28, 9, 3, m->value || !i ? RGB(TEAL) : RGB(0xA9A084)); float w = text_width(SMALL, STATIONS[m->station].name), tx = x - w / 2; if (tx < 10) tx = 10; if (tx + w > 310) tx = 310 - w; text(SMALL, tx, 54, LEFT, RGB(INK), "%s", STATIONS[m->station].name); }
    }
    if (thick_fog()) { rrect(14 + 150 * k, 9, 298 - 150 * k, 62, 6, RGBA(0xC9D2D3, 245)); text(SMALL, 200, 32, CENTER, RGB(MUTE), "Fog. A lamp would help"); }
    float x = 14 + 60 * k; tri2(x + 6, 47.5f, x - 6, 41, x - 6, 54, RGB(RED));
    whole_line();
}
static void yard_strip(void) {
    static const u32 wc[4] = {0xC8483C, 0x3A7FC4, 0xEDB52F, 0x4A9A55}; float k = 1.32f, x0 = 120;
    #define PX(s) (x0 + ((s) - YARD0) * k)
    float ry[3] = {78, 50, 22}; int cur = drive_siding(&d); float clr = PX(YARD0 + YARD_CLEAR);
    for (int i = 0; i < 3; i++) { float bx = i == 0 ? PX(YARD0) : PX(YARD0 + P2_AT); u32 c = i == cur ? RGB(TEAL) : RGB(0xA9A084); if (i < 2) line(bx, 22, bx + 20, ry[i], i == cur ? 4 : 2.5f, c); line(i < 2 ? bx + 20 : PX(YARD0), ry[i], PX(YARD0 + YARD_END), ry[i], i == cur ? 4 : 2.5f, c); rect(PX(YARD0 + YARD_END), ry[i] - 6, 3, 12, RGB(RED)); rect(clr, ry[i] - 7, 1, 14, RGB(MUTE)); }
    line(6, 22, PX(YARD0), 22, 4, RGB(TEAL));
    float bend = cur < 2 ? (cur ? P2_AT : 0) + 15 : 1e9f;
    for (int i = 0; i < d.nw; i++) { const Wagon *w = &d.wag[i]; if (w->siding < 0) continue; float x = PX(w->s), y = ry[w->siding]; rrect(x + 1, y - 6, WAGON_LEN * k - 2, 12, 2, RGB(wc[w->color])); if (w->want) { text(SMALL, x + 6, y - 7, CENTER, RGB(w->color == 2 ? INK : WHITE), "%d", w->want); if (w->want - 1 == w->siding) star(x + 7, y - 11, 5, RGB(GREEN)); } }
    #define YY(s) ((s) - YARD0 > bend ? ry[cur] : (s) - YARD0 > bend - 15 ? 22 + (ry[cur] - 22) * ((s) - YARD0 - bend + 15) / 15 : 22)
    for (int i = 0; i < d.coupled; i++) { const Wagon *w = &d.wag[d.order[i]]; float s = d.s + i * WAGON_LEN, x = PX(s), y = YY(s + 4); if (x < 6) continue; rrect(x + 1, y - 6, WAGON_LEN * k - 2, 12, 2, RGB(wc[w->color])); if (i >= d.keep) rect(x + 1, y + 7, WAGON_LEN * k - 2, 2, RGB(RED)); if (w->want) text(SMALL, x + 6, y - 7, CENTER, RGB(w->color == 2 ? INK : WHITE), "%d", w->want); }
    float ex = PX(d.s) - 11; if (ex < 16) ex = 16; loco(ex, YY(d.s - 5) + 3, d.engine, .9f, false);
    for (int i = 0; i < 2; i++) text(SMALL, 14, 50 + i * 15, LEFT, d.points[i] ? RGB(0xA8641C) : RGB(INK), "%s: %s", i ? "B" : "A", d.points[i] ? "turn off" : "straight on");
    text(SMALL, PX(YARD0) - 3, 5, CENTER, RGB(INK), "A"); text(SMALL, PX(YARD0 + P2_AT), 5, CENTER, RGB(INK), "B"); for (int i = 0; i < 3; i++) text(SMALL, 308, ry[i] - 7, CENTER, RGB(INK), "%d", i + 1);
}
// What the player should be doing right now, in one line.
static void objective(char *o, size_t n) {
    if (d.shunt) {
        int all = 0, done = 0; for (int i = 0; i < d.nw; i++) if (d.wag[i].want) { all++; done += d.wag[i].siding == d.wag[i].want - 1; }
        if (done == all) snprintf(o, n, "All sorted! Back up past points A"); else snprintf(o, n, "Numbered wagons in place: %d of %d", done, all);
        return;
    }
    if (d.rescue && d.stage < R_HOME) {
        int up = 0; for (int i = 0; i < N_STRAYS; i++) up += d.stray[i].on;
        static const char *const what[4] = {"Fetch Derrick: couple up gently", "Push Derrick to the red flag", "", "Couple up to the rescued train"};
        if (d.stage == R_LIFT) snprintf(o, n, "Lift them back on: %d of %d done", up, N_STRAYS); else snprintf(o, n, "%s", what[d.stage]); return;
    }
    int all = 0, at = 0, next = -1; for (int i = 1; i < d.nm; i++) if (d.mark[i].type == M_STATION && d.mark[i].value) { all++; if (!d.mark[i].done && next < 0) { next = i; at = all; } }
    if (next < 0) { snprintf(o, n, "Job complete"); return; }
    const char *to = STATIONS[d.mark[next].station].name;
    if (all > 1) snprintf(o, n, "Stop at %s  (%d of %d)", to, at, all); else snprintf(o, n, d.rescue ? "Take everyone home to %s" : d.q.type == Q_CARGO ? "Deliver to %s, no stops" : "Non-stop to %s", to);
}
static void quest_card(bool peek) { // an index card, held up close. peek: only while it is pressed, so no buttons
    static bool sure; if (briefing || peek) sure = false;
    char o[64]; objective(o, sizeof o); rect(0, 0, 320, 240, RGB(WOODC)); for (int i = 1; i < 6; i++) rect(0, i * 40, 320, 1, RGB(0x35241A)); lined(15, 18, 290, 170, 77, 18); bull_clip(160, 18, 1.2f); rrect(23, 25, 72, 19, 6, RGB(QCOL[d.q.type])); text(SMALL, 59, 27, CENTER, RGB(WHITE), "%s", qtype_name(d.q.type));
    text(SMALL, 297, 27, RIGHT, RGB(MUTE), "%s", ENGINES[d.engine].name); text(TITLE, 23, 46, LEFT, RGB(INK), "%s", quest_title(&d.q));
    text_wrap(BODY, 23, 78, 274, 18, RGB(INK), quest_story(&d.q)); rrect(20, 116, 280, 20, 4, RGB(0xF7E3A6)); tri2(26, 120, 26, 132, 34, 126, RGB(RED)); text(BODY, 40, 114, LEFT, RGB(INK), "%s", o);
    int left = d.par - d.time; text(SMALL, 23, 137, LEFT, RGB(MUTE), left >= 0 ? "Time in hand %d:%02d" : "Running late by %d:%02d", abs(left) / 60, abs(left) % 60); const char *hp = quest_helps(&g, d.q.type); if (hp) text(SMALL, 297, 137, RIGHT, RGB(TEAL), "Helps unlock %s", hp);
    int need = kit_for(d.q.weather); if (need && d.kit != need && !d.shunt) text(SMALL, 23, 155, LEFT, RGB(RED), "%s ahead, and nothing fitted for it!", weather_name(d.q.weather)); else text(SMALL, 23, 155, LEFT, RGB(MUTE), "Score 70 or more for a First Rate Engine.");
    if (!peek && !briefing && kDown & KEY_SELECT) { testBack = SC_DRIVE; sc = SC_TEST; return; }
    if (peek) { text(SMALL, 160, 206, CENTER, RGB(PAPER), "Let go to put it back. START to pause or stop."); return; }
    if (sure) { // Stopping costs nothing. The buttons swap sides, so a double tap keeps you driving.
        rect(16, 137, 288, 49, RGB(0xFBF5E4)); text(BODY, 160, 141, CENTER, RGB(INK), "Stop this job for now?"); text(SMALL, 160, 162, CENTER, RGB(MUTE), "It will wait for you to have another go.");
        if (button(15, 196, 104, 36, "Stop", RGB(RED), true)) { sure = paused = false; sc = SC_ISLAND; tab = T_QUESTS; }
        if (button(127, 196, 178, 36, "Keep driving", RGB(TEAL), true) || kDown & KEY_A) sure = paused = false;
        return;
    }
    if (button(15, 196, briefing ? 290 : 178, 36, briefing ? "Start the job" : "Carry on", RGB(TEAL), true) || (kDown & KEY_A)) paused = briefing = false;
    if (!briefing && button(201, 196, 104, 36, "Stop...", RGB(0x35545C), true)) sure = true;
}
// The crane from behind: what you see here is what the hook does.
static void crane_view(void) {
    const Stray *v = &d.stray[d.cur]; bool full = d.load >= 0; float k = 12.5f, cx = 160, gy = 112; 
    #define CX(l) (cx + (l) * k)
    #define CY(h) (gy - (h) * k)
    rrect(4, 4, 312, 122, 6, RGB(0xBFE0EA)); rect(4, CY(-.45f), 312, 126 - CY(-.45f) - 4, RGB(0x7DB04A)); rrect(4, 118, 312, 8, 4, RGB(0x7DB04A)); rect(CX(-2.2f), gy, 4.4f * k, 6, RGB(0x9C9287));
    if (full) { rrect(CX(-1.5f), gy - 5, 3 * k, 6, 2, RGB(0x7CE07A)); } for (int i = -1; i <= 1; i += 2) rect(CX(i * .75f) - 2, gy - 3, 4, 5, RGB(INK));
    float hx = CX(d.hx + d.sway), hy = CY(d.hy);
    // the load, seen end on and leaning
    static const u32 wc[6] = {0xC8483C, 0x3A7FC4, 0xEDB52F, 0x4A9A55, 0x2F6FA8, 0x3F86C6}; float a = -v->tilt, c = cosf(a), q = sinf(a), ox = CX(v->lat), oy = CY(v->h), W = 1.25f * k, H = 2.9f * k, B = .8f * k;
    #define QX(x, y) ox + (x) * c + (y) * q, oy + (x) * q - (y) * c
    for (int i = -1; i <= 1; i += 2) circle(QX(i * .75f * k, .42f * k), .45f * k, RGB(INK));
    tri2(QX(-W, B), QX(W, B), QX(W, H), RGB(wc[v->kind])); tri2(QX(-W, B), QX(W, H), QX(-W, H), RGB(wc[v->kind])); line(QX(-W, B), QX(W, B), 3, RGB(INK)); line(QX(-W, H), QX(W, H), 3, RGB(INK)); circle(QX(0, 1.8f * k), 5, RGB(CREAM)); circle(QX(-1.6f, 1.9f * k), 1, RGB(INK)); circle(QX(1.6f, 1.9f * k), 1, RGB(INK)); line(QX(-1.8f, 1.6f * k), QX(1.8f, 1.6f * k), 1.2f, RGB(INK));
    line(CX(d.hx), 4, hx, hy, 2, RGB(INK)); if (full) { line(hx, hy, QX(-W, H), 1.5f, RGB(BRASS)); line(hx, hy, QX(W, H), 1.5f, RGB(BRASS)); }
    bool ready = crane_can_hook(&d); circle(hx, hy, 6, ready && (frame_no / 10) % 2 ? RGB(GREEN) : RGB(RED)); circle(hx, hy + 6, 4, RGB(INK)); circle(hx, hy + 5, 2, RGB(0xBFE0EA));
    if (!full && !ready && fabsf(d.hx - v->lat) > .7f) { float x = CX(v->lat), y = oy - H - 16 + sinf(T * 5) * 3; tri2(x - 7, y - 8, x + 7, y - 8, x, y + 2, RGB(BRASS)); }
    #undef CX
    #undef CY
    #undef QX
}
static void bottom_crane(float dt) {
    if (paused) { quest_card(false); return; }
    crane_view(); bool l, r, u, dn; if (button(270, 8, 42, 20, "Job", RGB(INK), true)) paused = true;
    text(SMALL, 74, 130, CENTER, RGB(PAPER), "Swing"); text(SMALL, 178, 130, CENTER, RGB(PAPER), "Hook");
    button(8, 146, 64, 86, "<", RGB(TEAL), true); button(78, 146, 64, 86, ">", RGB(TEAL), true); button(150, 146, 58, 41, "Up", RGB(0x35545C), true); button(150, 191, 58, 41, "Down", RGB(0x35545C), true);
    l = pressing(8, 146, 64, 86) || kHeld & KEY_DLEFT; r = pressing(78, 146, 64, 86) || kHeld & KEY_DRIGHT; u = pressing(150, 146, 58, 41) || kHeld & KEY_DUP; dn = pressing(150, 191, 58, 41) || kHeld & KEY_DDOWN;
    d.craneX = l == r ? stick_x : r ? 1 : -1; d.craneY = u == dn ? 0 : u ? 1 : -1; bool full = d.load >= 0;
    if (button(216, 146, 96, 86, full ? "Set it down" : "Hook on  (A)", crane_can_hook(&d) ? RGB(GREEN) : RGB(RED), !full) || (kDown & KEY_A && !full)) d.craneHook = true;
    if (full) text(SMALL, 264, 208, CENTER, RGB(INK), "on the rails");
    int load = d.load, on = d.stray[0].on + d.stray[1].on; look = back = 0; pan *= .9f; snd_whistle(false);
    for (int i = 0; i < 2; i++) drive_step(&d, dt / 2);
    if (d.load >= 0 && load < 0) snd_play(S_CLANK, .8f, 1.2f); if (d.bumped) snd_play(S_CLANK, 1, .7f); if (d.stray[0].on + d.stray[1].on > on) snd_play(S_BELL, .9f, 1.2f);
}
static void bottom_drive(float dt) {
    static float bk; if (d.time < .02f) { bk = d.brake; mapAmt = cardAmt = 0; }
    if (kDown & KEY_START) { paused = !paused; briefing = false; }
    if (d.rescue && d.stage == R_LIFT) { bottom_crane(dt); return; }
    if (paused) { quest_card(false); snd_whistle(false); return; }
    // The map and the job card grow while they are pressed and shrink when let go. Reading the card holds the train still.
    bool look2 = pressing(4, 2, 108, 60) || (kHeld & KEY_SELECT && !d.shunt), read = pressing(206, 0, 114, 66);
    mapAmt += look2 ? dt * 8 : -dt * 8; mapAmt = mapAmt < 0 ? 0 : mapAmt > 1 ? 1 : mapAmt; cardAmt += read ? dt * 8 : -dt * 8; cardAmt = cardAmt < 0 ? 0 : cardAmt > 1 ? 1 : cardAmt;
    if (cardAmt == 1) { quest_card(true); snd_whistle(false); return; }
    const int y = 66, h = 170;
    rect(0, 0, 320, 240, RGB(WOODC)); for (int i = 1; i < 6; i++) { rect(0, i * 40, 320, 1, RGB(0x35241A)); rect(0, i * 40 + 1, 320, 1, RGB(0x5E4432)); for (int j = 0; j < 3; j++) rect((i * 97 + j * 131) % 250, i * 40 - 11 - j * 9, 60, 1, RGBA(0x2A1B12, 90)); }
    char ob[64]; objective(ob, sizeof ob);
    if (d.shunt) for (int i = 0; i < 2; i++) points_lever(113 + i * 48, 7, i);
    else {
        const char *n = ENGINES[d.engine].name; float w = text_width(BODY, n) + 16, x = 160 - w / 2; rrect(x, 23, w, 24, 4, RGBA(0, 90)); rrect(x, 21, w, 24, 4, RGB(BRASS)); rrect(x + 1.5f, 22.5f, w - 3, 21, 3, RGB(d.paint[0])); // the engine's nameplate
        u32 c = d.paint[0]; bool pale = ((c >> 16 & 255) * 3 + (c >> 8 & 255) * 6 + (c & 255)) / 10 > 150; text(BODY, 160, 22, CENTER, pale ? RGB(INK) : RGB(CREAM), "%s", n);
    }
    lined(212, 11, 100, 51, 30, 14); { char *k = strstr(ob, "  ("); if (k) { *k = '\n'; memmove(k + 1, k + 2, strlen(k + 2) + 1); } } text_wrap(SMALL, 218, 15, 90, 14, RGB(INK), ob); bull_clip(262, 11, .55f); if (mapAmt == 0) map_paper(0);
    d.regulator = regulator_lever(4, y, 68, h, d.regulator); int hh = (h - 4) / 2;
    bk = brake_valve(76, y, 98, hh, bk);
    if (kDown & KEY_DUP) d.regulator = fminf(1, d.regulator + .1f);
    if (kDown & KEY_DDOWN) d.regulator = fmaxf(0, d.regulator - .1f);
    // B is a gentle service brake while held; the lever can go further in an emergency.
    if (kHeld & KEY_B) { bk = fmaxf(bk, fminf(.55f, bk + dt * .8f)); d.regulator = fmaxf(0, d.regulator - dt * 3); } else if (kUp & KEY_B) bk = 0;
    if (d.regulator > .02f && !(kHeld & KEY_B) && kDown & KEY_DUP) bk = 0;
    d.brake = bk;
    if (d.regulator > .15f && d.brake > .4f && fabsf(d.v) < .1f && d.msgT <= 0 && d.boarding < 0) { snprintf(d.msg, sizeof d.msg, "Let the brake off!"); d.msgT = 1; }
    bool still = fabsf(d.v) < .3f;
    if (kDown & KEY_DRIGHT && still) d.reverser = d.reverser < 1 ? d.reverser + 1 : 1;
    if (kDown & KEY_DLEFT && still) d.reverser = d.reverser > -1 ? d.reverser - 1 : -1;
    int gear = reverser_lever(76, y + hh + 4, 98, hh, d.reverser);
    if (gear != d.reverser) { if (still) { d.reverser = gear; snd_play(S_CLANK, .4f, 1.5f); } else if (d.msgT <= 0) { snprintf(d.msg, sizeof d.msg, "Stop before moving the reverser"); d.msgT = 3; } }
    // Fire and water: a gauge each, and the button that tops it up.
    int bx = 178, bw = 98, n = d.shunt ? 4 : 2, bh = h / n; bool can = drive_can_fill(&d); plate(bx, y, bw, bh * 2 - (d.shunt ? 2 : 0));
    Feed c = supply(bx, y, bw, bh, true, d.coal / d.coalMax, fmaxf(d.fire, d.choke > .1f ? .9f + .1f * d.choke : 0), .35f, can, d.fillCoal), wa = supply(bx, y + bh - 1, bw, bh, false, d.tank / d.tankMax, d.water, .25f, can, d.fillWater);
    if (c.fill) { d.fillCoal = !d.fillCoal; snd_play(S_CLANK, .5f, 1.2f); } if (wa.fill) { d.fillWater = !d.fillWater; snd_play(S_CLANK, .5f, 1.5f); }
    if ((c.tap || kDown & KEY_Y) && drive_shovel(&d)) snd_play(S_COAL, .7f, 1);
    d.injector = wa.hold || kHeld & KEY_X; static float pour; if (d.fillCoal && T - pour > .45f) { pour = T; snd_play(S_COAL, .5f, .8f); }
    if (opt.fireman) { if (d.fire < .65f && d.coal >= 1) drive_shovel(&d); if (d.water < .5f && d.tank > 0) d.injector = true; if (can) { d.fillCoal |= d.coal < d.coalMax * .98f; d.fillWater |= d.tank < d.tankMax * .98f; } } // the helper keeps steam up and the tender full
    d.whistle = whistle_cord(278, y, 40, 108); snd_whistle(d.whistle);
    d.vent = steam_valve(278, y + 112, 40, 58) || kHeld & KEY_VENT; if (opt.fireman && (d.pressure > P_HIGH + 4 || d.flooded)) d.vent = true; static float hiss; if (d.plume > .3f && T - hiss > .11f) { hiss = T; snd_play(S_CHUFF, .35f * d.plume, 2.4f); }
    if (d.shunt) {
        int ky = y + 1 + bh * 2; if (button(bx, ky, 30, bh - 6, "-", RGB(INK), d.keep > 0)) d.keep--;
        if (button(bx + 68, ky, 30, bh - 6, "+", RGB(INK), d.keep < d.coupled)) d.keep++;
        text(SMALL, bx + 49, ky + bh / 2 - 9, CENTER, RGB(PAPER), "keep %d", d.keep);
        if (button(bx, ky + bh, bw, bh - 6, "Uncouple", RGB(RED), d.coupled > d.keep) || kDown & KEY_SELECT) { int c = d.coupled; drive_uncouple(&d); if (d.coupled != c) snd_play(S_CLANK, .8f, 1); }
    }
    // Whatever is being looked at goes on top.
    if (mapAmt > 0) { map_paper(mapAmt); if (mapAmt == 1) { if (d.shunt) yard_strip(); else route_strip(); } }
    if (cardAmt > 0) { float m = cardAmt; lined(212 - 197 * m, 11 + 7 * m, 100 + 190 * m, 51 + 119 * m, 30 + 47 * m, 14 + 4 * m); bull_clip(262 - 102 * m, 11 + 7 * m, .55f + .65f * m); }
    static float side = -1; bool l = kHeld & KEY_L, r = kHeld & KEY_R, turn = l && r; if (l != r) side = l ? -1 : 1;
    float want = turn || (l || r) ? side : 0; back += ((turn ? 1 : 0) - back) * fminf(1, dt * 8); if (fabsf(back - turn) < .01f) back = turn; look += (want - look) * fminf(1, dt * 9); if (fabsf(look - want) < .01f) look = want;
    float pw = stick_x * .7f; pan += (pw - pan) * fminf(1, dt * 7);
    Rescue stage = d.stage; int puffs = d.puffs, coupled = d.coupled, board = d.boarding; float worst = 0; for (int i = 0; i < N_FAULTS; i++) if (i != F_SPEED) worst += d.fault[i];
    for (int i = 0; i < 2 * DEV_SPEED; i++) drive_step(&d, dt / 2);
    test_step(dt);
    if (d.puffs != puffs && (d.regulator > .02f || d.slip > 0)) snd_play(S_CHUFF, .3f + .6f * d.regulator, .85f + fabsf(d.v) * .015f);
    if (d.puffs != puffs && d.regulator > .02f && drive_in_tunnel(&d, d.s)) snd_play(S_CHUFF, .35f, .6f); // echo
    static float puffed; if (d.spray > 0 && T - puffed > .3f) { puffed = T; snd_play(S_COAL, .5f, .7f); }
    if (d.coupled != coupled || d.stage != stage || d.bumped) snd_play(S_CLANK, 1, d.bumped ? .7f : 1);
    if (d.boarding >= 0 && board < 0) snd_play(S_BELL, .8f, 1); if (d.boarding < 0 && board >= 0 && d.state == D_RUN) snd_play(S_BELL, .6f, 1.5f);
    float w2 = 0; for (int i = 0; i < N_FAULTS; i++) if (i != F_SPEED) w2 += d.fault[i]; if (w2 > worst + 1.5f) snd_play(S_BAD, .7f, 1);
    if (d.state == D_DONE) snd_whistle(false);
}
// ---------------------------------------------------------------- the workshop: clean, oil and paint
#define MAX_BLOBS 44
typedef struct { float x, y, r, a; } Blob;
static Blob blob[MAX_BLOBS], bub[14]; static int nBlob, nBub, paintPart, oilAt; static float oilIn[6], oilX[6], oilY[6], careSpin, lastX, lastY, drip; static bool careDone;
static float bigloco(int e, float spin) { // side view, facing right; returns nothing useful, but notes the oiling points
    u32 b = RGB(engine_paint(&g, e, 0)), t = RGB(engine_paint(&g, e, 1)), w = RGB(engine_paint(&g, e, 2)), o = RGB(INK), dk = RGB(0x2E2B2C); const char *q = ENGINES[e].wheels; int lead = (q[0] - '0') / 2, n = (q[2] - '0') / 2, trail = (q[4] - '0') / 2; bool tank = strchr(q, 'T') != NULL, saddle = strchr(q, 'S') != NULL;
    float R = n > 3 ? 19 : n > 2 ? 21 : 24, sp = R * 2 + 5, W = lead * 27 + n * sp + trail * 27, x = 160 + W / 2, gy = 176;
    rect(0, gy, 320, 3, RGB(0x8A857E)); for (int i = 0; i < 14; i++) rect(i * 24 + 4, gy + 3, 14, 4, RGB(0x7D6148));
    rrect(238, 34, 20, 38, 3, dk); rrect(233, 30, 30, 8, 3, dk); // chimney
    rrect(166, 48, 30, 30, 12, t); rrect(170, 52, 7, 14, 3, lit(t, 1.25f)); // dome
    rrect(100, 66, 182, 54, 12, b); rrect(108, 71, 130, 7, 3, lit(b, 1.25f)); rrect(100, 106, 182, 14, 6, lit(b, .8f)); rrect(226, 64, 60, 58, 10, dk); rrect(280, 74, 8, 38, 3, RGB(0x55504C)); // boiler and smokebox
    rect(146, 66, 4, 54, t); rect(204, 66, 4, 54, t);
    if (saddle) { rrect(112, 54, 108, 46, 10, b); rrect(118, 58, 96, 6, 3, lit(b, 1.25f)); rect(118, 92, 96, 3, t); } else if (tank) { rrect(100, 86, 122, 40, 4, lit(b, .95f)); rect(106, 91, 110, 2.5f, t); rect(106, 118, 110, 2.5f, t); }
    rrect(26, 36, 78, 90, 4, b); rrect(40, 48, 44, 30, 4, RGB(0xBFE0EA)); rect(61, 48, 3, 30, b); rect(34, 88, 62, 3, t); rect(34, 114, 62, 3, t); rrect(18, 28, 94, 10, 4, dk); // cab
    rect(18, 124, 274, 6, t); rect(26, 130, 258, 14, dk); rrect(286, 120, 8, 22, 2, RGB(0xC8362C)); rrect(294, 126, 12, 8, 3, dk); rect(304, 121, 4, 18, dk); rrect(14, 120, 6, 22, 2, RGB(0xC8362C));
    int np = 0; float first = 0, last = 0;
    #define WHEEL(wx, wr, a) { circle(wx, gy - (wr), wr, dk); circle(wx, gy - (wr), (wr) * .84f, w); for (int k_ = 0; k_ < 4; k_++) { float g_ = (a) + k_ * .7854f, c_ = cosf(g_) * (wr) * .8f, s_ = sinf(g_) * (wr) * .8f; line((wx) - c_, gy - (wr) - s_, (wx) + c_, gy - (wr) + s_, 2.4f, lit(w, 1.35f)); } circle(wx, gy - (wr), (wr) * .22f, RGB(0xC9CED2)); }
    for (int i = 0; i < lead; i++, x -= 27) WHEEL(x - 13, 12, spin * 2)
    for (int i = 0; i < n; i++, x -= sp) { float wx = x - sp / 2; WHEEL(wx, R, spin) if (!i) first = wx; last = wx; if (np < 4) { oilX[np] = wx; oilY[np++] = gy - R; } }
    for (int i = 0; i < trail; i++, x -= 27) WHEEL(x - 13, 12, spin * 2)
    #undef WHEEL
    float cx = cosf(spin) * R * .5f, cy = sinf(spin) * R * .5f; rrect(256, 136, 32, 20, 4, lit(b, .9f)); line(first + cx, gy - R + cy, 262, 146, 5, RGB(0xC9CED2)); line(last + cx, gy - R + cy, first + cx, gy - R + cy, 6, RGB(0xDDE2E5)); circle(first + cx, gy - R + cy, 5, RGB(0x8A857E)); (void)o;
    oilX[np] = 272; oilY[np++] = 142; if (np < 6) { oilX[np] = 181; oilY[np++] = 58; } return np;
}
static int oil_points(void) { int n = (ENGINES[selEng].wheels[2] - '0') / 2; return (n > 4 ? 4 : n) + 2; }
static void care_start(Care3 c) {
    care = c; careDone = false; careSpin = 0; paintPart = 0; oilAt = -1; drip = 0; nBub = 0; sc = SC_CARE; memset(oilIn, 0, sizeof oilIn); lastX = -1;
    static const short box_[5][4] = {{34, 42, 62, 76}, {112, 72, 108, 44}, {112, 72, 108, 44}, {230, 70, 48, 46}, {60, 132, 190, 34}};
    nBlob = 14 + (int)((100 - g.care[selEng].clean) * .3f); if (nBlob > MAX_BLOBS) nBlob = MAX_BLOBS;
    for (int i = 0; i < nBlob; i++) { const short *b = box_[i % 5]; blob[i] = (Blob){b[0] + rand() % b[2], b[1] + rand() % b[3], 7 + rand() % 7, 1}; }
}
static void care_finish(const char *what) { (void)what; careDone = true; if (care == CLEAN) engine_cleaned(&g, selEng); else engine_oiled(&g, selEng); snd_play(S_BELL, .9f, 1.2f); save(); }
static void bottom_care(float dt) {
    int e = selEng; const char *name = ENGINES[e].name; bool leave = kDown & KEY_B; if (saved > 0 && care == PAINT) saved = 0;
    if (care == PAINT) {
        panel(); header("Paint shop", name); static const char *const pn[3] = {"Body", "Trim", "Wheels"};
        for (int i = 0; i < 3; i++) if (button(10 + i * 102, 34, 96, 28, pn[i], paintPart == i ? RGB(TEAL) : RGB(0xC9B98F), true)) paintPart = i;
        uint8_t *p = &g.care[e].paint[paintPart];
        for (int i = 0; i < N_PAINTS; i++) { int x = 12 + (i % 6) * 50, y = 70 + (i / 6) * 50; bool on = *p == i + 1; if (on) rrect(x - 3, y - 3, 50, 50, 10, RGB(INK)); rrect(x, y, 44, 44, 8, RGB(PAINTS[i])); rrect(x + 5, y + 5, 34, 6, 3, lit(RGB(PAINTS[i]), 1.25f)); if (on) star(x + 22, y + 26, 9, RGB(i == 2 || i == 10 ? INK : WHITE)); if (hit(x - 2, y - 2, 48, 48)) { *p = i + 1; snd_play(S_COAL, .5f, 1.5f); } }
        if (button(10, 182, 146, 42, "As it was built", RGB(BRASS), true)) { memset(g.care[e].paint, 0, 3); snd_play(S_COAL, .5f, 1.2f); }
        if (button(164, 182, 146, 42, "Lovely!  Done", RGB(RED), true) || leave) { sc = SC_ISLAND; save(); }
        return;
    }
    rect(0, 0, 320, 240, RGB(0x33505A)); for (int i = 0; i < 5; i++) for (int k = 0; k < 11; k++) rect(k * 32 - (i & 1) * 16, 26 + i * 30, 30, 28, RGB(0x3A5963)); rect(0, 183, 320, 57, RGB(DARK));
    text(BODY, 10, 3, LEFT, RGB(CREAM), care == CLEAN ? "Rub %s clean" : "Oil %s's moving parts", name);
    if (careDone) careSpin += dt * 3; bigloco(e, careSpin); float left = 0; int n = care == CLEAN ? nBlob : oil_points(), ok = 0;
    if (care == CLEAN) {
        float move = tp.held && lastX >= 0 ? hypotf(tp.x - lastX, tp.y - lastY) : 0; if (move > 40) move = 40;
        for (int i = 0; i < nBlob; i++) {
            Blob *b = &blob[i]; if (tp.held && !careDone && b->a > 0 && hypotf(tp.x - b->x, tp.y - b->y) < b->r + 13) { b->a -= move * .016f + dt * .25f; if (b->a < .12f) b->a = 0; }
            if (b->a > 0) { circle(b->x, b->y, b->r, RGBA(0x5B4630, (int)(b->a * 205))); circle(b->x + b->r * .6f, b->y + 3, b->r * .6f, RGBA(0x4A3826, (int)(b->a * 190))); } left += b->a; ok += b->a <= 0;
        }
        if (tp.held && move > 3 && !careDone) { static float squeak; bub[nBub++ % 14] = (Blob){tp.x + rand() % 24 - 12, tp.y + rand() % 20 - 10, 3 + rand() % 5, 1}; if (T - squeak > .25f) { squeak = T; snd_play(S_COAL, .25f, 1.8f); } }
        for (int i = 0; i < 14; i++) if (bub[i].a > 0) { bub[i].a -= dt * 1.4f; bub[i].y -= dt * 18; circle(bub[i].x, bub[i].y, bub[i].r, RGBA(WHITE, 200)); circle(bub[i].x - 1, bub[i].y - 1, bub[i].r * .55f, RGBA(0xBFE6F2, 220)); }
        if (tp.held && !careDone) { rrect(tp.x - 13, tp.y - 8, 26, 17, 6, RGB(0xF2C230)); circle(tp.x - 5, tp.y - 1, 2, RGB(0xC99A2E)); circle(tp.x + 5, tp.y + 3, 2, RGB(0xC99A2E)); }
        lastX = tp.held ? tp.x : -1; lastY = tp.y;
    } else {
        if (tp.down) { oilAt = -1; for (int i = 0; i < n; i++) if (oilIn[i] < .75f && hypotf(tp.x - oilX[i], tp.y - oilY[i]) < 20) oilAt = i; }
        if (oilAt >= 0 && tp.held && !careDone) { oilIn[oilAt] += dt * .62f; if (oilIn[oilAt] > 1.1f) { oilIn[oilAt] = .3f; drip = 1.6f; oilAt = -1; snd_play(S_COAL, .5f, .8f); } }
        else if (oilAt >= 0) { if (oilIn[oilAt] >= .75f) snd_play(S_CLANK, .5f, 1.6f); oilAt = -1; }
        for (int i = 0; i < n; i++) {
            bool good = oilIn[i] >= .75f && i != oilAt; float x = oilX[i], y = oilY[i], pulse = good || careDone ? 0 : sinf(T * 5 + i) * 1.5f; ok += good; if (careDone) continue;
            circle(x, y, 11 + pulse, RGB(good ? GREEN : INK)); circle(x, y, 9 + pulse, good ? RGB(0x8FD48F) : RGB(0xFFE07A)); if (good) star(x, y, 6, RGB(WHITE)); else if (oilIn[i] > 0) circle(x, y, 9 * fminf(1, oilIn[i]), RGB(0xA86A1C));
        }
        if (oilAt >= 0) { float x = oilX[oilAt], y = oilY[oilAt], gx = x > 250 ? 230 : x < 70 ? 40 : x - 40; tri2(x + 4, y - 14, x + 34, y - 44, x + 40, y - 38, RGB(0xC9CED2)); rrect(x + 26, y - 62, 30, 26, 6, RGB(RED)); rrect(gx, y + 16, 80, 12, 4, RGB(CREAM)); rect(gx + 80 * .75f / 1.1f, y + 16, 80 * .35f / 1.1f, 12, RGB(GREEN)); rrect(gx + 2, y + 19, fmaxf(5, 76 * oilIn[oilAt] / 1.1f), 6, 3, RGB(0xA86A1C)); }
        if (drip > 0) drip -= dt;
    }
    if (!careDone && ok == n) care_finish("");
    if (careDone) {
        for (int i = 0; i < 9; i++) star(28 + i * 33, 40 + sinf(T * 3 + i * 1.7f) * 12 + (i & 1) * 100, 6 + 3 * sinf(T * 4 + i), RGB(0xFFE07A));
        text(BODY, 12, 198, LEFT, RGB(CREAM), care == CLEAN ? "Sparkling! Passengers will love it" : "Smooth as butter! Fitness is up"); if (button(236, 190, 76, 40, "Done", RGB(RED), true) || leave || kDown & KEY_A) sc = SC_ISLAND;
    } else {
        float v = care == CLEAN ? 1 - left / nBlob : ok / (float)n; rrect(12, 214, 210, 12, 6, RGB(0x2A505C)); if (v > .05f) rrect(12, 214, 210 * v, 12, 6, RGB(GREEN));
        text(SMALL, 12, 194, LEFT, RGB(PAPER), care == CLEAN ? "Rub the smudges with the sponge" : drip > 0 ? "Oops, a drip! Let go a little sooner" : "Hold a yellow dot. Let go in the green"); if (button(236, 190, 76, 40, "Back", RGB(INK), true) || leave) sc = SC_ISLAND;
    }
}
// ---------------------------------------------------------------- pages
static void top_result(void) {
    rect(0, 0, 400, 240, RGB(INK)); rrect(14, 12, 372, 216, 8, RGB(CREAM)); rect(14, 48, 372, 2, RGB(BRASS)); bool win = d.score >= 70;
    text(TITLE, 200, 18, CENTER, RGB(INK), "%s", win ? "A First Rate Engine!" : d.score >= 40 ? "A good day's work" : "Have another go!");
    loco(90, 130, d.engine, 5, false); if (win) for (int i = 0; i < 5; i++) star(42 + i * 24, 74 - fabsf(sinf(T * 3 + i)) * 7, 8, RGB(BRASS));
    text(BODY, 90, 150, CENTER, RGB(INK), "%s", ENGINES[d.engine].name); text(SMALL, 90, 172, CENTER, RGB(MUTE), "Usefulness +%d", gain); bar(40, 192, 100, 10, g.eng[d.engine].useful / 100, health(g.eng[d.engine].useful));
    text(TITLE, 280, 54, CENTER, d.score >= 70 ? RGB(GREEN) : d.score >= 40 ? RGB(BRASS) : RGB(RED), "%d / 100", d.score);
    int y = 86, shown = 0; for (int i = 0; i < N_FAULTS; i++) if (d.fault[i] >= .5f && shown < 6) { text(SMALL, 180, y, LEFT, RGB(INK), "%s", fault_name(i)); text(SMALL, 376, y, RIGHT, RGB(RED), "-%d", (int)(d.fault[i] + .5f)); y += 17; shown++; }
    if (!shown) text(BODY, 280, 100, CENTER, RGB(GREEN), d.score ? "A perfect run!" : "Never mind!");
    if (fresh[0]) { rrect(24, 206, 352, 20, 6, RGB(GREEN)); text(BODY, 200, 206, CENTER, RGB(WHITE), "%s", fresh); }
    text(BODY, 280, fresh[0] ? 184 : 194, CENTER, RGB(INK), "Standing %+d", carry);
}
static const char *const GRADES[5] = {"Let's try again", "Getting there", "Good", "Very good", "Outstanding"};
static void top_report(void) {
    static const char *const say[5] = {"Never mind! Every railway has a bumpy week.", "A good try. Your tired engines would love a job.", "Steady work. Now let us aim a little higher.", "The passengers are smiling. So, very nearly, am I.", "Splendid! I have framed this one for the office."};
    const Report *r = &g.last; rect(0, 0, 400, 240, RGB(INK)); rrect(14, 8, 372, 224, 8, RGB(CREAM)); text(TITLE, 200, 12, CENTER, RGB(INK), "Weekly Report  No. %d", r->week); rect(30, 42, 340, 2, RGB(BRASS));
    text(BODY, 30, 50, LEFT, RGB(INK), "Jobs done"); text(BODY, 190, 50, RIGHT, RGB(INK), "%d", r->quests); text(BODY, 30, 70, LEFT, RGB(INK), "Mishaps"); text(BODY, 190, 70, RIGHT, RGB(INK), "%d", r->incidents);
    text(BODY, 216, 50, LEFT, RGB(INK), "Passengers"); text(BODY, 370, 50, RIGHT, RGB(INK), "%d", r->pax); text(BODY, 216, 70, LEFT, RGB(INK), "Cargo"); text(BODY, 370, 70, RIGHT, RGB(INK), "%d", r->cargo);
    for (int i = 0; i < 2; i++) { int y = 96 + i * 21; circle(38, y + 10, 7, r->met[i] ? RGB(GREEN) : RGB(0xCDBE98)); if (r->met[i]) { line(34, y + 10, 37, y + 13, 2, RGB(WHITE)); line(37, y + 13, 42, y + 6, 2, RGB(WHITE)); } text(BODY, 54, y, LEFT, RGB(INK), "%s: %d", goal_text(r->goal[i]), r->target[i]); text(BODY, 370, y, RIGHT, r->met[i] ? RGB(GREEN) : RGB(MUTE), r->met[i] ? "Done" : "Next time"); }
    rect(30, 142, 340, 1, RGB(PAPER)); text(TITLE, 200, 144, CENTER, r->grade >= 3 ? RGB(GREEN) : r->grade == 2 ? RGB(TEAL) : RGB(RED), "%s", GRADES[r->grade]); text(SMALL, 200, 176, CENTER, RGB(INK), "\"%s\"", say[r->grade]); text(SMALL, 200, 191, CENTER, RGB(MUTE), "Dame Odette Plume, Director"); text(BODY, 200, 208, CENTER, RGB(INK), "Standing now %d%%", r->standing);
}
static const char *const HELP[5][2] = {
    {"Welcome aboard!", "The Merrow Island Railway is yours to manage. Run the lines, look after the track, and send me a good report every Friday.\n\nDame Odette Plume, Director"},
    {"First Rate Engines", "Engines grow less useful as they work. Each engine has its own job. Drive it and score 70 or more: it becomes a First Rate Engine and works at a full 100%. First Rate Engines and finished jobs bring new engines and lines."},
    {"Running the lines", "Give each engine a line and the work that suits it. Clean and oil them in the roundhouse: a neglected engine smokes. In snow fit a plough, in fog a lamp, and brushes for fallen leaves."},
    {"In the cab", "Open the regulator to go, use the brake to stop. Coal and water come from the tender: fill it at stations. Keep every needle out of the red: too much is as bad as too little. Pull the cord to whistle. Hold L or R to look out, or both to look back."},
    {"Driving well", "Obey the round speed signs and stop at red signals. Whistle at yellow W boards, before each crossing. Stop level with the chequered marker. Be gentle!"},
};
static void intro(void) {
    rrect(24, 20, 352, 200, 8, RGBA(CREAM, 246)); text(TITLE, 200, 26, CENTER, RGB(INK), "%s", HELP[introPage % 5][0]); rect(44, 58, 312, 2, RGB(BRASS)); text_wrap(BODY, 44, 68, 312, 21, RGB(INK), HELP[introPage % 5][1]);
}
// ---------------------------------------------------------------- main menu and options
static void gear(float x, float y, float r, u32 c, u32 hole) {
    for (int i = 0; i < 8; i++) { float a = i * .785398f, u = cosf(a), v = sinf(a), w = r * .24f, q = r * 1.32f; tri2(x - v * w, y + u * w, x + v * w, y - u * w, x + u * q + v * w * .7f, y + v * q - u * w * .7f, c); tri2(x - v * w, y + u * w, x + u * q + v * w * .7f, y + v * q - u * w * .7f, x + u * q - v * w * .7f, y + v * q + u * w * .7f, c); }
    circle(x, y, r, c); circle(x, y, r * .42f, hole);
}
static void bin_icon(float x, float y, u32 c, u32 gap) { rect(x - 7, y - 6, 14, 2, c); rect(x - 3, y - 8, 6, 2, c); rrect(x - 5.5f, y - 3, 11, 12, 2, c); for (int i = -1; i <= 1; i++) rect(x + i * 3 - .5f, y - 1, 1, 8, gap); }
static void menu(void) {
    char b[48]; text(SMALL, 12, 13, LEFT, RGB(BRASS), "Every engine has its day");
    if (asking >= 0) {
        rrect(14, 52, 292, 134, 8, RGB(CREAM)); text(TITLE, 160, 60, CENTER, RGB(INK), "Clear railway %d?", asking + 1); text(BODY, 160, 92, CENTER, RGB(MUTE), "This can't be undone.");
        if (button(28, 128, 126, 42, "Yes, clear it", RGB(RED), true)) { char p[64]; slot_path(p, sizeof p, asking, "bin"); remove(p); storage_changed(); load_all(); asking = -1; }
        else if (button(166, 128, 126, 42, "No, keep it  (B)", RGB(TEAL), true) || kDown & KEY_B) asking = -1;
        return;
    }
    text(SMALL, 268, 13, RIGHT, RGB(0xA9C0C0), "v" GAME_VERSION);
    bool gp = pressing(276, 2, 42, 38); rrect(280, 5 + gp, 34, 32, 7, RGB(0x2A505C)); gear(297, 21 + gp, 8, RGB(CREAM), RGB(0x2A505C));
    if (hit(276, 2, 42, 38) || kDown & KEY_X) { snd_play(S_CLICK, .5f, 1); optBack = SC_TITLE; sc = SC_OPTIONS; return; }
    if (kDown & KEY_DUP) menuSel = (menuSel + N_SLOTS - 1) % N_SLOTS;
    if (kDown & KEY_DDOWN) menuSel = (menuSel + 1) % N_SLOTS;
    for (int i = 0; i < N_SLOTS; i++) {
        int y = 44 + i * 57; const Game *s = &slots[i]; SlotState st = slotState[i]; bool p = pressing(10, y, 254, 50);
        if (i == menuSel) rrect(7, y - 3, 306, 56, 9, RGB(BRASS));
        rrect(10, y, 300, 50, 7, st == EMPTY ? RGB(0x2A505C) : p ? RGB(PAPER) : RGB(CREAM)); rrect(10, y, 38, 50, 7, st == EMPTY ? RGB(0x35646F) : RGB(TEAL)); text(TITLE, 29, y + 12, CENTER, RGB(CREAM), "%d", i + 1);
        if (st == EMPTY) { text(BODY, 60, y + 7, LEFT, RGB(CREAM), "New railway"); text(SMALL, 60, y + 26, LEFT, RGB(0xA9C0C0), "An empty slot, ready to build"); }
        else if (st == DAMAGED) { text(BODY, 60, y + 7, LEFT, RGB(RED), "This save can't be read"); text(SMALL, 60, y + 26, LEFT, RGB(MUTE), "Clear it to use the slot again"); }
        else {
            int le = 0, en = 0, fr = 0; for (int k = 0; k < N_LINES; k++) le += s->line[k].owned; for (int k = 0; k < N_ENGINES; k++) { en += s->eng[k].owned; fr += s->eng[k].owned && s->eng[k].firstRate; }
            text(BODY, 60, y + 4, LEFT, RGB(INK), "Week %d", s->now.week); text(SMALL, 256, y + 7, RIGHT, RGB(MUTE), "Standing %d%%", (int)s->rep);
            snprintf(b, sizeof b, "%d lines, %d engines", le, en); text(SMALL, 60, y + 26, LEFT, RGB(MUTE), "%s", b); if (fr) { star(236, y + 34, 6, RGB(BRASS)); text(SMALL, 246, y + 26, LEFT, RGB(INK), "%d", fr); }
        }
        if (st != EMPTY) { bin_icon(288, y + 25, RGB(MUTE), RGB(CREAM)); if (hit(266, y, 44, 50)) { snd_play(S_CLICK, .5f, 1); asking = menuSel = i; return; } }
        if (hit(10, y, st == EMPTY ? 300 : 254, 50) || (kDown & KEY_A && menuSel == i)) {
            menuSel = i; if (st == DAMAGED) { asking = i; return; } snd_play(S_BELL, .6f, 1);
            if (st == EMPTY) new_railway(i); else { slot = i; g = slots[i]; enter_railway(); } return;
        }
    }
    text(SMALL, 160, 217, CENTER, RGB(0xA9C0C0), "%s", snd_ok ? "Tap a railway to begin" : "No sound: DSP firmware not found (see README)");
}
static bool volume_row(int y, const char *name, uint8_t *v) {
    bool ch = false; text(BODY, 14, y + 4, LEFT, RGB(INK), "%s", name);
    if (button(122, y, 32, 28, "-", RGB(INK), *v > 0)) { --*v; ch = true; }
    if (button(276, y, 32, 28, "+", RGB(INK), *v < 5)) { ++*v; ch = true; }
    for (int i = 0; i < 5; i++) { rrect(163 + i * 22, y + 5, 17, 18, 4, i < *v ? RGB(TEAL) : RGB(0xCDBE98)); if (hit(161 + i * 22, y, 22, 28)) { *v = *v == i + 1 && !i ? 0 : i + 1; ch = true; } }
    return ch;
}
static void options(void) {
    panel(); header("Options", "Version " GAME_VERSION); static Options was; static bool open; if (!open) { was = opt; open = true; }
    if (volume_row(42, "Music", &opt.music)) snd_volume();
    if (volume_row(80, "Sounds", &opt.sfx)) snd_play(S_BELL, .6f, 1);
    text(BODY, 14, 122, LEFT, RGB(INK), "Coal and water"); static const char *const n[2] = {"I'll do it", "Helper does it"};
    for (int i = 0; i < 2; i++) if (button(i ? 214 : 122, 118, i ? 94 : 86, 28, n[i], opt.fireman == i ? RGB(TEAL) : RGB(0xC9B98F), true)) opt.fireman = i;
    text(SMALL, 14, 152, LEFT, RGB(MUTE), "The helper looks after the fire, water, steam and tender.");
    if (button(10, 184, 100, 40, "Testing", RGB(INK), true)) { testBack = SC_OPTIONS; sc = SC_TEST; return; }
    if (button(120, 184, 190, 40, "Done", RGB(RED), true) || kDown & KEY_B) { if (memcmp(&was, &opt, sizeof opt)) write_file(SAVE_DIR "/options.bin", SAVE_DIR "/options.new", &opt, sizeof opt); open = false; sc = optBack; }
}
static int showWeather = W_CLEAR, showEngine = 4; // the train behind the title
static void tests(void) {
    panel(); header("Testing", "Off when you close the game"); static const char *const NAME[N_TESTS] = {"Chimney smoke", "Weather", "Steam", "Coal and water", "Show frame speed"}; static const int n[N_TESTS] = {3, N_WEATHERS + 1, 2, 2, 2};
    static const char *const V[N_TESTS][3] = {{"As kept", "Always clean", "Always dark"}, {"As planned"}, {"Normal", "Builds fast"}, {"Normal", "Never runs out"}, {"Off", "On"}};
    for (int i = 0; i < N_TESTS; i++) { int y = 33 + i * 30, v = test[i]; text(BODY, 14, y + 3, LEFT, RGB(INK), "%s", NAME[i]); if (button(168, y, 142, 27, i == TS_WEATHER && v ? weather_name(v - 1) : V[i][v], v ? RGB(TEAL) : RGB(0x8C7F63), true)) { test[i] = (v + 1) % n[i]; if (testBack == SC_DRIVE) test_apply(); } }
    text(SMALL, 160, 184, CENTER, RGB(MUTE), testBack == SC_DRIVE ? "Changes show above straight away." : "During a job: press START, then SELECT.");
    if (button(10, 201, 130, 34, "All off", RGB(INK), testing())) { memset(test, 0, sizeof test); if (testBack == SC_DRIVE) test_apply(); }
    if (button(150, 201, 160, 34, "Done", RGB(RED), true) || kDown & KEY_B) sc = testBack;
}
static void start_up(void) {
    storage_ready(); options_load(); snd_init(); load_all();
#ifdef DEVTOOLS // jump straight to a scene described on the SD card
    { int devCare = 0, devKit = 0, devStage = -1, devAll = 0, devStory = 0; FILE *f = fopen(SAVE_DIR "/dev.txt", "r"); int m = -1, a = 0, b = 0, c = 0, w = 0, e = 0; float at = 0, v = 0; if (f) { if (fscanf(f, "%d %d %d %d %d %d %f %f %f", &m, &a, &b, &c, &w, &e, &at, &v, &devIod) < 1) m = -1; char x[16]; while (fscanf(f, "%15s", x) == 1) { if (!strcmp(x, "kit")) devKit = 1; if (!strcmp(x, "neat")) devCare = 100; if (!strcmp(x, "poor")) devCare = 25; if (!strcmp(x, "lift")) devStage = R_LIFT; if (!strcmp(x, "home")) devStage = R_HOME; if (!strcmp(x, "all")) devAll = 1; if (x[0] == 115) devStory = x[1] - 48; } fclose(f); }
      if (m == -2) { showWeather = a; showEngine = b; }
      if (m >= 0) { game_new(&g, 5); g.seenIntro = 1; sc = SC_ISLAND; for (int i = 0; i < N_LINES; i++) g.line[i].owned = 1; for (int i = 0; i < N_ENGINES; i++) { g.eng[i].owned = i < (devAll ? 8 : 6); if (i > 1 && i < 6) engine_assign(&g, i, i, i % 3); } g.line[0].sec[1].signal = 1; }
      if (m >= 10) { g.eng[0].firstRate = 1; g.eng[0].useful = 97; g.eng[3].useful = 31; game_tick(&g, 700); tab = m % 5; if (m >= 15) { g.day = 5; g.minute = DAY_END - 5; g.line[0].sec[2].blocked = 1; g.line[0].sec[1].cond = 41; } selLine = a; selEng = b; selQuest = c; }
      else if (m >= 0) { for (int i = 0; i < 4; i++) g.line[a].sec[i].signal = 1; g.quest[e] = (Quest){.live = 1, .type = m, .line = a, .from = b, .to = c, .weather = w, .seed = 77, .story = devStory, .days = 3}; selQuest = e; if (devKit) g.eng[e].kit = kit_for(w); if (devCare) { g.care[e].clean = g.care[e].oil = devCare; g.eng[e].cond = 100; } start_job(e); if (at > 0) d.s = at; if (d.rescue && devStage >= 0) { d.stage = devStage; d.s = devStage == R_LIFT ? d.site - 15 : at; if (devStage == R_HOME) for (int i = 0; i < 2; i++) d.stray[i] = (Stray){.kind = d.stray[i].kind, .on = 1}; for (int i = 0; i < d.nm; i++) if (d.mark[i].type >= M_CRANE) d.mark[i].done = 1; } if (d.shunt) d.points[0] = b; d.v = v; d.time = .01f; d.brake = v > 0 ? 0 : 1; d.regulator = v > 0 ? .5f : 0; for (int i = 0; i < d.nm; i++) if (d.mark[i].s < d.s - 1) d.mark[i].done = 1; sc = SC_DRIVE; } }
#endif
}
static double last; static float outx, turnA = 1.95f; static int outSel = -1;
static int cab_scene(Vert *o, int max, Camera *c) { return scene_build(o, max, &d, look, back, pan, T, c); }
static int round_scene(Vert *o, int max, Camera *c) { return scene_round(o, max, &g, outSel, outx, turnA, T, c); }
// Behind the title: a train of our own running along the shore, for ever. It restarts behind a fade.
static Drive show; static float showFade = 1, showT;
#define SHOW_FROM 170.f
#define SHOW_TO 750.f
#define SHOW_SIDE 3.9f
static void show_step(float dt) {
    static Game sg; if (!show.len) { game_new(&sg, 3); sg.eng[showEngine].kit = 0; sg.quest[0] = (Quest){.live = 1, .type = Q_PASSENGER, .line = 0, .from = 0, .to = 2, .weather = showWeather, .seed = 21}; drive_start(&show, &sg, 0, showEngine); show.v = 13; show.regulator = .7f; show.wagons = 4; show.s = SHOW_FROM; }
    show.s += show.v * dt; show.wheel += show.v * dt; showT += dt; float left = (SHOW_TO - show.s) / show.v; if (left <= 0) { show.s = SHOW_FROM; showT = 0; }
    showFade = left < 1 ? 1 - left : showT < 1 ? 1 - showT : 0;
}
static int show_scene(Vert *o, int max, Camera *c) { return scene_title(o, max, &show, 12.5f + 2.5f * sinf(T * .13f), SHOW_SIDE + .8f * sinf(T * .17f), 2.5f + .7f * sinf(T * .11f), T, c); }
// The turntable. It lines up with the stall and locks, the engine rolls on, then both turn together. Going home is the same backwards.
static float tableV; static bool table_to(float want, float same, float fast, float dt) { // same: how far round looks just as good
    float left = remainderf(want - turnA, same), most = fminf(fast, .15f + fabsf(left) * 3.5f); tableV = fminf(tableV + dt * 3, most);
    if (fabsf(left) <= tableV * dt + .001f) { turnA += left; tableV = 0; return true; } turnA += left > 0 ? tableV * dt : -tableV * dt; return false;
}
static void turntable(int want, bool heard, float dt) {
    static float hold, turned; static bool locked; bool real = outSel >= 0 && g.eng[outSel].owned;
    if (want != outSel) {
        if (outx >= 1 && real && !locked) { if (!table_to(STALL_FACING(outSel), 6.28319f, 2.4f, dt)) return; locked = true; hold = .2f; if (heard) snd_play(S_CLANK, .4f, .8f); }
        if (hold > 0 && outx > 0) { hold -= dt; return; }
        outx -= dt * 1.1f; if (outx <= 0) { outx = 0; outSel = want; locked = false; tableV = hold = 0; } return;
    }
    if (outSel >= 0 && outx < 1) {
        if (real && !locked) { if (!table_to(STALL_FACING(outSel), 3.14159f, 1.6f, dt)) return; locked = true; hold = .25f; if (heard) snd_play(S_CLANK, .4f, .8f); }
        if (hold > 0) { hold -= dt; return; }
        outx += dt * .7f; if (outx >= 1) { outx = 1; if (real) turnA = STALL_FACING(outSel); tableV = turned = 0; hold = .4f; } return;
    }
    if (hold > 0) { hold -= dt; return; }
    locked = false; float most = real && turned < 1.1f ? .7f : .22f; tableV += (most - tableV) * fminf(1, dt * 2.5f); turnA += tableV * dt; turned += tableV * dt;
}
static bool frame(void) { // false when it is time to leave
        input_poll(); double now = clock_seconds(); float dt = now - last; last = now; if (dt > .05f) dt = .05f; if (dt < 0) dt = 0; T += dt; frame_no++; if (saved > 0) saved -= dt;
        Screen was = sc; float iod = depth_slider() * .06f + devIod; snd_music(sc != SC_DRIVE && !(sc == SC_TEST && testBack == SC_DRIVE)); static int fps, count; static double since; count++; if (now - since >= 1) { fps = (int)(count / (now - since) + .5); count = 0; since = now; }
        if (sc == SC_ISLAND && !g.reportReady) { static const float rate[3] = {0, 9, 27}; game_tick(&g, dt * rate[speed]); }
        frame_begin();
        // The bottom screen goes first: in the cab it also moves the train.
        target(ON_BOTTOM, RGB(INK));
        switch (was) {
        case SC_TITLE: menu(); break;
        case SC_OPTIONS: options(); break;
        case SC_TEST: tests(); break;
        case SC_INTRO:
            panel(); text(BODY, 160, 60, CENTER, RGB(MUTE), "%d of 5", introPage + 1); if (button(60, 100, 200, 48, introPage < 4 ? "Next" : "To work!", RGB(RED), true) || kDown & KEY_A) { if (++introPage > 4) { introPage = 0; g.seenIntro = 1; sc = SC_ISLAND; save(); } }
            if (g.seenIntro && sc == SC_INTRO && button(110, 166, 100, 30, "Close", RGB(INK), true)) { introPage = 0; sc = SC_ISLAND; } break;
        case SC_ISLAND: bottom_island(); break;
        case SC_DRIVE: bottom_drive(dt); break;
        case SC_CARE: bottom_care(dt); break;
        case SC_RESULT: panel(); if (button(60, 96, 200, 48, "Back to the railway", RGB(RED), true) || kDown & KEY_A) { sc = SC_ISLAND; tab = T_ENGINES; selEng = selQuest = -1; } break;
        case SC_REPORT: panel(); text(BODY, 160, 60, CENTER, RGB(INK), "The weekly report is in"); if (button(60, 100, 200, 48, "Yes, Director!", RGB(RED), true) || kDown & KEY_A) { g.reportReady = 0; sc = SC_ISLAND; tab = T_OFFICE; save(); } break;
        }
        if (was == SC_ISLAND && g.reportReady) { sc = SC_REPORT; snd_play(S_BELL, .8f, 1); }
        if (was == SC_DRIVE && d.state == D_DONE) { float m = g.rep; int le = 0, ee = 0; for (int i = 0; i < N_LINES; i++) le |= g.line[i].owned << i; for (int i = 0; i < N_ENGINES; i++) ee |= g.eng[i].owned << i;
            gain = quest_finish(&g, selQuest, d.engine, d.score); int c = 0; fresh[0] = 0;
            for (int i = 0; i < N_ENGINES; i++) if (g.eng[i].owned && !(ee >> i & 1) && c < 60) c += snprintf(fresh + c, sizeof fresh - c, "%s%s", c ? ", " : "New: ", ENGINES[i].name);
            for (int i = 0; i < N_LINES; i++) if (g.line[i].owned && !(le >> i & 1) && c < 60) c += snprintf(fresh + c, sizeof fresh - c, "%s%s", c ? ", " : "New: ", LINES[i].name); carry = (int)lroundf(g.rep - m); selQuest = -1; sc = SC_RESULT; snd_play(d.score >= 70 ? S_BELL : S_COIN, .9f, 1); save(); }
        // In the roundhouse, the chosen engine rolls out and the last one goes home first.
        int wantOut = (sc == SC_ISLAND && tab == T_ENGINES) || sc == SC_CARE ? selEng : -1;
        turntable(wantOut, was == SC_ISLAND || was == SC_CARE, dt);
        // Top screen, once per eye. Only the 3D views have depth.
        bool titled = was == SC_TITLE || was == SC_OPTIONS || was == SC_INTRO || (was == SC_TEST && testBack != SC_DRIVE), cabbed = was == SC_DRIVE || (was == SC_TEST && testBack == SC_DRIVE); if (titled) show_step(dt);
        for (int eye = 0; eye < (iod > 0 ? 2 : 1); eye++) {
            Target t = eye ? ON_TOP_RIGHT_EYE : ON_TOP; target(t, cabbed ? RGB(scene_sky(d.q.weather)) : RGB(INK));
            if (titled) { draw_scene(t, show_scene, RGB(scene_sky(showWeather)), iod * (eye ? 1 : -1), !eye); if (showFade > 0) rect(0, 0, 400, 240, RGBA(INK, (int)(255 * showFade))); }
            switch (was) {
            case SC_TITLE: case SC_OPTIONS: text(TITLE, 201, 13, CENTER, RGBA(INK, 160), "Merrow Island Railway"); text(TITLE, 200, 11, CENTER, RGB(CREAM), "Merrow Island Railway"); break;
            case SC_INTRO: intro(); break;
            case SC_ISLAND: if (tab != T_ENGINES) { top_island(); top_bars(); break; } __attribute__((fallthrough));
            case SC_CARE: draw_scene(t, round_scene, RGB(0x8FC1DC), iod * (eye ? 1 : -1), !eye); top_bars(); if (outSel >= 0 && !(g.newsAge < 60 * 6 && was == SC_ISLAND)) { const char *n = ENGINES[outSel].name; float w = text_width(TITLE, n); rrect(190 - w / 2, 204, w + 20, 30, 8, RGBA(INK, 210)); text(TITLE, 200, 206, CENTER, RGB(g.eng[outSel].owned ? CREAM : 0xA9C0C0), "%s", n); } break;
            case SC_TEST: if (!cabbed) break; __attribute__((fallthrough));
            case SC_DRIVE: draw_scene(t, cab_scene, RGB(scene_sky(d.q.weather)), iod * (eye ? 1 : -1), !eye); top_drive(); break;
            case SC_RESULT: top_result(); break;
            case SC_REPORT: top_report(); break;
            }
            if (testing()) { rrect(4, 222, test[TS_FPS] ? 86 : 38, 15, 6, RGBA(INK, 200)); text(SMALL, 10, 222, LEFT, RGB(BRASS), test[TS_FPS] ? "Test  %d fps" : "Test", fps); }
        }
        frame_end();
        // START on the menu leaves the game. The browser version has nowhere to go.
#ifndef __EMSCRIPTEN__
        if (kDown & KEY_START && was == SC_TITLE) return false;
#endif
        if (kDown & KEY_START && was == SC_ISLAND) { save(); go_title(); }
        return true;
}
#ifdef __EMSCRIPTEN__
#include <emscripten.h>
static void web_frame(void) { frame(); }
int main(void) { if (!plat_init()) return 1; last = clock_seconds(); start_up(); emscripten_set_main_loop(web_frame, 0, true); return 0; }
#else
int main(void) {
    if (!plat_init()) return 1;
    last = clock_seconds(); start_up();
    while (aptMainLoop() && frame()) {}
    snd_exit(); plat_exit(); return 0;
}
#endif
