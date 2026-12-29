// Merrow Island Railway: screens and main loop.
#include "platform.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef DEVTOOLS
#define DEV_SPEED 5
#else
#define DEV_SPEED 1
#endif
typedef enum { SC_TITLE, SC_INTRO, SC_ISLAND, SC_DRIVE, SC_RESULT, SC_REPORT, SC_OVER, SC_OPTIONS } Screen;
typedef enum { T_LINES, T_ENGINES, T_TRACK, T_QUESTS, T_OFFICE } Tab;
static Game g; static Drive d; static Screen sc = SC_TITLE; static Tab tab = T_QUESTS;
static int selLine, selEng = -1, selQuest = -1, qEng, speed = 1, gain, frame_no, introPage, carry; static bool paused, briefing, saveFailed; static float look, back, pan, T, saved, devIod;
static const char *const JOBS[N_JOBS] = {"Passengers", "Cargo", "Shunting"};
#define N_SLOTS 3
typedef enum { EMPTY, GOOD, DAMAGED } SlotState;
static Game slots[N_SLOTS]; static SlotState slotState[N_SLOTS]; static int slot, menuSel, asking = -1; static Screen optBack;
static void slot_path(char *o, size_t n, int i, const char *ext) { snprintf(o, n, SAVE_DIR "/save%d.%s", i + 1, ext); }
static SlotState load(Game *o, int i) {
    char p[64]; slot_path(p, sizeof p, i, "bin"); FILE *f = fopen(p, "rb"); if (!f) return EMPTY;
    bool ok = fread(o, sizeof *o, 1, f) == 1 && game_valid(o); fclose(f); return ok ? GOOD : DAMAGED;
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
static void go_title(void) { load_all(); menuSel = slot; asking = -1; sc = SC_TITLE; }
static void enter_railway(void) { sc = g.over ? SC_OVER : g.reportReady ? SC_REPORT : g.seenIntro ? SC_ISLAND : SC_INTRO; tab = T_QUESTS; selLine = 0; selEng = selQuest = -1; speed = 1; introPage = 0; }
static void new_railway(int i) { slot = i; game_new(&g, (u32)(clock_seconds() * 1e6) ^ 0x5bd1e995u * (i + 1)); enter_railway(); }
static void bar(float x, float y, float w, float h, float v, u32 c) { rrect(x, y, w, h, h / 2, RGB(0xCDBE98)); if (v > .04f) rrect(x, y, fmaxf(h, w * v), h, h / 2, c); }
static u32 health(float v) { return v >= 70 ? RGB(GREEN) : v >= 45 ? RGB(BRASS) : RGB(RED); }
static void stars(float x, float y, int n) { for (int i = 0; i < 3; i++) star(x + i * 11, y, 5.5f, i < n ? RGB(BRASS) : RGB(0xCDBE98)); }
static void loco(float x, float y, int e, float k, bool flip) { // little side-on engine badge
    u32 c = RGB(ENGINES[e].body), o = RGB(INK); float s = flip ? -1 : 1;
    #define BX(a, b, w, h, col) rect(s > 0 ? x + (a) * k : x - ((a) + (w)) * k, y + (b) * k, (w) * k, (h) * k, col)
    BX(-9, -9, 18.5f, 10, o); BX(4, -12, 4, 4, o); BX(-10, -11, 8, 3, o); BX(-8, -8, 5, 8, c); BX(-3, -5, 11, 5, c); BX(1, -5, 1, 5, RGB(ENGINES[e].trim)); BX(-7, -7, 3, 3, RGB(CREAM));
    circle(x - s * 5 * k, y + 1.5f * k, 2.6f * k, o); circle(x + s * 1 * k, y + 1.5f * k, 2.6f * k, o); circle(x + s * 6 * k, y + 1.8f * k, 2.2f * k, o);
}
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
    for (int i = 0; i < N_STATIONS; i++) { float r = STATIONS[i].size + 2; circle(STATIONS[i].x, STATIONS[i].y, r + 1.5f, RGB(INK)); circle(STATIONS[i].x, STATIONS[i].y, r, RGB(CREAM)); }
    if (hl >= 0) for (int i = 0; i < LINES[hl].stops; i++) { const StationDef *s = &STATIONS[LINES[hl].st[i]]; float w = text_width(SMALL, s->name), x = s->x, y = s->y + 7; if (x - w / 2 < 4) x = 4 + w / 2; if (x + w / 2 > 396) x = 396 - w / 2; if (i & 1 && y > 60) y = s->y - 21; rrect(x - w / 2 - 4, y, w + 8, 14, 4, RGBA(CREAM, 235)); text(SMALL, x, y, CENTER, RGB(INK), "%s", s->name); }
    for (int e = 0; e < N_ENGINES; e++) if (g.eng[e].owned && g.eng[e].line >= 0) {
        float x, y; engine_xy(&g, e, &x, &y); y -= 4; if (g.eng[e].pos <= 0) x += (e % 4) * 5 - 7;
        if (g.eng[e].firstRate) star(x, y - 15, 5 + sinf(T * 4 + e) * .8f, RGB(0xFFE07A));
        const LineDef *L = &LINES[g.eng[e].line]; int n = g.eng[e].stop + g.eng[e].dir; bool flip = n >= 0 && n < L->stops && STATIONS[L->st[n]].x < STATIONS[L->st[g.eng[e].stop]].x;
        loco(x, y, e, .8f, flip); if (g.eng[e].state == ES_BROKEN || g.eng[e].state == ES_WORKSHOP) text(BODY, x + 6, y - 22, CENTER, RGB(RED), "!");
    }
    rect(0, 0, 400, 20, RGBA(INK, 235)); rect(0, 20, 400, 1.5f, RGB(BRASS));
    static const char *const dn[5] = {"Mon", "Tue", "Wed", "Thu", "Fri"};
    text(BODY, 8, 0, LEFT, RGB(CREAM), "Week %d  %s  %02d:%02d", g.now.week, dn[(g.day - 1) % 5], (int)g.minute / 60, ((int)g.minute % 60) / 10 * 10);
    text(BODY, 262, 0, RIGHT, g.money < 0 ? RGB(0xFF9080) : RGB(0xFFE07A), "\xC2\xA3%d", (int)g.money);
    text(SMALL, 338, 3, RIGHT, RGB(CREAM), "Standing"); bar(343, 7, 50, 7, g.rep / 100, health(g.rep));
    if (g.newsAge < 60 * 6 || speed == 0) { rect(0, 222, 400, 18, RGBA(INK, 225)); text(SMALL, 200, 224, CENTER, RGB(CREAM), "%s", g.news); }
}
// ---------------------------------------------------------------- bottom tabs
static void panel(void) { rect(0, 0, 320, 240, RGB(CREAM)); }
static void header(const char *t, const char *r) { text(TITLE, 10, 1, LEFT, RGB(INK), "%s", t); if (r) text(SMALL, 310, 9, RIGHT, RGB(MUTE), "%s", r); rect(10, 27, 300, 1.5f, RGB(BRASS)); }
static void tab_lines(void) {
    header("Lines", "Tap a line to see it");
    for (int l = 0; l < N_LINES; l++) {
        int y = 31 + l * 28; if (l == selLine) rrect(5, y, 310, 27, 5, RGB(PAPER));
        rrect(10, y + 5, 8, 17, 3, RGB(LINES[l].color)); text(BODY, 24, y - 1, LEFT, RGB(INK), "%s", LINES[l].name);
        if (g.line[l].owned) {
            int n = 0; for (int e = 0; e < N_ENGINES; e++) n += g.eng[e].owned && g.eng[e].line == l;
            text(SMALL, 24, y + 13, LEFT, n ? RGB(MUTE) : RGB(RED), n ? "%d engine%s working" : "No engines here!", n, n == 1 ? "" : "s");
            text(SMALL, 310, y + 1, RIGHT, RGB(INK), "Today \xC2\xA3%d", (int)g.line[l].today); text(SMALL, 310, y + 13, RIGHT, RGB(MUTE), "Yesterday \xC2\xA3%d", (int)g.line[l].yesterday);
        } else {
            text(SMALL, 24, y + 13, LEFT, RGB(MUTE), "%s", LINES[l].blurb); char b[24]; snprintf(b, sizeof b, "Build \xC2\xA3%d", LINES[l].price);
            bool join = false; for (int k = 0; k < N_LINES; k++) if (g.line[k].owned) for (int i = 0; i < LINES[k].stops; i++) join |= LINES[k].st[i] == LINES[l].st[0];
            if (!join) { text(SMALL, 310, y + 6, RIGHT, RGB(MUTE), "Not joined up yet"); }
            else if (button(228, y + 2, 82, 21, b, RGB(TEAL), g.money >= LINES[l].price) && buy_line(&g, l)) { snd_play(S_COIN, .8f, 1); selLine = l; save(); return; }
        }
        if (hit(0, y, 226, 28)) selLine = l;
    }
}
static void tab_engine_detail(int e) {
    Engine *n = &g.eng[e]; const EngineDef *E = &ENGINES[e]; char b[48];
    header(E->name, NULL); text(SMALL, 310, 9, RIGHT, RGB(MUTE), "%s  \xC2\xA3%d a day", E->wheels, E->upkeep);
    text(SMALL, 10, 31, LEFT, RGB(MUTE), "%s", E->blurb); loco(284, 60, e, 2.0f, false);
    for (int j = 0; j < N_JOBS; j++) { text(SMALL, 10 + j * 82, 47, LEFT, RGB(INK), "%s", JOBS[j]); stars(16 + j * 82, 68, job_stars(e, j)); }
    if (!n->owned) {
        text(BODY, 10, 86, LEFT, RGB(INK), "Top speed %d mph", E->mph); text(BODY, 10, 106, LEFT, RGB(INK), "Pulling power %d", (int)E->te);
        snprintf(b, sizeof b, "Buy for \xC2\xA3%d", E->price);
        if (button(10, 140, 190, 34, b, RGB(TEAL), g.money >= E->price) && buy_engine(&g, e)) { snd_play(S_COIN, .8f, 1); save(); }
        if (button(210, 140, 100, 34, "Back", RGB(INK), true)) selEng = -1;
        return;
    }
    text(SMALL, 10, 80, LEFT, RGB(INK), "Usefulness"); bar(84, 84, 120, 8, n->useful / 100, health(n->useful));
    if (n->useful >= FIRST_RATE) { star(216, 88, 7, RGB(BRASS)); text(SMALL, 226, 80, LEFT, RGB(GREEN), "First Rate!"); } else text(SMALL, 212, 80, LEFT, RGB(MUTE), "works at %d%%", (int)(engine_power(n) * 100));
    text(SMALL, 10, 95, LEFT, RGB(INK), "Condition"); bar(84, 99, 120, 8, n->cond / 100, health(n->cond)); text(SMALL, 212, 95, LEFT, RGB(MUTE), "earned \xC2\xA3%d today", (int)n->earned);
    bool shop = n->state == ES_WORKSHOP, stuck = shop || n->state == ES_BROKEN;
    if (stuck) text(BODY, 10, 116, LEFT, RGB(RED), shop ? "In the workshop until later today" : "Broken down! A service will fix it");
    else {
        int l = n->line, step = 0; if (button(10, 114, 30, 26, "<", RGB(INK), true)) step = -1;
        if (button(280, 114, 30, 26, ">", RGB(INK), true)) step = 1;
        rrect(46, 114, 228, 26, 5, RGB(PAPER)); if (l >= 0) rrect(52, 119, 8, 16, 3, RGB(LINES[l].color)); text(BODY, 160, 117, CENTER, RGB(INK), "%s", l < 0 ? "Resting in the shed" : LINES[l].name);
        if (step) { do { l += step; if (l >= N_LINES) l = -1; if (l < -1) l = N_LINES - 1; } while (l >= 0 && !g.line[l].owned); engine_assign(&g, e, l, n->job); }
        for (int j = 0; j < N_JOBS; j++) if (button(10 + j * 102, 146, 96, 24, JOBS[j], n->job == j ? RGB(TEAL) : RGB(0xC9B98F), true)) engine_assign(&g, e, n->line, j);
    }
    snprintf(b, sizeof b, "Service \xC2\xA3%d", service_cost(&g, e));
    if (button(10, 176, 118, 24, b, RGB(BRASS), !shop && g.money >= service_cost(&g, e)) && service_engine(&g, e)) snd_play(S_CLANK, .7f, 1);
    if (button(134, 176, 104, 24, "Find a quest", RGB(RED), !stuck)) { qEng = e; tab = T_QUESTS; selQuest = -1; }
    if (button(244, 176, 66, 24, "Back", RGB(INK), true)) selEng = -1;
}
static void tab_engines(void) {
    if (selEng >= 0) { tab_engine_detail(selEng); return; }
    header("Engines", "Usefulness");
    for (int e = 0; e < N_ENGINES; e++) {
        int y = 30 + e * 21; const Engine *n = &g.eng[e]; if (e & 1) rect(5, y, 310, 21, RGB(PAPER));
        loco(22, y + 14, e, .9f, false); text(BODY, 40, y, LEFT, n->owned ? RGB(INK) : RGB(MUTE), "%s", ENGINES[e].name);
        if (n->owned) {
            text(SMALL, 122, y + 3, LEFT, n->state >= ES_BROKEN ? RGB(RED) : RGB(MUTE), "%s", n->state == ES_BROKEN ? "Broken down" : n->state == ES_WORKSHOP ? "In workshop" : n->line < 0 ? "In the shed" : LINES[n->line].name);
            bar(232, y + 7, 60, 8, n->useful / 100, health(n->useful)); if (n->firstRate) star(304, y + 11, 7, RGB(BRASS));
        } else text(SMALL, 308, y + 3, RIGHT, g.money >= ENGINES[e].price ? RGB(TEAL) : RGB(MUTE), "For sale  \xC2\xA3%d", ENGINES[e].price);
        if (hit(0, y, 320, 21)) { selEng = e; snd_play(S_CLICK, .5f, 1); return; }
    }
}
static void tab_track(void) {
    Line *L = &g.line[selLine]; char b[32]; int step = 0;
    if (button(8, 4, 28, 24, "<", RGB(INK), true)) step = -1;
    if (button(284, 4, 28, 24, ">", RGB(INK), true)) step = 1;
    if (step) do selLine = (selLine + step + N_LINES) % N_LINES; while (!g.line[selLine].owned);
    if (!L->owned) { selLine = 0; return; }
    rrect(42, 4, 236, 24, 5, RGB(LINES[selLine].color)); text(BODY, 160, 6, CENTER, RGB(WHITE), "%s", LINES[selLine].name);
    text(SMALL, 10, 30, LEFT, RGB(MUTE), "Section"); text(SMALL, 157, 30, CENTER, RGB(MUTE), "Sign"); text(SMALL, 206, 30, CENTER, RGB(MUTE), "Signals"); text(SMALL, 280, 30, CENTER, RGB(MUTE), "Relay");
    for (int s = 0; s < LINES[selLine].stops - 1; s++) {
        Section *S = &L->sec[s]; int y = 45 + s * 32; bool fast = S->limit > safe_limit(S->cond); rrect(5, y, 310, 30, 5, RGB(PAPER));
        text(SMALL, 10, y + 1, LEFT, RGB(INK), "%s", STATIONS[LINES[selLine].st[s]].name); text(SMALL, 64, y + 14, LEFT, RGB(INK), "to %s", STATIONS[LINES[selLine].st[s + 1]].name); bar(10, y + 19, 48, 6, S->cond / 100, S->blocked ? RGB(RED) : health(S->cond));
        roundel(157, y + 15, 13, LIMITS[S->limit]); if (fast) text(BODY, 176, y + 5, CENTER, RGB(RED), "!"); if (hit(136, y, 44, 30)) { cycle_limit(&g, selLine, s); snd_play(S_CLICK, .5f, 1.2f); }
        if (S->signal) { rect(205, y + 5, 2, 21, RGB(INK)); rect(190, y + 6, 16, 5, RGB(RED)); rect(194, y + 6, 3, 5, RGB(WHITE)); }
        else { snprintf(b, sizeof b, "\xC2\xA3%d", signal_cost()); if (button(184, y + 4, 44, 21, b, RGB(TEAL), g.money >= signal_cost()) && buy_signal(&g, selLine, s)) snd_play(S_BELL, .6f, 1); }
        snprintf(b, sizeof b, S->blocked ? "Clear \xC2\xA3%d" : "\xC2\xA3%d", relay_cost(&g, selLine, s));
        if (button(248, y + 4, 62, 21, b, S->blocked ? RGB(RED) : RGB(BRASS), g.money >= relay_cost(&g, selLine, s) && (S->cond < 99 || S->blocked)) && relay_section(&g, selLine, s)) snd_play(S_CLANK, .7f, 1);
    }
    static const char *const cn[3] = {"None", "Regular", "Full gang"}; text(SMALL, 10, 178, LEFT, RGB(INK), "Track gang"); text(SMALL, 10, 189, LEFT, RGB(MUTE), "\xC2\xA3%d a day", crew_cost(selLine, L->crew));
    for (int i = 0; i < 3; i++) if (button(84 + i * 77, 178, 72, 22, cn[i], L->crew == i ? RGB(TEAL) : RGB(0xC9B98F), true)) L->crew = i;
}
static bool can_quest(int e) { return g.eng[e].owned && g.eng[e].state != ES_WORKSHOP && g.eng[e].state != ES_BROKEN; }
static const u32 QCOL[N_QTYPES] = {TEAL, 0xB5622F, 0x6B4A86, RED, 0xC9882A};
static void tab_quests(void) {
    if (selQuest >= 0 && !g.quest[selQuest].live) selQuest = -1;
    if (selQuest < 0) {
        header("Quests", "Recharge an engine");
        for (int i = 0; i < N_QUESTS; i++) {
            const Quest *q = &g.quest[i]; int y = 32 + i * 42; rrect(6, y, 308, 39, 6, RGB(PAPER)); if (!q->live) { text(SMALL, 160, y + 12, CENTER, RGB(MUTE), "A new quest arrives in the morning"); continue; }
            rrect(6, y, 70, 39, 6, RGB(QCOL[q->type])); text(SMALL, 41, y + 12, CENTER, RGB(WHITE), "%s", qtype_name(q->type));
            text(BODY, 83, y + 2, LEFT, RGB(INK), "%s", quest_title(q)); text(SMALL, 83, y + 21, LEFT, RGB(MUTE), "%s", LINES[q->line].name); text(SMALL, 308, y + 21, RIGHT, q->days < 2 ? RGB(RED) : RGB(MUTE), "\xC2\xA3%d   %d day%s", q->reward, q->days, q->days == 1 ? "" : "s");
            if (hit(6, y, 308, 39)) { selQuest = i; snd_play(S_CLICK, .5f, 1); return; }
        }
        return;
    }
    const Quest *q = &g.quest[selQuest]; static const char *const wn[4] = {"Fair weather", "Golden evening", "Rain: slippery", "Snow: very slippery"};
    header(quest_title(q), NULL); text_wrap(BODY, 10, 32, 300, 18, RGB(INK), quest_story(q));
    if (q->type == Q_SHUNT) text(SMALL, 10, 70, LEFT, RGB(MUTE), "Yard at %s   %s", STATIONS[LINES[q->line].st[q->from]].name, wn[q->weather]); else text(SMALL, 10, 70, LEFT, RGB(MUTE), "%s to %s   %s", STATIONS[LINES[q->line].st[q->from]].name, STATIONS[LINES[q->line].st[q->to]].name, wn[q->weather]);
    int st = 0; if (button(10, 92, 30, 42, "<", RGB(INK), true)) st = -1;
    if (button(280, 92, 30, 42, ">", RGB(INK), true)) st = 1;
    if (st || !can_quest(qEng)) for (int i = 0; i < N_ENGINES; i++) { qEng = (qEng + (st ? st : 1) + N_ENGINES) % N_ENGINES; if (can_quest(qEng)) break; }
    bool ok = can_quest(qEng); rrect(46, 92, 228, 42, 5, RGB(PAPER));
    if (ok) { loco(68, 118, qEng, 1.4f, false); text(BODY, 94, 93, LEFT, RGB(INK), "%s", ENGINES[qEng].name); stars(200, 103, job_stars(qEng, quest_job(q->type))); bar(94, 119, 100, 8, g.eng[qEng].useful / 100, health(g.eng[qEng].useful)); text(SMALL, 202, 115, LEFT, RGB(MUTE), "%d%% useful", (int)g.eng[qEng].useful); }
    else text(BODY, 160, 103, CENTER, RGB(RED), "No engine is ready");
    text(SMALL, 160, 140, CENTER, RGB(MUTE), "Score 70 or more to become a First Rate Engine");
    if (button(10, 162, 210, 36, "Climb into the cab", RGB(RED), ok)) { drive_start(&d, &g, selQuest, qEng); look = pan = back = 0; paused = briefing = true; sc = SC_DRIVE; snd_music(false); }
    if (button(228, 162, 82, 36, "Back", RGB(INK), true)) selQuest = -1;
}
static void tab_office(void) {
    header("Director's Office", NULL); text(SMALL, 10, 32, LEFT, RGB(MUTE), "Dame Odette Plume expects, by Friday night:");
    for (int i = 0; i < 2; i++) {
        int v = goal_value(&g, i), t = g.now.target[i], y = 50 + i * 34; rrect(6, y, 308, 31, 5, RGB(PAPER)); bool cash = g.now.goal[i] == G_PROFIT;
        text(BODY, 12, y, LEFT, RGB(INK), "%s", goal_text(g.now.goal[i])); text(BODY, 308, y, RIGHT, v >= t ? RGB(GREEN) : RGB(INK), cash ? "\xC2\xA3%d of \xC2\xA3%d" : "%d of %d", v, t); bar(12, y + 20, 296, 6, v < 0 ? 0 : v > t ? 1 : v / (float)t, v >= t ? RGB(GREEN) : RGB(BRASS));
    }
    text(SMALL, 10, 122, LEFT, RGB(INK), "This week   In \xC2\xA3%d   Out \xC2\xA3%d   Mishaps %d", (int)g.now.income, (int)g.now.costs, g.now.incidents);
    static const char *const sn[3] = {"Pause", "Normal", "Fast"}; for (int i = 0; i < 3; i++) if (button(10 + i * 102, 142, 96, 24, sn[i], speed == i ? RGB(TEAL) : RGB(0xC9B98F), true)) speed = i;
    if (button(10, 174, 96, 26, saved > 0 ? saveFailed ? "Not saved!" : "Saved!" : "Save", RGB(INK), true)) save();
    if (button(112, 174, 96, 26, "Options", RGB(INK), true)) { optBack = SC_ISLAND; sc = SC_OPTIONS; }
    if (button(214, 174, 96, 26, "How to play", RGB(BRASS), true)) { introPage = 1; sc = SC_INTRO; }
}
static void bottom_island(void) {
    panel(); static const char *const names[5] = {"Lines", "Engines", "Track", "Quests", "Office"};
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
static void mark_label(char *o, size_t n) {
    if (d.shunt) { snprintf(o, n, "%s", d.coupled ? "Wagons coupled" : "Light engine"); return; }
    if (d.boarding >= 0) { snprintf(o, n, "%s", d.q.type == Q_CARGO ? "Unloading..." : "Passengers boarding..."); return; }
    if (d.next < 0) { o[0] = 0; return; }
    const Mark *m = &d.mark[d.next]; int m10 = (int)fabsf(m->s - d.s); if (m10 > 30) m10 = m10 / 10 * 10;
    switch (m->type) {
        case M_LIMIT: snprintf(o, n, "%d sign in %d m", m->value, m10); break;
        case M_SIGNAL: snprintf(o, n, "Signal %s, %d m", m->clear ? "clear" : "at danger", m10); break;
        case M_WHISTLE: snprintf(o, n, "Crossing ahead: whistle in %d m", m10); break;
        default: snprintf(o, n, m->s < d.s - 3 ? "%s: %d m too far" : "%s in %d m", STATIONS[m->station].name, m10);
    }
}
static void top_drive(void) {
    float al = fabsf(look), cx = -look * 420; char a[56];
    if (al < .98f) { image(IMG_CAB, cx, 0, 1, 1); }
    if (al > .02f) { float o = (1 - al) * 110; if ((look > 0) != (back > .5f)) image(IMG_SIDE, -o, 0, 1, 1); else image(IMG_SIDE, 304 + o, 0, -1, 1); }
    char v1[12], v2[12], v3[12]; snprintf(v1, 12, "%d", (int)(fabsf(d.v) * MPH + .5f)); snprintf(v2, 12, "%d", (int)d.pressure); snprintf(v3, 12, "%d%%", (int)(d.water * 100));
    if (al < .98f) {
        gauge(cx + 200, 207, 29, fabsf(d.v) * MPH / 80, d.limit / 80.0f, "mph", v1); gauge(cx + 118, 209, 26, d.pressure / 225, .95f, "steam", v2); gauge(cx + 282, 209, 26, d.water, 2, "water", v3);
        roundel(cx + 244, 192, 11, d.shunt ? 15 : d.limit);
        text(SMALL, cx + 42, 186, CENTER, RGB(PAPER), "Time"); int left = (int)(d.par - d.time); text(BODY, cx + 42, 199, CENTER, left < 0 ? RGB(0xFF9080) : RGB(CREAM), "%s%d:%02d", left < 0 ? "-" : "", abs(left) / 60, abs(left) % 60); text(SMALL, cx + 42, 219, CENTER, RGB(MUTE), left < 0 ? "late" : "in hand");
        text(SMALL, cx + 358, 186, CENTER, RGB(PAPER), "Fire"); rrect(cx + 334, 204, 48, 10, 5, RGB(DARK)); if (d.fire > .05f) rrect(cx + 334, 204, fmaxf(10, 48 * d.fire), 10, 5, d.fire > .35f ? RGB(0xF08A2B) : RGB(RED)); text(SMALL, cx + 358, 217, CENTER, d.fire < .35f && (frame_no / 20) % 2 ? RGB(0xFF9080) : RGB(MUTE), d.fire < .35f ? "needs coal" : "burning well");
    }
    if (al > .02f) { float x = (look > 0) != (back > .5f) ? 366 : 34, y = 206 + (1 - al) * 80; gauge(x, y, 25, fabsf(d.v) * MPH / 80, d.limit / 80.0f, "mph", v1); }
    mark_label(a, sizeof a);
    if (a[0]) { float w = text_width(BODY, a), x = 200; rrect(x - w / 2 - 10, 20, w + 20, 20, 8, RGBA(INK, 200)); bool red = !d.shunt && d.next >= 0 && d.mark[d.next].type == M_SIGNAL && !d.mark[d.next].clear && d.boarding < 0; text(BODY, x, 20, CENTER, red ? RGB(0xFF9080) : RGB(CREAM), "%s", a); }
    if (d.msgT > 0) { float w = text_width(BODY, d.msg); rrect(200 - w / 2 - 10, 138, w + 20, 21, 8, RGBA(CREAM, 240)); text(BODY, 200, 138, CENTER, RGB(INK), "%s", d.msg); }
}
static float lever(int x, int y, int w, int h, float v, const char *name, u32 col) {
    text(SMALL, x + w / 2, y, CENTER, RGB(PAPER), "%s", name); y += 16; h -= 16; rrect(x + w / 2 - 6, y, 12, h, 6, RGB(0x0A181D));
    for (int i = 0; i <= 5; i++) rect(x + 4, y + 11 + (h - 22) * i / 5.0f, w - 8, 1, RGBA(PAPER, 60));
    float t = h - 22; if (pressing(x, y, w, h)) { v = 1 - (tp.y - y - 11) / t; v = v < .03f ? 0 : v > .97f ? 1 : v; }
    float ky = y + t * (1 - v); rrect(x + 2, ky + 2, w - 4, 22, 8, RGBA(0, 90)); rrect(x + 2, ky, w - 4, 22, 8, col); rrect(x + 8, ky + 4, w - 16, 3, 1.5f, RGBA(WHITE, 90)); text(SMALL, x + w / 2, ky + 6, CENTER, RGB(WHITE), "%d", (int)(v * 10 + .5f)); return v;
}
static void route_strip(void) {
    rrect(6, 4, 308, 56, 6, RGB(PAPER)); float s0 = d.s - 60, k = 292 / 900.0f; rect(12, 38, 296, 3, RGB(INK));
    for (int i = 0; i < d.nf; i++) {
        const Feat *f = &d.feat[i]; float a = 14 + (f->s0 - s0) * k, b = 14 + (f->s1 - s0) * k; if (b < 16 || a > 304) continue; if (a < 14) a = 14; if (b > 306) b = 306;
        if (f->type == FT_TUNNEL) rrect(a, 33, b - a, 12, 4, RGB(0x6E6256));
        else if (f->type == FT_BRIDGE) { rect(a, 41, b - a, 5, RGB(0x4BB0CE)); rect(a, 34, 2, 8, RGB(INK)); rect(b - 2, 34, 2, 8, RGB(INK)); rect(a, 34, b - a, 1.5f, RGB(INK)); }
        else { float m = (a + b) / 2; line(m - 4, 35, m + 4, 44, 2.5f, RGB(RED)); line(m - 4, 44, m + 4, 35, 2.5f, RGB(RED)); }
    }
    for (int i = 0; i < d.nm; i++) {
        const Mark *m = &d.mark[i]; float x = 14 + (m->s - s0) * k; if (x < 14 || x > 304) continue;
        if (m->type == M_LIMIT) roundel(x, 21, 10, m->value);
        else if (m->type == M_SIGNAL) { rect(x - 1, 14, 2, 25, RGB(INK)); circle(x, 15, 5, m->clear ? RGB(GREEN) : RGB(RED)); }
        else if (m->type == M_WHISTLE) { rect(x - 6, 15, 12, 12, RGB(BRASS)); text(SMALL, x, 14, CENTER, RGB(INK), "W"); rect(x - .5f, 27, 1, 12, RGB(INK)); }
        else { rrect(x - 26, 34, 28, 9, 3, m->value || !i ? RGB(TEAL) : RGB(0xA9A084)); float w = text_width(SMALL, STATIONS[m->station].name), tx = x - w / 2; if (tx < 10) tx = 10; if (tx + w > 310) tx = 310 - w; text(SMALL, tx, 42, LEFT, RGB(INK), "%s", STATIONS[m->station].name); }
    }
    float x = 14 + 60 * k; tri2(x + 5, 39.5f, x - 5, 34, x - 5, 45, RGB(RED));
}
static void yard_strip(void) {
    static const u32 wc[4] = {0xC8483C, 0x3A7FC4, 0xEDB52F, 0x4A9A55}; rrect(4, 4, 312, 92, 6, RGB(PAPER)); float k = 1.32f, x0 = 120;
    #define PX(s) (x0 + ((s) - YARD0) * k)
    float ry[3] = {78, 50, 22}; int cur = drive_siding(&d); float clr = PX(YARD0 + YARD_CLEAR);
    for (int i = 0; i < 3; i++) { float bx = i == 0 ? PX(YARD0) : PX(YARD0 + P2_AT); u32 c = i == cur ? RGB(TEAL) : RGB(0xA9A084); if (i < 2) line(bx, 22, bx + 20, ry[i], i == cur ? 4 : 2.5f, c); line(i < 2 ? bx + 20 : PX(YARD0), ry[i], PX(YARD0 + YARD_END), ry[i], i == cur ? 4 : 2.5f, c); rect(PX(YARD0 + YARD_END), ry[i] - 6, 3, 12, RGB(RED)); rect(clr, ry[i] - 7, 1, 14, RGB(MUTE)); }
    line(6, 22, PX(YARD0), 22, 4, RGB(TEAL));
    float bend = cur < 2 ? (cur ? P2_AT : 0) + 15 : 1e9f;
    for (int i = 0; i < d.nw; i++) { const Wagon *w = &d.wag[i]; if (w->siding < 0) continue; float x = PX(w->s), y = ry[w->siding]; rrect(x + 1, y - 6, WAGON_LEN * k - 2, 12, 2, RGB(wc[w->color])); if (w->want) { text(SMALL, x + 6, y - 7, CENTER, RGB(w->color == 2 ? INK : WHITE), "%d", w->want); if (w->want - 1 == w->siding) star(x + 7, y - 11, 5, RGB(GREEN)); } }
    #define YY(s) ((s) - YARD0 > bend ? ry[cur] : (s) - YARD0 > bend - 15 ? 22 + (ry[cur] - 22) * ((s) - YARD0 - bend + 15) / 15 : 22)
    for (int i = 0; i < d.coupled; i++) { const Wagon *w = &d.wag[d.order[i]]; float s = d.s + i * WAGON_LEN, x = PX(s), y = YY(s + 4); if (x < 6) continue; rrect(x + 1, y - 6, WAGON_LEN * k - 2, 12, 2, RGB(wc[w->color])); if (i >= d.keep) rect(x + 1, y + 7, WAGON_LEN * k - 2, 2, RGB(RED)); if (w->want) text(SMALL, x + 6, y - 7, CENTER, RGB(w->color == 2 ? INK : WHITE), "%d", w->want); }
    float ex = PX(d.s) - 11; if (ex < 16) ex = 16; loco(ex, YY(d.s - 5) + 3, d.engine, .9f, false);
    for (int i = 0; i < 2; i++) { int x = i ? 60 : 8; char b[20]; snprintf(b, sizeof b, "%s %s", i ? "B" : "A", d.points[i] ? "turn" : "ahead"); if (button(x, 46, 48, 34, b, d.points[i] ? RGB(BRASS) : RGB(INK), true) && drive_toggle_points(&d, i)) snd_play(S_CLANK, .6f, 1.3f); }
    text(SMALL, PX(YARD0) - 3, 5, CENTER, RGB(INK), "A"); text(SMALL, PX(YARD0 + P2_AT), 5, CENTER, RGB(INK), "B"); for (int i = 0; i < 3; i++) text(SMALL, 308, ry[i] - 7, CENTER, RGB(INK), "%d", i + 1);
}
// What the player should be doing right now, in one line.
static void objective(char *o, size_t n) {
    if (d.shunt) {
        int all = 0, done = 0; for (int i = 0; i < d.nw; i++) if (d.wag[i].want) { all++; done += d.wag[i].siding == d.wag[i].want - 1; }
        if (done == all) snprintf(o, n, "All sorted! Back up past points A"); else snprintf(o, n, "Numbered wagons in place: %d of %d", done, all);
        return;
    }
    int all = 0, at = 0, next = -1; for (int i = 1; i < d.nm; i++) if (d.mark[i].type == M_STATION && d.mark[i].value) { all++; if (!d.mark[i].done && next < 0) { next = i; at = all; } }
    if (next < 0) { snprintf(o, n, "Quest complete"); return; }
    const char *to = STATIONS[d.mark[next].station].name;
    if (all > 1) snprintf(o, n, "Stop at %s  (%d of %d)", to, at, all); else snprintf(o, n, d.q.type == Q_CARGO ? "Deliver to %s, no stops" : "Non-stop to %s", to);
}
static void quest_card(void) {
    char o[64]; objective(o, sizeof o); rect(0, 0, 320, 240, RGB(DARK)); rrect(6, 6, 308, 228, 8, RGB(CREAM)); rrect(14, 13, 72, 20, 6, RGB(QCOL[d.q.type])); text(SMALL, 50, 16, CENTER, RGB(WHITE), "%s", qtype_name(d.q.type));
    text(SMALL, 304, 16, RIGHT, RGB(MUTE), "%s, %s", ENGINES[d.engine].name, LINES[d.q.line].name); text(TITLE, 14, 36, LEFT, RGB(INK), "%s", quest_title(&d.q)); rect(14, 63, 292, 1.5f, RGB(BRASS));
    text_wrap(BODY, 14, 68, 292, 18, RGB(INK), quest_story(&d.q)); rrect(14, 108, 292, 24, 5, RGB(PAPER)); tri2(21, 114, 21, 126, 29, 120, RGB(RED)); text(BODY, 36, 110, LEFT, RGB(INK), "%s", o);
    int left = d.par - d.time; text(SMALL, 14, 138, LEFT, RGB(MUTE), left >= 0 ? "Time in hand %d:%02d" : "Running late by %d:%02d", abs(left) / 60, abs(left) % 60); text(SMALL, 306, 138, RIGHT, RGB(MUTE), "Reward up to \xC2\xA3%d", d.q.reward);
    text(SMALL, 14, 153, LEFT, RGB(MUTE), "Score 70 or more for a First Rate Engine.");
    if (button(14, 176, briefing ? 292 : 176, 42, briefing ? "Start the quest" : "Carry on", RGB(TEAL), true) || (kDown & KEY_A)) paused = briefing = false;
    if (!briefing && button(198, 176, 108, 42, "Give up", RGB(RED), true)) { d.state = D_DONE; d.score = 0; paused = false; }
}
static void bottom_drive(float dt) {
    rect(0, 0, 320, 240, RGB(DARK)); int y = d.shunt ? 117 : 81, h = 237 - y; 
    if (kDown & KEY_START) { paused = !paused; briefing = false; }
    if (paused) { quest_card(); snd_whistle(false); return; }
    if (d.shunt) yard_strip(); else route_strip();
    char ob[64]; objective(ob, sizeof ob); int oy = y - 19; bool qp = pressing(6, oy, 222, 17), bk2 = pressing(232, oy, 82, 17);
    rrect(6, oy, 222, 17, 5, qp ? RGB(PAPER) : RGB(CREAM)); tri2(12, oy + 4, 12, oy + 13, 18, oy + 8.5f, RGB(RED)); text(SMALL, 23, oy + 1, LEFT, RGB(INK), "%s", ob); circle(219, oy + 8.5f, 6, RGB(INK)); text(SMALL, 219, oy + 1, CENTER, RGB(CREAM), "?");
    rrect(232, oy, 82, 17, 5, bk2 ? RGB(BRASS) : RGB(0x35545C)); text(SMALL, 273, oy + 1, CENTER, bk2 ? RGB(INK) : RGB(WHITE), "Look back");
    if (hit(6, oy, 222, 17)) { paused = true; return; }
    d.regulator = lever(6, y, 58, h, d.regulator, "Regulator", RGB(RED));
    static float bk; if (d.time < .02f) bk = d.brake;
    bk = lever(70, y, 58, h, bk, "Brake", RGB(TEAL)); 
    if (kDown & KEY_DUP) d.regulator = fminf(1, d.regulator + .1f);
    if (kDown & KEY_DDOWN) d.regulator = fmaxf(0, d.regulator - .1f);
    // B is a gentle service brake while held; the lever can go further in an emergency.
    if (kHeld & KEY_B) { bk = fmaxf(bk, fminf(.55f, bk + dt * .8f)); d.regulator = fmaxf(0, d.regulator - dt * 3); } else if (kUp & KEY_B) bk = 0;
    if (d.regulator > .02f && !(kHeld & KEY_B) && kDown & KEY_DUP) bk = 0;
    d.brake = bk;
    if (d.regulator > .15f && d.brake > .4f && fabsf(d.v) < .1f && d.msgT <= 0 && d.boarding < 0) { snprintf(d.msg, sizeof d.msg, "Let the brake off!"); d.msgT = 1; }
    static const char *const rn[3] = {"Fwd", "Mid", "Back"}; text(SMALL, 162, y, CENTER, RGB(PAPER), "Reverser"); int rh = (h - 18) / 3; bool still = fabsf(d.v) < .3f;
    if (kDown & KEY_DRIGHT && still) d.reverser = d.reverser < 1 ? d.reverser + 1 : 1;
    if (kDown & KEY_DLEFT && still) d.reverser = d.reverser > -1 ? d.reverser - 1 : -1;
    for (int i = 0; i < 3; i++) if (button(136, y + 17 + i * rh, 52, rh - 4, rn[i], d.reverser == 1 - i ? RGB(BRASS) : RGB(0x35545C), true)) { if (still) d.reverser = 1 - i; else { snprintf(d.msg, sizeof d.msg, "Stop before moving the reverser"); d.msgT = 3; } }
    int bx = 196, bw = 118, n = d.shunt ? 4 : 3, bh = h / n;
    if (button(bx, y + 2, d.shunt ? 57 : bw, bh - 6, d.shunt ? "Coal" : "Shovel coal  (Y)", RGB(0x5A4A40), true) || kDown & KEY_Y) { if (d.shovel <= 0) snd_play(S_COAL, .7f, 1); drive_shovel(&d); }
    int iy = d.shunt ? y + 2 : y + 2 + bh, ix = d.shunt ? bx + 61 : bx; button(ix, iy, d.shunt ? 57 : bw, bh - 6, d.shunt ? "Water" : "Hold for water  (X)", RGB(0x2F7FA0), true); d.injector = pressing(ix, iy, d.shunt ? 57 : bw, bh - 6) || kHeld & KEY_X;
    if (opt.fireman) { if (d.fire < .65f) drive_shovel(&d); if (d.water < .5f) d.injector = true; } // the helper keeps steam up
    int wy = d.shunt ? y + 2 + bh : y + 2 + bh * 2; button(bx, wy, bw, bh - 6, "Whistle  (A)", RGB(BRASS), true); d.whistle = pressing(bx, wy, bw, bh - 6) || kHeld & KEY_A; snd_whistle(d.whistle);
    if (d.shunt) {
        int ky = y + 2 + bh * 2; if (button(bx, ky, 30, bh - 6, "-", RGB(INK), d.keep > 0)) d.keep--;
        if (button(bx + 88, ky, 30, bh - 6, "+", RGB(INK), d.keep < d.coupled)) d.keep++;
        text(SMALL, bx + 59, ky + bh / 2 - 9, CENTER, RGB(PAPER), "keep %d", d.keep);
        if (button(bx, ky + bh, bw, bh - 6, "Uncouple rest", RGB(RED), d.coupled > d.keep) || kDown & KEY_SELECT) { int c = d.coupled; drive_uncouple(&d); if (d.coupled != c) snd_play(S_CLANK, .8f, 1); }
    }
    static float side = -1; bool l = kHeld & KEY_L, r = kHeld & KEY_R, turn = (l && r) || bk2; if (l != r) side = l ? -1 : 1;
    float want = turn || (l || r) ? side : 0; back += ((turn ? 1 : 0) - back) * fminf(1, dt * 8); if (fabsf(back - turn) < .01f) back = turn; look += (want - look) * fminf(1, dt * 9); if (fabsf(look - want) < .01f) look = want;
    float pw = stick_x * .7f; pan += (pw - pan) * fminf(1, dt * 7);
    int puffs = d.puffs, coupled = d.coupled, board = d.boarding; float worst = 0; for (int i = 0; i < N_FAULTS; i++) if (i != F_SPEED) worst += d.fault[i];
    for (int i = 0; i < 2 * DEV_SPEED; i++) drive_step(&d, dt / 2);
    if (d.puffs != puffs && (d.regulator > .02f || d.slip > 0)) snd_play(S_CHUFF, .3f + .6f * d.regulator, .85f + fabsf(d.v) * .015f);
    if (d.puffs != puffs && d.regulator > .02f && drive_in_tunnel(&d, d.s)) snd_play(S_CHUFF, .35f, .6f); // echo
    if (d.coupled != coupled || d.bumped) snd_play(S_CLANK, 1, d.bumped ? .7f : 1);
    if (d.boarding >= 0 && board < 0) snd_play(S_BELL, .8f, 1); if (d.boarding < 0 && board >= 0 && d.state == D_RUN) snd_play(S_BELL, .6f, 1.5f);
    float w2 = 0; for (int i = 0; i < N_FAULTS; i++) if (i != F_SPEED) w2 += d.fault[i]; if (w2 > worst + 1.5f) snd_play(S_BAD, .7f, 1);
    if (d.state == D_DONE) snd_whistle(false);
}
// ---------------------------------------------------------------- pages
static void top_result(void) {
    rect(0, 0, 400, 240, RGB(INK)); rrect(14, 12, 372, 216, 8, RGB(CREAM)); rect(14, 48, 372, 2, RGB(BRASS)); bool win = d.score >= 70;
    text(TITLE, 200, 18, CENTER, RGB(INK), "%s", win ? "A First Rate Engine!" : d.score >= 40 ? "A fair day's work" : "Back to the shed");
    loco(90, 130, d.engine, 5, false); if (win) for (int i = 0; i < 5; i++) star(42 + i * 24, 74 - fabsf(sinf(T * 3 + i)) * 7, 8, RGB(BRASS));
    text(BODY, 90, 150, CENTER, RGB(INK), "%s", ENGINES[d.engine].name); text(SMALL, 90, 172, CENTER, RGB(MUTE), "Usefulness +%d", gain); bar(40, 192, 100, 10, g.eng[d.engine].useful / 100, health(g.eng[d.engine].useful));
    text(TITLE, 280, 54, CENTER, d.score >= 70 ? RGB(GREEN) : d.score >= 40 ? RGB(BRASS) : RGB(RED), "%d / 100", d.score);
    int y = 86, shown = 0; for (int i = 0; i < N_FAULTS; i++) if (d.fault[i] >= .5f && shown < 6) { text(SMALL, 180, y, LEFT, RGB(INK), "%s", fault_name(i)); text(SMALL, 376, y, RIGHT, RGB(RED), "-%d", (int)(d.fault[i] + .5f)); y += 17; shown++; }
    if (!shown) text(BODY, 280, 100, CENTER, RGB(GREEN), d.score ? "A perfect run!" : "Quest given up");
    text(BODY, 280, 194, CENTER, RGB(INK), "Earned \xC2\xA3%d", carry);
}
static const char *const GRADES[5] = {"Dreadful", "Disappointing", "Satisfactory", "Very good", "Outstanding"};
static void top_report(void) {
    static const char *const say[5] = {"I have read this twice, hoping it would improve.", "We can do better than this. Visit your tired engines.", "Steady work. Now let us aim a little higher.", "The passengers are smiling. So, very nearly, am I.", "Splendid! I have framed this one for the office."};
    const Report *r = &g.last; rect(0, 0, 400, 240, RGB(INK)); rrect(14, 8, 372, 224, 8, RGB(CREAM)); text(TITLE, 200, 12, CENTER, RGB(INK), "Weekly Report  No. %d", r->week); rect(30, 42, 340, 2, RGB(BRASS));
    text(BODY, 30, 50, LEFT, RGB(INK), "Money in"); text(BODY, 190, 50, RIGHT, RGB(GREEN), "\xC2\xA3%d", (int)r->income); text(BODY, 30, 70, LEFT, RGB(INK), "Money out"); text(BODY, 190, 70, RIGHT, RGB(RED), "\xC2\xA3%d", (int)r->costs);
    text(BODY, 216, 50, LEFT, RGB(INK), "Passengers"); text(BODY, 370, 50, RIGHT, RGB(INK), "%d", r->pax); text(BODY, 216, 70, LEFT, RGB(INK), "Cargo"); text(BODY, 370, 70, RIGHT, RGB(INK), "%d", r->cargo);
    for (int i = 0; i < 2; i++) { int y = 96 + i * 21; circle(38, y + 10, 7, r->met[i] ? RGB(GREEN) : RGB(0xCDBE98)); if (r->met[i]) { line(34, y + 10, 37, y + 13, 2, RGB(WHITE)); line(37, y + 13, 42, y + 6, 2, RGB(WHITE)); } text(BODY, 54, y, LEFT, RGB(INK), "%s: %d", goal_text(r->goal[i]), r->target[i]); text(BODY, 370, y, RIGHT, r->met[i] ? RGB(GREEN) : RGB(MUTE), r->met[i] ? "Done" : "Missed"); }
    rect(30, 142, 340, 1, RGB(PAPER)); text(TITLE, 200, 144, CENTER, r->grade >= 3 ? RGB(GREEN) : r->grade == 2 ? RGB(TEAL) : RGB(RED), "%s", GRADES[r->grade]); text(SMALL, 200, 176, CENTER, RGB(INK), "\"%s\"", say[r->grade]); text(SMALL, 200, 191, CENTER, RGB(MUTE), "Dame Odette Plume, Director"); text(BODY, 200, 208, CENTER, RGB(INK), "Bonus \xC2\xA3%d", r->bonus);
}
static const char *const HELP[5][2] = {
    {"Welcome aboard!", "The Merrow Island Railway is yours to manage. Run the lines, look after the track, and send me a good report every Friday.\n\nDame Odette Plume, Director"},
    {"First Rate Engines", "Engines grow less useful as they work. Take a tired engine on a quest and score 70 or more: it becomes a First Rate Engine and works at a full 100%."},
    {"Running the lines", "Give each engine a line and a job that suits it. Shunters bring in more cargo. Signals let two trains share a section. Fast signs on worn track cause mishaps."},
    {"In the cab", "Open the regulator to go, use the brake to stop. Shovel coal for steam and add water before it runs low. Hold L or R to look out, or both to look back."},
    {"Driving well", "Obey the round speed signs and stop at red signals. Whistle at yellow W boards, before each crossing. Stop level with the chequered marker. Be gentle!"},
};
static void intro(void) {
    image(IMG_TITLE, 0, 0, 1, 1); rrect(24, 20, 352, 200, 8, RGBA(CREAM, 246)); text(TITLE, 200, 26, CENTER, RGB(INK), "%s", HELP[introPage % 5][0]); rect(44, 58, 312, 2, RGB(BRASS)); text_wrap(BODY, 44, 68, 312, 21, RGB(INK), HELP[introPage % 5][1]);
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
            text(BODY, 60, y + 4, LEFT, RGB(INK), "Week %d", s->now.week); text(BODY, 256, y + 4, RIGHT, s->money < 0 ? RGB(RED) : RGB(INK), "\xC2\xA3%d", (int)s->money);
            snprintf(b, sizeof b, "%d lines, %d engines", le, en); text(SMALL, 60, y + 26, LEFT, RGB(MUTE), "%s", s->over ? "The railway has closed" : b); if (fr) { star(236, y + 34, 6, RGB(BRASS)); text(SMALL, 246, y + 26, LEFT, RGB(INK), "%d", fr); }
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
    panel(); header("Options", NULL); static Options was; static bool open; if (!open) { was = opt; open = true; }
    if (volume_row(42, "Music", &opt.music)) snd_volume();
    if (volume_row(80, "Sounds", &opt.sfx)) snd_play(S_BELL, .6f, 1);
    text(BODY, 14, 122, LEFT, RGB(INK), "Coal and water"); static const char *const n[2] = {"I'll do it", "Helper does it"};
    for (int i = 0; i < 2; i++) if (button(i ? 214 : 122, 118, i ? 94 : 86, 28, n[i], opt.fireman == i ? RGB(TEAL) : RGB(0xC9B98F), true)) opt.fireman = i;
    text(SMALL, 14, 152, LEFT, RGB(MUTE), "The helper keeps the fire hot and the boiler full.");
    if (button(60, 184, 200, 40, "Done", RGB(RED), true) || kDown & KEY_B) { if (memcmp(&was, &opt, sizeof opt)) write_file(SAVE_DIR "/options.bin", SAVE_DIR "/options.new", &opt, sizeof opt); open = false; sc = optBack; }
}
static void start_up(void) {
    storage_ready(); options_load(); snd_init(); load_all();
#ifdef DEVTOOLS // jump straight to a scene described on the SD card
    { FILE *f = fopen(SAVE_DIR "/dev.txt", "r"); int m = -1, a = 0, b = 0, c = 0, w = 0, e = 0; float at = 0, v = 0; if (f) { if (fscanf(f, "%d %d %d %d %d %d %f %f %f", &m, &a, &b, &c, &w, &e, &at, &v, &devIod) < 1) m = -1; fclose(f); }
      if (m >= 0) { game_new(&g, 5); g.seenIntro = 1; g.money = 9000; sc = SC_ISLAND; for (int i = 0; i < N_LINES; i++) g.line[i].owned = 1; for (int i = 0; i < N_ENGINES; i++) { g.eng[i].owned = i < 6; if (i > 1 && i < 6) engine_assign(&g, i, i, i % 3); } g.line[0].sec[1].signal = 1; }
      if (m >= 10) { g.eng[0].firstRate = 1; g.eng[0].useful = 97; g.eng[3].useful = 31; game_tick(&g, 700); tab = m % 5; if (m >= 15) { g.day = 5; g.minute = DAY_END - 5; g.line[0].sec[2].blocked = 1; g.line[0].sec[1].cond = 41; } selLine = a; selEng = b; selQuest = c; qEng = e; }
      else if (m >= 0) { for (int i = 0; i < 4; i++) g.line[a].sec[i].signal = 1; g.quest[0] = (Quest){.live = 1, .type = m, .line = a, .from = b, .to = c, .weather = w, .seed = 77, .reward = 250, .days = 3}; selQuest = 0; drive_start(&d, &g, 0, e); if (at > 0) d.s = at; if (d.shunt) d.points[0] = b; d.v = v; d.time = .01f; d.brake = v > 0 ? 0 : 1; d.regulator = v > 0 ? .5f : 0; for (int i = 0; i < d.nm; i++) if (d.mark[i].s < d.s - 1) d.mark[i].done = 1; sc = SC_DRIVE; } }
#endif
}
static double last;
static bool frame(void) { // false when it is time to leave
        input_poll(); double now = clock_seconds(); float dt = now - last; last = now; if (dt > .05f) dt = .05f; if (dt < 0) dt = 0; T += dt; frame_no++; if (saved > 0) saved -= dt;
        Screen was = sc; float iod = depth_slider() * .06f + devIod; snd_music(sc != SC_DRIVE);
        if (sc == SC_ISLAND && !g.reportReady && !g.over) { static const float rate[3] = {0, 9, 27}; game_tick(&g, dt * rate[speed]); }
        frame_begin();
        // The bottom screen goes first: in the cab it also moves the train.
        target(ON_BOTTOM, RGB(INK));
        switch (was) {
        case SC_TITLE: menu(); break;
        case SC_OPTIONS: options(); break;
        case SC_INTRO:
            panel(); text(BODY, 160, 60, CENTER, RGB(MUTE), "%d of 5", introPage + 1); if (button(60, 100, 200, 48, introPage < 4 ? "Next" : "To work!", RGB(RED), true) || kDown & KEY_A) { if (++introPage > 4) { introPage = 0; g.seenIntro = 1; sc = SC_ISLAND; save(); } }
            if (g.seenIntro && sc == SC_INTRO && button(110, 166, 100, 30, "Close", RGB(INK), true)) { introPage = 0; sc = SC_ISLAND; } break;
        case SC_ISLAND: bottom_island(); break;
        case SC_DRIVE: bottom_drive(dt); break;
        case SC_RESULT: panel(); if (button(60, 96, 200, 48, "Back to the railway", RGB(RED), true) || kDown & KEY_A) { sc = SC_ISLAND; tab = T_ENGINES; selEng = selQuest = -1; } break;
        case SC_REPORT: panel(); text(BODY, 160, 60, CENTER, RGB(INK), "The weekly report is in"); if (button(60, 100, 200, 48, "Yes, Director!", RGB(RED), true) || kDown & KEY_A) { g.reportReady = 0; sc = g.over ? SC_OVER : SC_ISLAND; tab = T_OFFICE; save(); } break;
        case SC_OVER: panel(); if (button(60, 96, 200, 48, "Try again", RGB(RED), true)) { new_railway(slot); g.seenIntro = 1; sc = SC_ISLAND; save(); } break;
        }
        if (was == SC_ISLAND && g.reportReady) { sc = SC_REPORT; snd_play(S_BELL, .8f, 1); }
        if (was == SC_DRIVE && d.state == D_DONE) { float m = g.now.income; gain = quest_finish(&g, selQuest, d.engine, d.score); carry = (int)(g.now.income - m); selQuest = -1; sc = SC_RESULT; snd_play(d.score >= 70 ? S_BELL : S_BAD, .9f, 1); save(); }
        // Top screen, once per eye. Only the cab view has depth.
        for (int eye = 0; eye < (iod > 0 ? 2 : 1); eye++) {
            Target t = eye ? ON_TOP_RIGHT_EYE : ON_TOP; target(t, was == SC_DRIVE ? RGB(scene_sky(d.q.weather)) : RGB(INK));
            switch (was) {
            case SC_TITLE: case SC_OPTIONS: image(IMG_TITLE, 0, 0, 1, 1); text(TITLE, 201, 13, CENTER, RGBA(INK, 160), "Merrow Island Railway"); text(TITLE, 200, 11, CENTER, RGB(CREAM), "Merrow Island Railway"); break;
            case SC_INTRO: intro(); break;
            case SC_ISLAND: top_island(); break;
            case SC_DRIVE: draw_scene(t, &d, look, back, pan, T, iod * (eye ? 1 : -1), !eye); top_drive(); break;
            case SC_RESULT: top_result(); break;
            case SC_REPORT: top_report(); break;
            case SC_OVER: rect(0, 0, 400, 240, RGB(INK)); text(TITLE, 200, 80, CENTER, RGB(CREAM), "The railway has closed"); text(BODY, 200, 120, CENTER, RGB(PAPER), "The money ran out, but the engines believe in you."); break;
            }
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
