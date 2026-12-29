#include "core.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

#define MAGIC 0x4d525759u
#define VERSION 1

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
    {"Shoreline Main", true, 5, {0, 1, 2, 3, 4}, 0, 0xE8503A, -1, 0.004f, "The backbone of the island."},
    {"Harbour Branch", false, 3, {2, 5, 6}, 0, 0x2F7FD0, 1, 0.008f, "Fish up, holidaymakers down."},
    {"Orchard Branch", false, 3, {3, 7, 8}, 2400, 0xB04FC0, 0, 0.006f, "Apples, cider and Sunday trips."},
    {"Quarry Line", false, 3, {3, 9, 10}, 3800, 0xF2B233, 0, 0.014f, "Heavy slate and a hard climb."},
    {"Moorland Climb", false, 3, {9, 11, 12}, 5600, 0x27A08A, 0, 0.018f, "Steep, wild and beautiful."},
    {"Bay Express", true, 4, {4, 13, 14, 15}, 8500, 0xF08CA8, 1, 0.005f, "Fast track to the far shore."},
};
const EngineDef ENGINES[N_ENGINES] = {
    {"Juniper", "0-4-4T", 0x7A3B78, 0xF0C860, 45, 62, 42, 3, 1, 2, 0, 45, "Punctual, proud and quick to fret."},
    {"Bramwell", "0-6-0", 0xD9982B, 0x3A2E28, 35, 95, 55, 1, 3, 2, 0, 50, "Never hurries. Never late, either."},
    {"Pocket", "0-4-0ST", 0xE4694F, 0xFFF1D6, 25, 60, 24, 1, 2, 3, 1100, 25, "Tiny, loud, and fond of puddles."},
    {"Old Hester", "2-4-0", 0xEAD9B0, 0x7C2430, 40, 58, 38, 2, 2, 1, 1600, 40, "Remembers when this was all fields."},
    {"Corrie", "4-4-0", 0x1F8F98, 0xF4EBD2, 60, 80, 62, 3, 1, 1, 2800, 70, "Lives for a clear signal."},
    {"Tamsin", "2-6-2T", 0xB5622F, 0xF6D9A0, 45, 110, 58, 2, 3, 2, 3600, 75, "The steeper the hill, the better."},
    {"Magnus", "2-8-0", 0x3C4654, 0xE8503A, 40, 150, 86, 1, 3, 1, 5200, 95, "Gentle giant. Hums while hauling."},
    {"Celandine", "4-6-2", 0xF3E7C4, 0xC99A2E, 65, 135, 94, 3, 2, 1, 7800, 130, "The star of the Bay Express."},
};

uint32_t rnd(uint32_t *s) { uint32_t x = *s ? *s : 0x9E3779B9u; x ^= x << 13; x ^= x >> 17; x ^= x << 5; return *s = x; }
float rndf(uint32_t *s) { return (rnd(s) >> 8) / 16777216.0f; }
static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }

static void news(Game *g, const char *fmt, const char *a, const char *b) {
    snprintf(g->news, sizeof g->news, fmt, a, b);
    g->newsAge = 0;
}
static void spend(Game *g, float v) { g->money -= v; g->now.costs += v; }
static void earn(Game *g, float v) { g->money += v; g->now.income += v; }

float engine_power(const Engine *e) {
    float u = e->useful >= FIRST_RATE ? 1.0f : 0.35f + 0.65f * e->useful / FIRST_RATE;
    return e->cond < 40 ? u * (0.6f + e->cond / 100.0f) : u;
}
int job_stars(int e, int job) {
    return job == JOB_PASSENGER ? ENGINES[e].pax : job == JOB_CARGO ? ENGINES[e].goods : ENGINES[e].shunt;
}
int quest_job(int t) { return t == Q_CARGO ? JOB_CARGO : t == Q_SHUNT ? JOB_SHUNT : JOB_PASSENGER; }
int safe_limit(float c) { return c < 30 ? 0 : c < 50 ? 1 : c < 70 ? 2 : 3; }
int signal_cost(void) { return 320; }
int crew_cost(int l, int level) { static const int c[3] = {0, 12, 30}; return c[level] * (LINES[l].stops - 1); }
float section_px(int l, int s) {
    const StationDef *a = &STATIONS[LINES[l].st[s]], *b = &STATIONS[LINES[l].st[s + 1]];
    return hypotf(a->x - b->x, a->y - b->y);
}

// ---------------------------------------------------------------- quests
static const char *const TITLES[N_QTYPES][3] = {
    {"The Market Day Stopper", "The School Run", "The Sunday Hats"},
    {"Eggs, Handle With Care", "Slate for the New Roof", "Cider by the Barrel"},
    {"The Muddled Yard", "Wagons Before Breakfast", "A Place for Everything"},
    {"The Morning Mail", "Beat the Tide", "The Doctor's Special"},
    {"The Lantern Festival", "Snowed-In Stormhead", "The Travelling Orchestra"},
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
    {"Bring the lantern-bearers home by dusk.", "Take supplies through the snow. Rails are slippery.",
     "Forty players, one very delicate harp."},
};
const char *quest_title(const Quest *q) { return TITLES[q->type][q->story % 3]; }
const char *quest_story(const Quest *q) { return STORIES[q->type][q->story % 3]; }
const char *qtype_name(int t) {
    static const char *const n[N_QTYPES] = {"Passenger", "Cargo", "Shunting", "Express", "Special"};
    return n[t];
}
static void make_quest(Game *g, int i) {
    Quest *q = &g->quest[i];
    memset(q, 0, sizeof *q);
    // Keep the board varied: pick a type that is not already on it.
    int t, tries = 0;
    bool dup;
    do {
        t = rnd(&g->rng) % N_QTYPES; dup = false;
        for (int k = 0; k < N_QUESTS; k++) if (k != i && g->quest[k].live && g->quest[k].type == t) dup = true;
    } while (dup && ++tries < 24);
    int l; do l = rnd(&g->rng) % N_LINES; while (!g->line[l].owned);
    q->live = 1; q->type = t; q->line = l; q->story = rnd(&g->rng) % 3; q->seed = rnd(&g->rng) | 1;
    int n = LINES[l].stops - 1, len = n > 3 ? 3 : n, a = n > len ? rnd(&g->rng) % (n - len + 1) : 0;
    bool back = rnd(&g->rng) & 1;
    q->from = back ? a + len : a; q->to = back ? a : a + len;
    static const Weather wx[6] = {W_CLEAR, W_CLEAR, W_CLEAR, W_SUNSET, W_RAIN, W_CLEAR};
    q->weather = wx[rnd(&g->rng) % 6];
    if (t == Q_SPECIAL) q->weather = q->story == 0 ? W_SUNSET : q->story == 1 ? W_SNOW : W_CLEAR;
    static const int base[N_QTYPES] = {180, 240, 200, 260, 380};
    q->reward = base[t] + 40 * (rnd(&g->rng) % 4) + (LINES[l].grade > 0.01f ? 60 : 0);
    q->days = 3 + rnd(&g->rng) % 3;
}
int quest_finish(Game *g, int qi, int e, int score) {
    Quest *q = &g->quest[qi];
    Engine *en = &g->eng[e];
    float before = en->useful;
    if (score >= 70) { en->useful = 100; en->firstRate = 1; news(g, "%s is a First Rate Engine!", ENGINES[e].name, ""); }
    else en->useful = clampf(en->useful + (score >= 40 ? score * 0.5f : 5), 0, 100);
    en->cond = clampf(en->cond - 3, 0, 100);
    if (score >= 40) {
        earn(g, q->reward * score / 100.0f);
        g->now.quests++;
        g->rep = clampf(g->rep + (score - 30) / 14.0f, 0, 100);
    } else g->rep = clampf(g->rep - 3, 0, 100);
    q->live = 0;
    return (int)(en->useful - before + 0.5f);
}

// ---------------------------------------------------------------- goals
const char *goal_text(int t) {
    static const char *const n[N_GOALS] = {"Carry passengers", "Deliver cargo", "Finish quests", "Earn a profit"};
    return n[t];
}
int goal_value(const Game *g, int i) {
    const Report *r = &g->now;
    switch (r->goal[i]) {
        case G_PASSENGERS: return r->pax;
        case G_CARGO: return r->cargo;
        case G_QUESTS: return r->quests;
        default: return (int)(r->income - r->costs);
    }
}
static void new_week(Game *g, int week) {
    memset(&g->now, 0, sizeof g->now);
    g->now.week = week;
    int own = 0;
    for (int i = 0; i < N_ENGINES; i++) own += g->eng[i].owned;
    g->now.goal[0] = week % 2 ? G_PASSENGERS : G_CARGO;
    g->now.goal[1] = week % 2 ? G_QUESTS : G_PROFIT;
    for (int i = 0; i < 2; i++) switch (g->now.goal[i]) {
        case G_PASSENGERS: g->now.target[i] = 350 + 220 * own; break;
        case G_CARGO: g->now.target[i] = 100 + 70 * own; break;
        case G_QUESTS: g->now.target[i] = 2; break;
        default: g->now.target[i] = 300 + 250 * own; break;
    }
}
static void end_week(Game *g) {
    Report *r = &g->now;
    int pts = 0;
    for (int i = 0; i < 2; i++) if ((r->met[i] = goal_value(g, i) >= r->target[i])) pts += 2;
    if (g->rep >= 50) pts++;
    if (r->income > r->costs) pts++;
    if (r->incidents == 0) pts++; else if (r->incidents > 2) pts--;
    r->grade = pts >= 6 ? 4 : pts >= 5 ? 3 : pts >= 3 ? 2 : pts >= 2 ? 1 : 0;
    r->bonus = r->grade * 250;
    g->money += r->bonus;
    g->rep = clampf(g->rep + (r->grade - 2) * 4, 0, 100);
    if (g->money < -500) {
        if (!g->rescued) { g->rescued = 1; g->money = 500; g->rep = clampf(g->rep - 15, 0, 100); }
        else g->over = 1;
    }
    g->last = *r;
    g->reportReady = 1;
    new_week(g, r->week + 1);
}

// ---------------------------------------------------------------- setup
void game_new(Game *g, uint32_t seed) {
    memset(g, 0, sizeof *g);
    g->magic = MAGIC; g->version = VERSION; g->rng = seed ? seed : 1;
    g->day = 1; g->minute = DAY_START; g->money = 1500; g->rep = 45;
    for (int l = 0; l < N_LINES; l++) {
        Line *L = &g->line[l];
        L->owned = LINES[l].price == 0; L->crew = 1;
        for (int s = 0; s < MAX_SEC; s++) L->sec[s] = (Section){1, 0, 0, 78 + rndf(&g->rng) * 14};
        for (int s = 0; s < LINES[l].stops; s++) { L->pax[s] = 25; L->cargo[s] = 8; }
    }
    for (int e = 0; e < N_ENGINES; e++)
        g->eng[e] = (Engine){.line = -1, .dir = 1, .useful = 60, .cond = 90};
    g->eng[0].owned = g->eng[1].owned = 1;
    g->eng[0].useful = 72; g->eng[1].useful = 64;
    engine_assign(g, 0, 0, JOB_PASSENGER);
    engine_assign(g, 1, 1, JOB_CARGO);
    new_week(g, 1);
    // The first quest is always a short, sunny one to learn on.
    g->quest[0] = (Quest){.live = 1, .type = Q_PASSENGER, .line = 1, .from = 0, .to = 2, .weather = W_CLEAR,
                          .story = 0, .seed = 77, .reward = 250, .days = 9};
    for (int i = 1; i < N_QUESTS; i++) make_quest(g, i);
    news(g, "Welcome to %s Railway!", "Merrow Island", "");
}
bool game_valid(const Game *g) {
    if (g->magic != MAGIC || g->version != VERSION || !(g->money > -1e7f && g->money < 1e9f)) return false;
    if (!(g->minute >= 0 && g->minute <= 1440) || !(g->rep >= 0 && g->rep <= 100)) return false;
    for (int e = 0; e < N_ENGINES; e++) {
        const Engine *n = &g->eng[e];
        if (n->line < -1 || n->line >= N_LINES || n->job >= N_JOBS || n->state > ES_WORKSHOP) return false;
        if (n->line >= 0 && (n->stop < 0 || n->stop >= LINES[n->line].stops || (n->dir != 1 && n->dir != -1))) return false;
        if (n->line >= 0 && n->state == ES_RUNNING && (n->stop + n->dir < 0 || n->stop + n->dir >= LINES[n->line].stops)) return false;
    }
    for (int l = 0; l < N_LINES; l++) {
        if (g->line[l].crew > 2) return false;
        for (int s = 0; s < MAX_SEC; s++) if (g->line[l].sec[s].limit > 3) return false;
    }
    for (int q = 0; q < N_QUESTS; q++) if (g->quest[q].live) {
        const Quest *k = &g->quest[q];
        if (k->type >= N_QTYPES || k->line >= N_LINES || k->from >= LINES[k->line].stops || k->to >= LINES[k->line].stops || k->from == k->to) return false;
    }
    for (int i = 0; i < 2; i++) if (g->now.goal[i] >= N_GOALS || g->last.goal[i] >= N_GOALS) return false;
    return g->last.grade >= 0 && g->last.grade <= 4 && memchr(g->news, 0, sizeof g->news) != NULL;
}

// ---------------------------------------------------------------- player actions
bool engine_assign(Game *g, int e, int l, int job) {
    Engine *n = &g->eng[e];
    if (!n->owned || n->state == ES_WORKSHOP || n->state == ES_BROKEN || (l >= 0 && !g->line[l].owned)) return false;
    if (n->line == l) { if (n->job != job) { n->job = job; n->load = 0; } return true; }
    *n = (Engine){.owned = 1, .job = job, .state = ES_STATION, .firstRate = n->firstRate, .line = l, .stop = 0,
                  .dir = 1, .useful = n->useful, .cond = n->cond, .timer = 5, .earned = n->earned};
    return true;
}
bool buy_line(Game *g, int l) {
    if (g->line[l].owned || g->money < LINES[l].price) return false;
    // A line must join something already owned.
    bool joins = false;
    for (int k = 0; k < N_LINES; k++) if (g->line[k].owned)
        for (int i = 0; i < LINES[k].stops; i++) if (LINES[k].st[i] == LINES[l].st[0]) joins = true;
    if (!joins) return false;
    spend(g, LINES[l].price); g->line[l].owned = 1;
    news(g, "The %s is open!", LINES[l].name, "");
    return true;
}
bool buy_engine(Game *g, int e) {
    if (g->eng[e].owned || g->money < ENGINES[e].price) return false;
    spend(g, ENGINES[e].price);
    g->eng[e] = (Engine){.owned = 1, .line = -1, .dir = 1, .useful = 60, .cond = 100};
    news(g, "%s has joined the railway.", ENGINES[e].name, "");
    return true;
}
int service_cost(const Game *g, int e) { return 40 + (int)((100 - g->eng[e].cond) * (3 + ENGINES[e].upkeep / 25)); }
bool service_engine(Game *g, int e) {
    Engine *n = &g->eng[e]; int c = service_cost(g, e);
    if (!n->owned || n->state == ES_WORKSHOP || g->money < c) return false;
    spend(g, c);
    if (n->line >= 0 && n->state == ES_RUNNING) { n->pos = 0; } // towed back to the last station
    n->state = ES_WORKSHOP; n->timer = 240; n->load = 0;
    return true;
}
int relay_cost(const Game *g, int l, int s) { return 60 + (int)((100 - g->line[l].sec[s].cond) * 6); }
bool relay_section(Game *g, int l, int s) {
    int c = relay_cost(g, l, s);
    if (!g->line[l].owned || g->money < c) return false;
    spend(g, c); g->line[l].sec[s].cond = 100; g->line[l].sec[s].blocked = 0;
    return true;
}
bool buy_signal(Game *g, int l, int s) {
    if (!g->line[l].owned || g->line[l].sec[s].signal || g->money < signal_cost()) return false;
    spend(g, signal_cost()); g->line[l].sec[s].signal = 1;
    return true;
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
    float fare = n->job == JOB_PASSENGER ? 0.62f : 2.1f, v = n->load * fare * (LINES[n->line].main ? 1.15f : 1.0f);
    earn(g, v); L->today += v; n->earned += v;
    if (n->job == JOB_PASSENGER) g->now.pax += n->load; else g->now.cargo += n->load;
    spend(g, 2.0f + ENGINES[e].mass * 0.03f);
    S->cond = clampf(S->cond - (0.28f + 0.16f * S->limit) * (0.6f + ENGINES[e].mass / 100.0f), 0, 100);
    n->useful = clampf(n->useful - 0.42f, 0, 100);
    if (n->useful < FIRST_RATE) n->firstRate = 0;
    n->cond = clampf(n->cond - 0.38f, 0, 100);
    n->stop += n->dir; n->pos = 0; n->load = 0; n->state = ES_STATION; n->timer = 8;
    int risk = S->limit - safe_limit(S->cond);
    if (risk > 0 && rndf(&g->rng) < 0.035f * risk) {
        S->blocked = 1; n->cond = clampf(n->cond - 15, 0, 100);
        g->now.incidents++; g->rep = clampf(g->rep - 5, 0, 100);
        news(g, "%s left the rails near %s! Relay the track.", ENGINES[e].name, STATIONS[LINES[n->line].st[n->stop]].name);
    } else if (n->cond < 35 && rndf(&g->rng) < 0.05f) {
        n->state = ES_BROKEN; n->timer = 180; g->now.incidents++; g->rep = clampf(g->rep - 2, 0, 100);
        news(g, "%s has broken down. A service is due.", ENGINES[e].name, "");
    }
}
static void new_day(Game *g) {
    for (int e = 0; e < N_ENGINES; e++) if (g->eng[e].owned) {
        spend(g, ENGINES[e].upkeep);
        g->eng[e].earned = 0;
        if (g->eng[e].line >= 0) g->eng[e].useful = clampf(g->eng[e].useful - 1.5f, 0, 100);
        if (g->eng[e].useful < FIRST_RATE) g->eng[e].firstRate = 0;
    }
    static const float heal[3] = {0, 2.2f, 5.5f};
    for (int l = 0; l < N_LINES; l++) if (g->line[l].owned) {
        Line *L = &g->line[l];
        spend(g, crew_cost(l, L->crew));
        L->yesterday = L->today; L->today = 0;
        for (int s = 0; s < LINES[l].stops - 1; s++) if (!L->sec[s].blocked) {
            float cap = L->crew == 2 ? 95 : 80;
            if (L->sec[s].cond < cap) L->sec[s].cond = clampf(L->sec[s].cond + heal[L->crew], 0, cap);
        }
    }
    bool filled = false;
    for (int i = 0; i < N_QUESTS; i++) {
        if (g->quest[i].live && --g->quest[i].days <= 0) g->quest[i].live = 0;
        if (!g->quest[i].live && !filled) { make_quest(g, i); filled = true; }
    }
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
            // Yard work: a steady fee, and more cargo for everyone else on the line.
            float fee = dt * 0.075f * job_stars(e, JOB_SHUNT) * engine_power(n);
            earn(g, fee); g->line[n->line].today += fee; n->earned += fee;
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
        n->pos += dt * mph / (section_px(n->line, s) * 32.0f);
        if (n->pos >= 1) arrive(g, e);
    }
    if (g->minute >= DAY_END) new_day(g);
}
void game_tick(Game *g, float m) {
    while (m > 0 && !g->reportReady && !g->over) { float d = m > 1 ? 1 : m; step(g, d); m -= d; }
}
void engine_xy(const Game *g, int e, float *x, float *y) {
    const Engine *n = &g->eng[e];
    const LineDef *L = &LINES[n->line < 0 ? 0 : n->line];
    const StationDef *a = &STATIONS[L->st[n->line < 0 ? 0 : n->stop]], *b = a;
    if (n->line >= 0 && n->pos > 0) b = &STATIONS[L->st[n->stop + n->dir]];
    *x = a->x + (b->x - a->x) * n->pos; *y = a->y + (b->y - a->y) * n->pos;
}
