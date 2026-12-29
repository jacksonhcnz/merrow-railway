#include "core.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAGIC 0x4d525759u
#define VERSION 4

const int LIMITS[4] = {20, 35, 50, 65};

const StationDef STATIONS[N_STATIONS] = {
    {"Gullhaven", 52, 128, 3, 2},   {"Pennywhistle", 98, 92, 2, 1}, {"Cobblewick", 150, 104, 2, 2},
    {"Merrow Cross", 206, 98, 3, 2}, {"Eastlight", 270, 112, 3, 1},
    {"Larkbeck", 128, 146, 1, 2},   {"Brinefoot", 112, 190, 2, 3},
    {"Appledown", 226, 136, 1, 3},  {"Wexcombe", 218, 178, 2, 2},
    {"Fernhollow", 196, 62, 1, 1},  {"Slatecap", 146, 48, 1, 3},
    {"Highmoor", 246, 54, 1, 1},    {"Stormhead", 298, 42, 2, 1},
    {"Tanglewood", 316, 138, 1, 2}, {"Kettle Mill", 340, 172, 2, 3}, {"Quillan Bay", 306, 206, 3, 2},
};
const LineDef LINES[N_LINES] = {
    {"Shoreline Main", true, 5, {0, 1, 2, 3, 4}, 0xE8503A, -1, 0.004f, "The backbone of the island."},
    {"Harbour Branch", false, 3, {2, 5, 6}, 0x2F7FD0, 1, 0.008f, "Fish up, holidaymakers down."},
    {"Orchard Branch", false, 3, {3, 7, 8}, 0xB04FC0, 0, 0.006f, "Apples, honey and Sunday trips."},
    {"Quarry Line", false, 3, {3, 9, 10}, 0xF2B233, 0, 0.014f, "Heavy slate and a hard climb."},
    {"Moorland Climb", false, 3, {9, 11, 12}, 0x27A08A, 0, 0.018f, "Steep, wild and beautiful."},
    {"Bay Express", true, 4, {4, 13, 14, 15}, 0xF08CA8, 1, 0.005f, "Fast track to the far shore."},
};
const EngineDef ENGINES[N_ENGINES] = {
    {"Juniper", "0-4-4T", 0x7A3B78, 0xF0C860, 45, 62, 42, 3, 1, 2, "Punctual, proud and quick to fret."},
    {"Bramwell", "0-6-0", 0xD9982B, 0x3A2E28, 35, 95, 55, 1, 3, 2, "Never hurries. Never late, either."},
    {"Pocket", "0-4-0ST", 0xE4694F, 0xFFF1D6, 25, 60, 24, 1, 2, 3, "Tiny, loud, and fond of puddles."},
    {"Old Hester", "2-4-0", 0xEAD9B0, 0x7C2430, 40, 58, 38, 2, 2, 1, "Remembers when this was all fields."},
    {"Corrie", "4-4-0", 0x1F8F98, 0xF4EBD2, 60, 80, 62, 3, 1, 1, "Lives for a clear signal."},
    {"Tamsin", "2-6-2T", 0xB5622F, 0xF6D9A0, 45, 110, 58, 2, 3, 2, "The steeper the hill, the better."},
    {"Magnus", "2-8-0", 0x3C4654, 0xE8503A, 40, 150, 86, 1, 3, 1, "Gentle giant. Hums while hauling."},
    {"Celandine", "4-6-2", 0xF3E7C4, 0xC99A2E, 65, 135, 94, 3, 2, 1, "The star of the Bay Express."},
};

const Need ENGINE_NEED[N_ENGINES] = {
    {0}, {0}, {1, {Q_SHUNT, Q_PASSENGER}, {1, 0}}, {1, {Q_PASSENGER, Q_SHUNT}, {2, 0}}, {2, {Q_EXPRESS, Q_PASSENGER}, {2, 1}},
    {3, {Q_CARGO, Q_SHUNT}, {3, 2}}, {4, {Q_RESCUE, Q_CARGO}, {2, 4}}, {6, {Q_EXPRESS, Q_SPECIAL}, {4, 3}},
};
const Need LINE_NEED[N_LINES] = {{0}, {0}, {2, {Q_PASSENGER, Q_CARGO}, {1, 1}}, {3, {Q_CARGO, Q_SHUNT}, {2, 2}}, {4, {Q_RESCUE, Q_SPECIAL}, {1, 2}}, {5, {Q_EXPRESS, Q_SPECIAL}, {3, 2}}};
const uint32_t PAINTS[N_PAINTS] = {0xC8362C, 0xE8742C, 0xF2C230, 0x5DA343, 0x1E6B45, 0x2FA7B0, 0x2B62B8, 0x1D2F5C, 0x7A4BA0, 0xE77BA6, 0xF3ECDC, 0x2B2D31};
uint32_t rnd(uint32_t *s) { uint32_t x = *s ? *s : 0x9E3779B9u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
float rndf(uint32_t *s) { return (rnd(s) >> 8) / 16777216.0f; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static void news(Game *g, const char *fmt, const char *a, const char *b) {
    snprintf(g->news, sizeof g->news, fmt, a, b);
    g->newsAge = 0;
}

float engine_power(const Engine *e) {
    float u = e->useful >= FIRST_RATE ? 1.0f : 0.35f + 0.65f * e->useful / FIRST_RATE;
    return e->cond < 40 ? u * (0.6f + e->cond / 100.0f) : u;
}
int job_stars(int e, int job) {
    return job == JOB_PASSENGER ? ENGINES[e].pax : job == JOB_CARGO ? ENGINES[e].goods : ENGINES[e].shunt;
}
int quest_job(int t) { return t == Q_CARGO ? JOB_CARGO : t == Q_SHUNT ? JOB_SHUNT : JOB_PASSENGER; }
int safe_limit(float c) { return c < 30 ? 0 : c < 50 ? 1 : c < 70 ? 2 : 3; }
float section_px(int l, int s) {
    const StationDef *a = &STATIONS[LINES[l].st[s]], *b = &STATIONS[LINES[l].st[s + 1]];
    return hypotf(a->x - b->x, a->y - b->y);
}

// ---------------------------------------------------------------- quests
static const char *const TITLES[N_QTYPES][3] = {
    {"The Market Day Stopper", "The School Run", "The Sunday Hats"},
    {"Eggs, Handle With Care", "Slate for the New Roof", "Lemonade by the Crate"},
    {"The Muddled Yard", "Wagons Before Breakfast", "A Place for Everything"},
    {"The Morning Mail", "Beat the Tide", "The Doctor's Special"},
    {"The Lantern Festival", "Snowed-In Stormhead", "The Travelling Orchestra"},
    {"Turnips in the Daisies", "The Very Muddy Puddle", "Asleep in the Haystack"},
};
static const char *const STORIES[N_QTYPES][3] = {
    {"Call at every station and stop level with the marker.", "Forty children. Every stop. No jerking.",
     "The hats are enormous. Brake gently, please."},
    {"A heavy load that breaks if you brake too hard.", "Long, heavy and slow to stop. Plan ahead.",
     "Keep it smooth or it all goes fizzy."},
    {"Someone shunted in the fog. Sort the wagons out.", "Put each marked wagon in its own siding.",
     "Couple gently. Leave the yard tidy."},
    {"Non-stop to the end of the line. Mind the signs.", "Quick, but never quicker than the signs.",
     "No stops. No dawdling. No short cuts."},
    {"Bring the lantern-bearers home by dusk.", "Take hot soup and blankets through the snow.",
     "Forty players, one very delicate harp."},
    {"Two trucks rolled into the flowers. Fetch Derrick the crane!", "Two coaches slid into a puddle. The passengers are having a picnic.",
     "A little engine slid into the hay. Not a scratch! Fetch Derrick."},
};
const char *quest_title(const Quest *q) { return TITLES[q->type][q->story % 3]; }
const char *quest_story(const Quest *q) { return STORIES[q->type][q->story % 3]; }
const char *qtype_name(int t) {
    static const char *const n[N_QTYPES] = {"Passenger", "Cargo", "Shunting", "Express", "Special", "Rescue"};
    return n[t];
}
int rescue_section(const Quest *q) { return q->to > q->from ? q->to - 1 : q->to; }
static void make_rescue(Game *g, int i, int l, int s) { // somebody needs a hand in section s
    Quest *q = &g->quest[i]; int last = LINES[l].stops - 1; bool back = rnd(&g->rng) & 1;
    memset(q, 0, sizeof *q);
    q->live = 1; q->type = Q_RESCUE; q->line = l; q->story = rnd(&g->rng) % 3; q->seed = rnd(&g->rng) | 1;
    if (back) { q->to = s; q->from = s + 2 > last ? last : s + 2; } else { q->to = s + 1; q->from = s < 1 ? 0 : s - 1; }
    static const Weather wx[4] = {W_CLEAR, W_CLEAR, W_SUNSET, W_RAIN};
    q->weather = wx[rnd(&g->rng) % 4]; q->days = 4 + rnd(&g->rng) % 2;
}
static void make_quest(Game *g, int i) { // a new job for engine i
    Quest *q = &g->quest[i];
    memset(q, 0, sizeof *q);
    // Keep the board varied: pick a type that is not already on it.
    int t, tries = 0;
    bool dup;
    // Half the time, choose something the next engine or line is waiting for.
    int want[2 * (N_ENGINES + N_LINES)], nw = 0;
    for (int k = 0; k < N_ENGINES + N_LINES; k++) {
        bool eng = k < N_ENGINES; int id = eng ? k : k - N_ENGINES; if (eng ? g->eng[id].owned : g->line[id].owned) continue;
        const Need *n = eng ? &ENGINE_NEED[id] : &LINE_NEED[id];
        for (int j = 1; j < 3; j++) if (need_have(g, n, j) < need_want(n, j)) want[nw++] = n->type[j - 1];
    }
    do {
        t = nw && rnd(&g->rng) & 1 ? want[rnd(&g->rng) % nw] : (int)(rnd(&g->rng) % N_QTYPES); dup = false;
        for (int k = 0; k < N_QUESTS; k++) if (k != i && g->quest[k].live && g->quest[k].type == t) dup = true;
    } while (dup && ++tries < 24);
    int l; do l = rnd(&g->rng) % N_LINES; while (!g->line[l].owned);
    if (g->eng[i].line >= 0 && rnd(&g->rng) & 1) l = g->eng[i].line; // often on the line it knows best
    if (t == Q_RESCUE) { make_rescue(g, i, l, rnd(&g->rng) % (LINES[l].stops - 1)); return; }
    q->live = 1; q->type = t; q->line = l; q->story = rnd(&g->rng) % 3; q->seed = rnd(&g->rng) | 1;
    int n = LINES[l].stops - 1, len = n > 3 ? 3 : n, a = n > len ? rnd(&g->rng) % (n - len + 1) : 0;
    bool back = rnd(&g->rng) & 1;
    q->from = back ? a + len : a; q->to = back ? a : a + len;
    static const Weather wx[8] = {W_CLEAR, W_CLEAR, W_CLEAR, W_SUNSET, W_RAIN, W_SNOW, W_FOG, W_LEAVES};
    q->weather = wx[rnd(&g->rng) % (t == Q_SHUNT ? 5 : 8)]; // the yard is kept swept
    if (t == Q_SPECIAL) q->weather = q->story == 0 ? W_SUNSET : q->story == 1 ? W_SNOW : W_CLEAR;
    q->days = 3 + rnd(&g->rng) % 3;
}
static void unlock(Game *g);
int quest_finish(Game *g, int qi, int e, int score) {
    Quest *q = &g->quest[qi];
    Engine *en = &g->eng[e];
    float before = en->useful;
    if (score >= 40 && g->done[q->type] < 999) g->done[q->type]++;
    if (score >= 70) { g->earned |= 1u << e; en->useful = 100; en->firstRate = 1; news(g, "%s is a First Rate Engine!", ENGINES[e].name, ""); }
    else en->useful = clampf(en->useful + (score >= 40 ? score * 0.5f : 5), 0, 100);
    en->cond = clampf(en->cond - 3, 0, 100);
    if (score >= 40) {
        g->now.quests++;
        g->rep = clampf(g->rep + (score - 30) / 14.0f, 0, 100);
        Section *S = &g->line[q->line].sec[rescue_section(q)];
        if (q->type == Q_RESCUE && S->blocked) { S->blocked = 0; if (S->cond < 55) S->cond = 55; news(g, "Derrick has cleared the %s. Hooray!", LINES[q->line].name, ""); }
    } else g->rep = clampf(g->rep - 3, 0, 100);
    q->live = score < 40; if (q->live && q->days < 2) q->days = 2; // it waits for another go
    g->care[e].clean = clampf(g->care[e].clean - 8, 0, 100); g->care[e].oil = clampf(g->care[e].oil - 8, 0, 100);
    unlock(g);
    return (int)(en->useful - before + 0.5f);
}

// ---------------------------------------------------------------- weather
int kit_for(int w) { return w == W_SNOW ? KIT_PLOUGH : w == W_FOG ? KIT_LAMP : w == W_LEAVES ? KIT_BRUSH : KIT_NONE; }
const char *kit_name(int k) { static const char *const n[N_KITS] = {"Nothing", "Snow plough", "Fog lamp", "Rail brushes"}; return n[k]; }
const char *weather_name(int w) { static const char *const n[N_WEATHERS] = {"Fair", "Golden evening", "Rain", "Snow", "Fog", "Fallen leaves"}; return n[w]; }
void engine_fit(Game *g, int e, int kit) { g->eng[e].kit = kit; }
float weather_pace(const Game *g, int e) {
    const Engine *n = &g->eng[e]; if (n->line < 0) return 1;
    int w = g->line[n->line].weather, k = kit_for(w);
    if (!k) return n->kit ? 0.93f : 1; // a fitting is extra weight on a fine day
    if (n->kit == k) return 1;
    // One engine with the right fitting clears the way for the rest.
    for (int i = 0; i < N_ENGINES; i++) { const Engine *o = &g->eng[i]; if (o->owned && o->line == n->line && o->kit == k && (o->state == ES_RUNNING || o->state == ES_STATION)) return 0.88f; }
    return w == W_SNOW ? 0.5f : 0.65f;
}
static void new_weather(Game *g) {
    int told = -1;
    for (int l = 0; l < N_LINES; l++) {
        Line *L = &g->line[l]; L->weather = L->forecast; L->forecast = W_CLEAR;
        if (rnd(&g->rng) % 100 < 18) { uint32_t r = rnd(&g->rng) % 4; L->forecast = r == 0 ? W_FOG : r == 1 ? W_LEAVES : LINES[l].coast && r == 2 ? W_FOG : W_SNOW; }
        if (L->owned && kit_for(L->weather)) told = l;
    }
    if (told >= 0) {
        static const char *const f[N_WEATHERS] = {[W_SNOW] = "Snow on the %s! Fit a snow plough.", [W_FOG] = "Fog on the %s! Fit a fog lamp.", [W_LEAVES] = "Leaves on the %s! Fit rail brushes."};
        news(g, f[g->line[told].weather], LINES[told].name, "");
    }
}

// ---------------------------------------------------------------- goals
const char *goal_text(int t) {
    static const char *const n[N_GOALS] = {"Carry passengers", "Deliver cargo", "Finish jobs", "Keep engines First Rate"};
    return n[t];
}
int goal_value(const Game *g, int i) {
    const Report *r = &g->now;
    switch (r->goal[i]) {
        case G_PASSENGERS: return r->pax;
        case G_CARGO: return r->cargo;
        case G_QUESTS: return r->quests;
        default: { int n = 0; for (int e = 0; e < N_ENGINES; e++) n += g->eng[e].owned && g->eng[e].firstRate; return n; }
    }
}
static void new_week(Game *g, int week) {
    memset(&g->now, 0, sizeof g->now);
    g->now.week = week;
    int own = 0;
    for (int i = 0; i < N_ENGINES; i++) own += g->eng[i].owned;
    g->now.goal[0] = week % 2 ? G_PASSENGERS : G_CARGO;
    g->now.goal[1] = week % 2 ? G_QUESTS : G_FIRST;
    for (int i = 0; i < 2; i++) switch (g->now.goal[i]) {
        case G_PASSENGERS: g->now.target[i] = 350 + 220 * own; break;
        case G_CARGO: g->now.target[i] = 100 + 70 * own; break;
        case G_QUESTS: g->now.target[i] = 2; break;
        default: g->now.target[i] = 1 + own / 3; break;
    }
}
static void end_week(Game *g) {
    Report *r = &g->now;
    int pts = 0;
    for (int i = 0; i < 2; i++) if ((r->met[i] = goal_value(g, i) >= r->target[i])) pts += 2;
    if (g->rep >= 50) pts++;
    float use = 0; int own = 0; for (int e = 0; e < N_ENGINES; e++) if (g->eng[e].owned) { own++; use += g->eng[e].useful; }
    if (use >= 60 * own) pts++; // well looked after
    if (r->incidents == 0) pts++; else if (r->incidents > 2) pts--;
    r->grade = pts >= 6 ? 4 : pts >= 5 ? 3 : pts >= 3 ? 2 : pts >= 2 ? 1 : 0;
    g->rep = clampf(g->rep + (r->grade - 2) * 4, 0, 100); r->standing = (int)(g->rep + .5f);
    g->last = *r;
    g->reportReady = 1;
    new_week(g, r->week + 1);
}

// ---------------------------------------------------------------- setup
void game_new(Game *g, uint32_t seed) {
    memset(g, 0, sizeof *g);
    g->magic = MAGIC; g->version = VERSION; g->rng = seed ? seed : 1;
    g->day = 1; g->minute = DAY_START; g->rep = 45;
    for (int l = 0; l < N_LINES; l++) {
        Line *L = &g->line[l];
        L->owned = l < 2; L->crew = 1;
        for (int s = 0; s < MAX_SEC; s++) L->sec[s] = (Section){1, 0, 0, 78 + rndf(&g->rng) * 14};
        for (int s = 0; s < LINES[l].stops; s++) { L->pax[s] = 25; L->cargo[s] = 8; }
    }
    for (int e = 0; e < N_ENGINES; e++) { g->eng[e] = (Engine){.line = -1, .dir = 1, .useful = 60, .cond = 90}; g->care[e] = (Care){.clean = 60, .oil = 55}; }
    g->eng[0].owned = g->eng[1].owned = 1;
    g->eng[0].useful = 72; g->eng[1].useful = 64;
    engine_assign(g, 0, 0, JOB_PASSENGER);
    engine_assign(g, 1, 1, JOB_CARGO);
    new_week(g, 1);
    // The first quest is always a short, sunny one to learn on.
    g->quest[0] = (Quest){.live = 1, .type = Q_PASSENGER, .line = 1, .from = 0, .to = 2, .weather = W_CLEAR,
                          .story = 0, .seed = 77, .days = 9};
    // The other engine starts with a rescue.
    make_rescue(g, 1, 0, 1); g->quest[1].weather = W_CLEAR;
    news(g, "Welcome to %s Railway!", "Merrow Island", "");
}
void game_upgrade(Game *g) {
    if (g->magic != MAGIC || g->version < 1 || g->version >= VERSION) return;
    if (g->version == 1) {
        // Version 1 had no weather or fittings, and left those bytes unset.
        for (int e = 0; e < N_ENGINES; e++) g->eng[e].kit = KIT_NONE;
        for (int l = 0; l < N_LINES; l++) g->line[l].weather = g->line[l].forecast = W_CLEAR;
        // Nor milestones: what you own stays yours, and First Rate engines count.
        memset(g->done, 0, sizeof g->done); g->earned = 0;
        for (int e = 0; e < N_ENGINES; e++) { g->care[e] = (Care){.clean = 60, .oil = 55}; if (g->eng[e].owned && g->eng[e].firstRate) g->earned |= 1u << e; }
    }
    if (g->version < 3) { // Money, until now. Counts that were in pounds start afresh.
        int own = 0; for (int e = 0; e < N_ENGINES; e++) { g->eng[e].carried = 0; own += g->eng[e].owned; }
        for (int l = 0; l < N_LINES; l++) { g->line[l].today = g->line[l].yesterday = 0; g->line[l].crew = 1; }
        for (int i = 0; i < 2; i++) { if (g->now.goal[i] == G_FIRST) g->now.target[i] = 1 + own / 3; if (g->last.goal[i] == G_FIRST) g->last.target[i] = 1 + own / 3; }
        g->jobs = g->unused2 = 0; g->unused = 0; g->last.standing = (int)g->rep;
    }
    // Four jobs that anyone could take are handed out, and every other engine gets a new one.
    memset(g->quest, 0, sizeof g->quest); int k = 0;
    for (int e = 0; e < N_ENGINES; e++) if (g->eng[e].owned) {
        while (k < 4 && !g->shared[k].live) k++;
        if (k < 4) g->quest[e] = g->shared[k++]; else make_quest(g, e);
    }
    if (g->version == 1) { int e = N_ENGINES - 1; while (e && !g->eng[e].owned) e--; make_rescue(g, e, 0, g->rng % 4); }
    memset(g->shared, 0, sizeof g->shared); g->version = VERSION;
}
bool game_valid(const Game *g) {
    if (g->magic != MAGIC || g->version != VERSION) return false;
    if (!(g->minute >= 0 && g->minute <= 1440) || !(g->rep >= 0 && g->rep <= 100)) return false;
    for (int e = 0; e < N_ENGINES; e++) {
        const Engine *n = &g->eng[e];
        for (int i = 0; i < 3; i++) if (g->care[e].paint[i] > N_PAINTS) return false;
        if (!(g->care[e].clean >= 0 && g->care[e].clean <= 100 && g->care[e].oil >= 0 && g->care[e].oil <= 100)) return false;
        if (n->line < -1 || n->line >= N_LINES || n->job >= N_JOBS || n->kit >= N_KITS || n->state > ES_WORKSHOP) return false;
        if (n->line >= 0 && (n->stop < 0 || n->stop >= LINES[n->line].stops || (n->dir != 1 && n->dir != -1))) return false;
        if (n->line >= 0 && n->state == ES_RUNNING && (n->stop + n->dir < 0 || n->stop + n->dir >= LINES[n->line].stops)) return false;
    }
    for (int l = 0; l < N_LINES; l++) {
        if (g->line[l].crew > 2 || g->line[l].weather >= N_WEATHERS || g->line[l].forecast >= N_WEATHERS) return false;
        for (int s = 0; s < MAX_SEC; s++) if (g->line[l].sec[s].limit > 3) return false;
    }
    for (int q = 0; q < N_QUESTS; q++) if (g->quest[q].live) {
        const Quest *k = &g->quest[q];
        if (k->type >= N_QTYPES || k->weather >= N_WEATHERS || k->line >= N_LINES || k->from >= LINES[k->line].stops || k->to >= LINES[k->line].stops || k->from == k->to) return false;
    }
    for (int i = 0; i < 2; i++) if (g->now.goal[i] >= N_GOALS || g->last.goal[i] >= N_GOALS) return false;
    return g->last.grade >= 0 && g->last.grade <= 4 && memchr(g->news, 0, sizeof g->news) != NULL;
}

// ---------------------------------------------------------------- player actions
bool engine_assign(Game *g, int e, int l, int job) {
    Engine *n = &g->eng[e];
    if (!n->owned || n->state == ES_WORKSHOP || n->state == ES_BROKEN || (l >= 0 && !g->line[l].owned)) return false;
    if (n->line == l) { if (n->job != job) { n->job = job; n->load = 0; } return true; }
    *n = (Engine){.owned = 1, .job = job, .state = ES_STATION, .firstRate = n->firstRate, .kit = n->kit, .line = l, .stop = 0,
                  .dir = 1, .useful = n->useful, .cond = n->cond, .timer = 5, .carried = n->carried};
    return true;
}
int first_rates(const Game *g) { return __builtin_popcount(g->earned); }
int need_have(const Game *g, const Need *n, int i) { return i ? g->done[n->type[i - 1]] : first_rates(g); }
int need_want(const Need *n, int i) { return i ? n->n[i - 1] : n->first; }
bool need_met(const Game *g, const Need *n) { for (int i = 0; i < 3; i++) if (need_have(g, n, i) < need_want(n, i)) return false; return true; }
bool line_joins(const Game *g, int l) { // a line must join one already open
    for (int k = 0; k < N_LINES; k++) if (g->line[k].owned) for (int i = 0; i < LINES[k].stops; i++) if (LINES[k].st[i] == LINES[l].st[0]) return true;
    return false;
}
static void unlock(Game *g) {
    for (int l = 0; l < N_LINES; l++) if (!g->line[l].owned && line_joins(g, l) && need_met(g, &LINE_NEED[l])) { g->line[l].owned = 1; news(g, "The %s is open!", LINES[l].name, ""); }
    for (int e = 0; e < N_ENGINES; e++) if (!g->eng[e].owned && need_met(g, &ENGINE_NEED[e])) {
        g->eng[e] = (Engine){.owned = 1, .line = -1, .dir = 1, .useful = 60, .cond = 100}; make_quest(g, e);
        news(g, "%s has joined the railway!", ENGINES[e].name, "");
    }
}
uint32_t engine_paint(const Game *g, int e, int part) {
    int p = g->care[e].paint[part]; if (p) return PAINTS[p - 1];
    return part == 0 ? ENGINES[e].body : part == 1 ? ENGINES[e].trim : 0x8E2F28;
}
void engine_cleaned(Game *g, int e) { // a shine cheers a tired engine up, but only a quest makes it First Rate
    Engine *n = &g->eng[e]; float gain = (100 - g->care[e].clean) * .1f; g->care[e].clean = 100;
    if (n->useful < FIRST_RATE - 1) n->useful = clampf(n->useful + gain, 0, FIRST_RATE - 1);
}
void engine_oiled(Game *g, int e) { Engine *n = &g->eng[e]; n->cond = clampf(n->cond + (100 - g->care[e].oil) * .1f, 0, 100); g->care[e].oil = 100; }
bool service_engine(Game *g, int e) { // free, but it takes a few hours
    Engine *n = &g->eng[e]; if (!n->owned || n->state == ES_WORKSHOP) return false;
    if (n->line >= 0 && n->state == ES_RUNNING) { n->pos = 0; } // towed back to the last station
    n->state = ES_WORKSHOP; n->timer = 240; n->load = 0;
    return true;
}
int gang_left(const Game *g) { return g->jobs < GANG_JOBS ? GANG_JOBS - g->jobs : 0; }
void gang_send(Game *g, int l) { for (int i = 0; i < N_LINES; i++) g->line[i].crew = i == l ? 2 : 1; }
bool relay_section(Game *g, int l, int s) {
    if (!g->line[l].owned || !gang_left(g)) return false;
    g->jobs++; g->line[l].sec[s].cond = 100; g->line[l].sec[s].blocked = 0;
    return true;
}
bool build_signal(Game *g, int l, int s) {
    if (!g->line[l].owned || g->line[l].sec[s].signal || !gang_left(g)) return false;
    g->jobs++; g->line[l].sec[s].signal = 1;
    return true;
}
const char *quest_helps(const Game *g, int type) {
    const char *best = NULL; int least = 999;
    for (int k = 0; k < N_ENGINES + N_LINES; k++) {
        bool eng = k < N_ENGINES; int id = eng ? k : k - N_ENGINES, left = 0; bool uses = false; if (eng ? g->eng[id].owned : g->line[id].owned) continue;
        const Need *n = eng ? &ENGINE_NEED[id] : &LINE_NEED[id];
        for (int i = 0; i < 3; i++) { int d = need_want(n, i) - need_have(g, n, i); if (d > 0) { left += d; if (i && n->type[i - 1] == type) uses = true; } }
        if (uses && left < least) { least = left; best = eng ? ENGINES[id].name : LINES[id].name; }
    }
    return best;
}
void cycle_limit(Game *g, int l, int s) { g->line[l].sec[s].limit = (g->line[l].sec[s].limit + 1) % 4; }

// ---------------------------------------------------------------- running the railway
static int sec_of(const Engine *n) { return n->dir > 0 ? n->stop : n->stop - 1; }

static void depart(Game *g, int e) {
    Engine *n = &g->eng[e]; Line *L = &g->line[n->line];
    int last = LINES[n->line].stops - 1;
    if (n->stop <= 0) n->dir = 1; else if (n->stop >= last) n->dir = -1;
    int s = sec_of(n), busy = 0;
    if (L->sec[s].blocked) { n->timer = 10; return; }
    for (int k = 0; k < N_ENGINES; k++) {
        const Engine *o = &g->eng[k];
        if (k != e && o->owned && o->line == n->line && (o->state == ES_RUNNING || o->state == ES_BROKEN) && o->pos > 0 && sec_of(o) == s) busy++;
    }
    // Without signals only one train may use a section; signals let a second follow.
    if (busy > (L->sec[s].signal ? 1 : 0)) { n->timer = 4; return; }
    float p = engine_power(n);
    int stars = job_stars(e, n->job);
    if (n->job == JOB_PASSENGER) {
        int cap = (int)((30 + 15 * stars) * p);
        n->load = L->pax[n->stop] < cap ? (int)L->pax[n->stop] : cap;
        L->pax[n->stop] -= n->load;
    } else {
        int cap = (int)((6 + 6 * stars) * p);
        n->load = L->cargo[n->stop] < cap ? (int)L->cargo[n->stop] : cap;
        L->cargo[n->stop] -= n->load;
    }
    n->state = ES_RUNNING; n->pos = 0.001f;
}
static void arrive(Game *g, int e) {
    Engine *n = &g->eng[e]; Line *L = &g->line[n->line];
    int s = sec_of(n); Section *S = &L->sec[s];
    L->today += n->load; n->carried += n->load;
    if (n->job == JOB_PASSENGER && n->load && g->care[e].clean >= 80) g->rep = clampf(g->rep + .02f, 0, 100); // people like a shiny engine
    if (n->job == JOB_PASSENGER) g->now.pax += n->load; else g->now.cargo += n->load;
    S->cond = clampf(S->cond - (0.28f + 0.16f * S->limit) * (0.6f + ENGINES[e].mass / 100.0f), 0, 100);
    n->useful = clampf(n->useful - 0.42f, 0, 100);
    if (n->useful < FIRST_RATE) n->firstRate = 0;
    Care *c = &g->care[e]; c->clean = clampf(c->clean - .3f, 0, 100); c->oil = clampf(c->oil - .35f, 0, 100);
    n->cond = clampf(n->cond - (c->oil >= 70 ? .28f : c->oil < 25 ? .55f : .38f), 0, 100);
    n->stop += n->dir; n->pos = 0; n->load = 0; n->state = ES_STATION; n->timer = 8;
    int risk = S->limit - safe_limit(S->cond);
    if (risk > 0 && rndf(&g->rng) < 0.035f * risk) {
        S->blocked = 1; n->cond = clampf(n->cond - 15, 0, 100);
        g->now.incidents++; g->rep = clampf(g->rep - 5, 0, 100);
        // Derrick can put it right, or the track gang can be paid to.
        int q = -1, best = 1 << 20; // a friend with nothing else on, or whose own job can best wait
        for (int i = 0; i < N_ENGINES; i++) if (i != e && g->eng[i].owned) { const Quest *o = &g->quest[i]; int v = !o->live ? 0 : (o->type == Q_RESCUE ? 100 : 1) + o->days; if (v < best) { best = v; q = i; } }
        if (q >= 0) make_rescue(g, q, n->line, s);
        news(g, "%s slid off near %s. Everyone is fine! See Jobs.", ENGINES[e].name, STATIONS[LINES[n->line].st[n->stop]].name);
    } else if (n->cond < 35 && rndf(&g->rng) < 0.05f) {
        n->state = ES_BROKEN; n->timer = 180; g->now.incidents++; g->rep = clampf(g->rep - 2, 0, 100);
        news(g, "%s needs a rest. A service is due.", ENGINES[e].name, "");
    }
}
static void new_day(Game *g) {
    g->jobs = 0;
    for (int e = 0; e < N_ENGINES; e++) if (g->eng[e].owned) {
        g->eng[e].carried = 0;
        if (g->eng[e].line >= 0) g->eng[e].useful = clampf(g->eng[e].useful - 1.5f, 0, 100);
        if (g->eng[e].useful < FIRST_RATE) g->eng[e].firstRate = 0;
    }
    static const float heal[3] = {0, 2.2f, 5.5f};
    for (int l = 0; l < N_LINES; l++) if (g->line[l].owned) {
        Line *L = &g->line[l];
        L->yesterday = L->today; L->today = 0;
        for (int s = 0; s < LINES[l].stops - 1; s++) if (!L->sec[s].blocked) {
            float cap = L->crew == 2 ? 95 : 80;
            if (L->sec[s].cond < cap) L->sec[s].cond = clampf(L->sec[s].cond + heal[L->crew], 0, cap);
        }
    }
    for (int i = 0; i < N_QUESTS; i++) if (g->eng[i].owned) {
        Quest *q = &g->quest[i]; bool needed = q->live && q->type == Q_RESCUE && g->line[q->line].sec[rescue_section(q)].blocked; // these wait as long as it takes
        if (q->live && !needed && --q->days <= 0) q->live = 0;
        if (!g->quest[i].live) make_quest(g, i);
    }
    new_weather(g);
    if (g->day % DAYS_PER_WEEK == 0) end_week(g);
    g->day++; g->minute = DAY_START;
}
static void step(Game *g, float dt) {
    g->minute += dt; g->newsAge += dt;
    float mood = 0.55f + 0.9f * g->rep / 100.0f;
    for (int l = 0; l < N_LINES; l++) if (g->line[l].owned) {
        Line *L = &g->line[l];
        float shunt = 0;
        for (int e = 0; e < N_ENGINES; e++) {
            const Engine *n = &g->eng[e];
            if (n->owned && n->line == l && n->job == JOB_SHUNT && n->state == ES_STATION) shunt += engine_power(n) * job_stars(e, JOB_SHUNT);
        }
        for (int i = 0; i < LINES[l].stops; i++) {
            const StationDef *S = &STATIONS[LINES[l].st[i]];
            L->pax[i] = clampf(L->pax[i] + dt * 0.055f * S->size * mood, 0, 60 + 40 * S->size);
            L->cargo[i] = clampf(L->cargo[i] + dt * 0.016f * S->goods * mood * (1 + 0.45f * shunt), 0, 20 + 16 * S->goods);
        }
    }
    for (int e = 0; e < N_ENGINES; e++) {
        Engine *n = &g->eng[e];
        if (!n->owned) continue;
        if (n->state == ES_WORKSHOP) {
            if ((n->timer -= dt) <= 0) { n->cond = 100; n->state = ES_STATION; n->timer = 5; news(g, "%s is out of the workshop.", ENGINES[e].name, ""); }
            continue;
        }
        if (n->line < 0) continue;
        if (n->state == ES_BROKEN) { if ((n->timer -= dt) <= 0) { n->state = ES_STATION; n->cond += 12; n->timer = 5; } continue; }
        if (n->job == JOB_SHUNT && n->state == ES_STATION) {
            // Yard work brings more cargo for everyone else on the line.
            n->useful = clampf(n->useful - dt * 0.004f, 0, 100); n->cond = clampf(n->cond - dt * 0.003f, 0, 100);
            if (n->useful < FIRST_RATE) n->firstRate = 0;
            continue;
        }
        if (n->state == ES_STATION) { if ((n->timer -= dt) <= 0) depart(g, e); continue; }
        int s = sec_of(n); const Section *S = &g->line[n->line].sec[s];
        float mph = ENGINES[e].mph * (n->job == JOB_CARGO ? 0.8f : 1.0f) * (0.4f + 0.6f * engine_power(n));
        if (LINES[n->line].grade > 0.01f && ENGINES[e].te < 90) mph *= 0.75f;
        if (mph > LIMITS[S->limit]) mph = LIMITS[S->limit];
        if (S->cond < 45) mph *= 0.7f;
        mph *= weather_pace(g, e);
        n->pos += dt * mph / (section_px(n->line, s) * 32.0f);
        if (n->pos >= 1) arrive(g, e);
    }
    if (g->minute >= DAY_END) new_day(g);
}
void game_tick(Game *g, float m) {
    while (m > 0 && !g->reportReady) { float d = m > 1 ? 1 : m; step(g, d); m -= d; }
}
void engine_xy(const Game *g, int e, float *x, float *y) {
    const Engine *n = &g->eng[e];
    const LineDef *L = &LINES[n->line < 0 ? 0 : n->line];
    const StationDef *a = &STATIONS[L->st[n->line < 0 ? 0 : n->stop]], *b = a;
    if (n->line >= 0 && n->pos > 0) b = &STATIONS[L->st[n->stop + n->dir]];
    *x = a->x + (b->x - a->x) * n->pos; *y = a->y + (b->y - a->y) * n->pos;
}
