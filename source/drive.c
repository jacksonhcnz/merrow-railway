#include "drive.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
const char *const WAGON_NAMES[4] = {"red van", "blue tank", "yellow truck", "green wagon"};
static float cl(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static void say(Drive *d, const char *a, const char *b) { snprintf(d->msg, sizeof d->msg, "%s%s", a, b); d->msgT = 4; }
static void fault(Drive *d, Fault f, float pts, const char *why) { d->fault[f] += pts; if (why) say(d, why, ""); }
const char *fault_name(int f) {
    static const char *const n[N_FAULTS] = {"Too fast for the signs", "Passed a red signal", "Station stops", "Rough handling", "Running late", "Bumped wagons", "Forgot to whistle", "Ran out of water", "Stuck in the snow", "Too much steam", "Too much coal", "Too much water"};
    return n[f];
}
Samp drive_at(const Drive *d, float s) {
    float f = cl(s / STEP, 0, d->ns - 1.001f); int i = (int)f; f -= i;
    const Samp *a = &d->samp[i], *b = a + 1;
    return (Samp){a->x + (b->x - a->x) * f, a->y + (b->y - a->y) * f, a->z + (b->z - a->z) * f, a->h + (b->h - a->h) * f};
}
static void add(Drive *d, int type, float s, int value, int station) {
    if (d->nm < MAX_MARKS) d->mark[d->nm++] = (Mark){.type = type, .s = s, .value = value, .station = station};
}
// Sidings peel off to the right one after another; siding 2 is the straight road.
float siding_off(int k, float s) {
    float t = k == 0 ? s : k == 1 ? s - P2_AT : 0;
    t = cl(t / 35.0f, 0, 1); t = t * t * (3 - 2 * t);
    return k == 0 ? -9.0f * t : k == 1 ? -4.5f * t : 0;
}
int drive_siding(const Drive *d) { return d->points[0] ? 0 : d->points[1] ? 1 : 2; }
float consist_front(const Drive *d) { return d->s + d->coupled * WAGON_LEN + (d->rescue && d->stage > R_FETCH ? CRANE_LEN : 0) + (d->rescue && d->stage == R_HOME ? N_STRAYS * WAGON_LEN : 0); }

bool drive_in_tunnel(const Drive *d, float s) {
    for (int i = 0; i < d->nf; i++) if (d->feat[i].type == FT_TUNNEL && s > d->feat[i].s0 && s < d->feat[i].s1) return true;
    return false;
}
// Two features per section. They depend only on the place, never on the quest,
// so a tunnel is always where you last saw it, whichever way you are going.
static void section_features(Drive *d, int line, int sec, float s, float len, int dir) {
    uint32_t r = 7919u * (line * 8 + sec + 1); rnd(&r); rnd(&r);
    static const uint8_t hills[3][2] = {{FT_TUNNEL, FT_BRIDGE}, {FT_BRIDGE, FT_TUNNEL}, {FT_TUNNEL, FT_CROSSING}};
    static const uint8_t plains[4][2] = {{FT_CROSSING, FT_BRIDGE}, {FT_BRIDGE, FT_CROSSING}, {FT_CROSSING, FT_TUNNEL}, {FT_BRIDGE, FT_TUNNEL}};
    const uint8_t *kind = LINES[line].grade > 0.01f ? hills[(sec + line) % 3] : plains[(sec + line * 2) % 4];
    float half = len / 2 - 150; // clear of the stations and of each other
    Feat f[2];
    for (int i = 0; i < 2; i++) {
        float room = half, size = kind[i] == FT_CROSSING ? 7 : 58 + 34 * rndf(&r); if (size > room) size = room;
        float a = (i ? len / 2 + 20 : 130) + (room - size) * rndf(&r);
        f[i] = (Feat){kind[i], rnd(&r) & 3, a, a + size};
    }
    for (int i = 0; i < 2 && d->nf < MAX_FEATS; i++) {
        Feat g = f[dir > 0 ? i : 1 - i];
        d->feat[d->nf++] = (Feat){g.type, g.style, s + (dir > 0 ? g.s0 : len - g.s1), s + (dir > 0 ? g.s1 : len - g.s0)};
    }
}
// True if s0..s1 is open track: no tunnel, bridge, crossing, sign or signal in the way.
static bool open_track(const Drive *d, float s0, float s1) {
    for (int i = 0; i < d->nf; i++) if (s1 > d->feat[i].s0 - 6 && s0 < d->feat[i].s1 + 6) return false;
    for (int i = 0; i < d->nm; i++) if (d->mark[i].s > s0 && d->mark[i].s < s1) return false;
    return true;
}
static void setup_drifts(Drive *d, float s, float len, uint32_t *r) { // up to two per section
    for (int n = 0; n < 2 && d->nd < MAX_DRIFTS; n++) for (int t = 0; t < 12; t++) {
        float a = s + (n ? len / 2 : 110) + rndf(r) * (len / 2 - 150);
        if (open_track(d, a - 6, a + DRIFT_LEN + 6)) { d->drift[d->nd++] = (Drift){a, 0}; d->par += 6; break; }
    }
}
static void setup_rescue(Drive *d, float s, float len, uint32_t *r) {
    static const uint8_t kinds[3][N_STRAYS] = {{2, 3}, {4, 4}, {5, 0}};
    d->rescue = true; d->load = -1; d->cur = N_STRAYS - 1; d->hy = 7; d->reach = 14; d->craneS = 125;
    float best = 0, seen = 0; // pick at random among the clear places near the middle of the section
    for (float a = s + 170; a < s + len - 180; a += 5) if (open_track(d, a - CRANE_LEN - 14, a + N_STRAYS * WAGON_LEN + 8) && rndf(r) * ++seen < 1) best = a;
    d->site = best > 0 ? best : s + len / 2;
    float side = rnd(r) & 1 ? 1 : -1;
    for (int i = 0; i < N_STRAYS; i++) d->stray[i] = (Stray){.kind = kinds[d->q.story % 3][i], .s = d->site + i * WAGON_LEN, .lat = side * (3.9f + .5f * rndf(r)), .h = -.45f, .tilt = -side * (.22f + .1f * rndf(r))};
    add(d, M_CRANE, d->craneS, 0, 0); add(d, M_SITE, d->site - 2 - CRANE_LEN, 0, 0);
    d->par += 150;
}
static void setup_yard(Drive *d) {
    uint32_t r = d->q.seed;
    d->len = YARD0 + 260; d->s = YARD0 - 30; d->nw = 6; d->keep = 0; d->wagons = 0;
    d->points[0] = d->points[1] = 0;
    // Six wagons in the two diverging sidings; three are marked for a different road.
    for (int i = 0; i < 6; i++) {
        int k = i < 3 ? 0 : 1, pos = i % 3;
        d->wag[i] = (Wagon){.siding = k, .s = YARD0 + YARD_END - WAGON_LEN * (3 - pos) - (k ? 4 : 10), .color = (i + rnd(&r)) % 4};
    }
    int puzzle = rnd(&r) % 3;
    if (puzzle == 0) d->wag[0].want = d->wag[3].want = 3;      // both near wagons to the straight road
    else if (puzzle == 1) d->wag[1].want = d->wag[3].want = 3; // one is buried behind another
    else { d->wag[0].want = 2; d->wag[3].want = 3; }           // the order matters
    d->par = 306;
    say(d, "Move each marked wagon to its siding", "");
}
static uint32_t hsh_level(uint32_t x) { x ^= x >> 15; x *= 0x2C1B3C6Du; x ^= x >> 12; return x; }
void drive_start(Drive *d, const Game *g, int qi, int e) {
    memset(d, 0, sizeof *d);
    d->q = g->quest[qi]; d->engine = e; d->useful = g->eng[e].useful; d->kit = g->eng[e].kit; for (int i = 0; i < 3; i++) d->paint[i] = engine_paint(g, e, i);
    { float k = fminf(g->eng[e].cond, fminf(g->care[e].oil, g->care[e].clean)); d->rough = cl((80 - k) / 50, 0, 1); }
    d->reverser = 1; d->pressure = 190; d->water = 0.85f; d->fire = 0.7f; d->boarding = -1; d->brake = 1;
    const Quest *q = &d->q; const LineDef *L = &LINES[q->line];
    uint32_t r = q->seed;
    // Tank engines carry less than those with a tender, and big engines carry most. Everyone starts about half full.
    bool tender = !strchr(ENGINES[e].wheels, 'T'), big = ENGINES[e].mass > 80; float k0 = .4f + (hsh_level(r) & 63) / 256.f, k1 = .4f + (hsh_level(r) >> 8 & 63) / 256.f;
    d->coalMax = !tender ? 20 : big ? 32 : 26; d->tankMax = !tender ? 1.8f : big ? 3 : 2.4f; d->coal = floorf(d->coalMax * k0); d->tank = d->tankMax * k1;
    d->shunt = q->type == Q_SHUNT;
    if (d->shunt) setup_yard(d);
    else {
        int dir = q->to > q->from ? 1 : -1;
        float s = 60;
        add(d, M_STATION, s, 0, L->st[q->from]); d->mark[0].done = 1;
        for (int st = q->from; st != q->to; st += dir) {
            int sec = dir > 0 ? st : st - 1; const Section *S = &g->line[q->line].sec[sec];
            float len = section_px(q->line, sec) * 14.0f;
            // Worn track carries a slower temporary sign, whatever the limit you set.
            int lim = S->limit, safe = safe_limit(S->cond); if (lim > safe) lim = safe; if (lim < 1 && S->cond >= 30) lim = S->limit;
            d->sec[d->nsec] = sec; d->secStart[d->nsec++] = s;
            add(d, M_LIMIT, s + 45, LIMITS[lim], 0);
            float sig = s + len - 190; int first = d->nf;
            section_features(d, q->line, sec, s, len, dir);
            for (int i = first; i < d->nf; i++) {
                const Feat *f = &d->feat[i];
                if (f->type == FT_CROSSING) { // a whistle board gives warning, on open track
                    float at = f->s0 - 60; for (int k = first; k < i; k++) if (at < d->feat[k].s1 + 6) at = d->feat[k].s1 + 6;
                    add(d, M_WHISTLE, at, 0, 0);
                } else if (f->type == FT_BRIDGE && f->style & 2 && lim > 0) { add(d, M_LIMIT, f->s0 - 25, LIMITS[lim - 1], 0); add(d, M_LIMIT, f->s1 + 15, LIMITS[lim], 0); }
            }
            // Signals stand clear of tunnels and bridges, and of their speed signs.
            for (int i = d->nf - 1; i >= first; i--) if (sig > d->feat[i].s0 - 45 && sig < d->feat[i].s1 + 25) sig = d->feat[i].s0 - 45;
            if (S->signal || q->type == Q_EXPRESS) { add(d, M_SIGNAL, sig, 0, 0); d->mark[d->nm - 1].clear = (rnd(&r) % 3) == 0; }
            if (q->weather == W_SNOW) setup_drifts(d, s, len, &r);
            if (q->type == Q_RESCUE && st + dir == q->to) setup_rescue(d, s, len, &r);
            s += len;
            bool stop = q->type != Q_EXPRESS || st + dir == q->to;
            if ((q->type == Q_CARGO || q->type == Q_RESCUE) && st + dir != q->to) stop = false;
            add(d, M_STATION, s, stop, L->st[st + dir]);
            d->par += len / (0.70f * LIMITS[lim] / MPH) + (stop ? 24 : 4) + (S->signal || q->type == Q_EXPRESS ? 14 : 0);
        }
        d->par += 18; d->len = s + 140; d->s = 60;
        static const int wg[N_QTYPES] = {4, 9, 0, 4, 5, 0};
        d->wagons = wg[q->type]; d->loadMass = d->wagons * (q->type == Q_CARGO ? 17 : 19);
        say(d, "Fill up, whistle, then away you go!", "");
    }
    for (int i = 1; i < d->nm; i++) for (int k = i; k > 1 && d->mark[k].s < d->mark[k - 1].s; k--) { Mark t = d->mark[k]; d->mark[k] = d->mark[k - 1]; d->mark[k - 1] = t; }
    d->limit = 20;
    // Lay the track: gentle random curves and hills, level and straight at stations.
    d->ns = (int)(d->len / STEP) + 2; if (d->ns > MAX_SAMP) d->ns = MAX_SAMP;
    float h = 0, y = 0, k = 0, g0 = 0, kt = 0, gt = 0, x = 0, z = 0;
    for (int i = 0; i < d->ns; i++) {
        float s = i * STEP; bool nearSt = d->shunt;
        for (int m = 0; m < d->nm; m++) if (d->mark[m].type == M_STATION && s > d->mark[m].s - 130 && s < d->mark[m].s + 40) nearSt = true;
        if (i % 22 == 0) { kt = (rndf(&r) - 0.5f) * 0.0085f; gt = (rndf(&r) - 0.5f) * 2.4f * L->grade; }
        k += ((nearSt ? 0 : kt) - k) * 0.12f; g0 += ((nearSt ? 0 : gt) - g0) * 0.1f;
        d->samp[i] = (Samp){x, y, z, h};
        x += sinf(h) * STEP; z += cosf(h) * STEP; y += g0 * STEP; h += k * STEP;
    }
    d->par *= 3; // plenty of time for everyone: what is added up above is a brisk run
}
bool drive_shovel(Drive *d) {
    if (d->shovel > 0) return false;
    if (d->coal < 1) { if (d->msgT <= 0) say(d, "No coal left! Fill up at a station", ""); return false; }
    float over = d->fire + .14f - 1; d->coal--; d->fire = cl(d->fire + 0.14f, 0, 1); d->shovel = 0.55f;
    if (over > 0) { // no air can get through a heap of coal: a warning first, then the fire is smothered
        d->choke = cl(d->choke + over / .14f * .5f, 0, 1);
        if (d->choke >= .4f && !d->choked) { d->choked = true; fault(d, F_COAL, 2, "Too much coal! The fire is choking"); } else if (!d->choked) say(d, "That's plenty of coal!", "");
    }
    return true;
}
bool drive_can_fill(const Drive *d) {
    if (fabsf(d->v) > .1f || d->state == D_DONE || (d->rescue && d->stage == R_LIFT)) return false;
    if (d->shunt) return d->s < YARD0 - 5; // the lead into the yard
    for (int i = 0; i < d->nm; i++) if (d->mark[i].type == M_STATION && fabsf(d->mark[i].s - d->s) < 22) return true;
    return false;
}
static void step_supplies(Drive *d, float dt, float use) {
    float in = d->injector ? dt * .045f : 0; if (in > 1 - d->water) in = 1 - d->water; if (in > d->tank) in = d->tank;
    if (d->injector && d->tank <= 0 && d->msgT <= 0) say(d, "No water left! Fill up at a station", "");
    if (in > 0 && d->water < WATER_HIGH && d->water + in >= WATER_HIGH) say(d, "That's plenty of water!", "");
    d->tank -= in; d->water = cl(d->water - dt * use * .014f + in, 0, 1); d->pressure -= in * 48;
    if ((d->fillCoal || d->fillWater) && !drive_can_fill(d)) d->fillCoal = d->fillWater = false;
    if (d->fillCoal && (d->coal += d->coalMax * dt / 8) >= d->coalMax) { d->coal = d->coalMax; d->fillCoal = false; }
    if (d->fillWater && (d->tank += d->tankMax * dt / 7) >= d->tankMax) { d->tank = d->tankMax; d->fillWater = false; }
    bool lc = d->coal < d->coalMax * .2f, lw = d->tank < d->tankMax * .2f;
    if (lc && !d->lowCoal) say(d, "Coal is low. Fill up at a station", ""); else if (lw && !d->lowTank) say(d, "Water is low. Fill up at a station", "");
    d->lowCoal = lc; d->lowTank = lw;
    // Nobody is left stranded: help comes along the line, but it takes a while.
    bool dry = (d->coal < 1 && d->fire < .05f) || (d->tank <= 0 && d->water <= .02f); d->dry = dry ? d->dry + dt : 0;
    if (d->dry > 4) { d->dry = 0; d->time += 25; if (d->coal < 6) d->coal = 6; if (d->tank < .5f) d->tank = .5f; if (d->water < .3f) d->water = .3f; if (d->fire < .4f) d->fire = .4f; if (d->pressure < 110) d->pressure = 110; say(d, "A kind signalman brings coal and water", ""); }
}

static void finish(Drive *d) {
    float t = 0;
    float late = d->time - d->par; if (late > 0) d->fault[F_LATE] += cl(late * 0.1f, 0, 15);
    static const float cap[N_FAULTS] = {40, 60, 60, 35, 30, 40, 16, 40, 40, 6, 6, 6};
    for (int i = 0; i < N_FAULTS; i++) { d->fault[i] = cl(d->fault[i], 0, cap[i]); t += d->fault[i]; }
    d->score = (int)cl(100 - t + 0.5f, 0, 100); d->state = D_DONE;
}
bool drive_toggle_points(Drive *d, int i) {
    float f = consist_front(d) - YARD0, need = i ? P2_AT : 0;
    // Points lock while the train stands on them (P2 is never under a train that took P1).
    if (f > need - 1 && !(i == 1 && d->points[0])) { say(d, "Points locked: clear them first", ""); return false; }
    d->points[i] ^= 1; return true;
}
void drive_uncouple(Drive *d) {
    if (!d->shunt || !d->coupled) return;
    if (fabsf(d->v) > 0.15f) { say(d, "Stop before uncoupling", ""); return; }
    if (consist_front(d) - YARD0 - (d->coupled - d->keep) * WAGON_LEN < YARD_CLEAR) { say(d, "Too close to the points", ""); return; }
    for (int i = d->keep; i < d->coupled; i++) {
        Wagon *w = &d->wag[d->order[i]]; w->siding = drive_siding(d); w->s = d->s + i * WAGON_LEN + 0.3f;
    }
    d->coupled = d->keep; d->keep = 0;
    bool ok = true;
    for (int i = 0; i < d->nw; i++) if (d->wag[i].want && d->wag[i].siding != d->wag[i].want - 1) ok = false;
    say(d, ok ? "All sorted! Reverse clear of the points" : "Uncoupled", "");
}
static void step_yard(Drive *d, float olds) {
    int k = drive_siding(d); float f = consist_front(d);
    if (f > YARD0 + 1) {
        // Find the nearest wagon ahead on this road.
        int hit = -1;
        for (int i = 0; i < d->nw; i++) if (d->wag[i].siding == k && d->wag[i].s > olds - 1 && (hit < 0 || d->wag[i].s < d->wag[hit].s)) hit = i;
        if (hit >= 0 && d->v > 0 && f >= d->wag[hit].s) {
            if (d->v * MPH > 4.5f) { fault(d, F_BUMP, cl((d->v * MPH - 4.5f) * 2.5f, 2, 20), "Bump! Couple below 4 mph"); d->bumped = true; }
            else say(d, "Coupled up", "");
            d->s -= f - d->wag[hit].s; d->v *= 0.3f;
            // Everything standing in contact comes too.
            float end = d->wag[hit].s; bool more = true;
            while (more) {
                more = false;
                for (int i = 0; i < d->nw; i++) if (d->wag[i].siding == k && fabsf(d->wag[i].s - end) < 1.0f) {
                    d->order[d->coupled++] = i; d->wag[i].siding = -1; end = d->wag[i].s + WAGON_LEN; more = true; break;
                }
            }
            d->keep = d->coupled - 1;
        }
        f = consist_front(d);
        if (f > YARD0 + YARD_END) {
            if (d->v > 0.4f) { fault(d, F_BUMP, cl(d->v * 4, 1, 15), "Mind the buffers!"); d->bumped = true; }
            d->s -= f - (YARD0 + YARD_END); d->v = 0;
        }
    }
    if (d->s < 40) { d->s = 40; if (d->v < 0) d->v = 0; }
    if (!d->coupled && d->s < YARD0) {
        bool ok = true;
        for (int i = 0; i < d->nw; i++) if (d->wag[i].want && d->wag[i].siding != d->wag[i].want - 1) ok = false;
        if (ok && fabsf(d->v) < 0.2f) finish(d);
    }
}
// ---------------------------------------------------------------- the crane
static bool over(const Drive *d) { return fabsf(d->hx + d->sway - d->stray[d->cur].lat) < .8f; }
bool crane_can_hook(const Drive *d) { return d->load < 0 && over(d) && d->hy - d->stray[d->cur].h - HOOK_TO_BASE < .45f; }
static void step_crane(Drive *d, float dt) {
    Stray *v = &d->stray[d->cur]; bool full = d->load >= 0;
    float dist = v->s + WAGON_LEN / 2 - (d->s + CRANE_LEN - PIVOT); d->reach += cl(dist - d->reach, -3 * dt, 3 * dt);
    float ax = cl((d->craneX * 1.8f - d->hvx) * 3, -1.3f, 1.3f); d->hvx += ax * dt; d->hx += d->hvx * dt;
    if (fabsf(d->hx) > 6) { d->hx = d->hx > 0 ? 6 : -6; d->hvx = 0; }
    d->swayV += (-2.2f * d->sway - 1.1f * d->swayV - ax * .55f) * dt; d->sway += d->swayV * dt;
    d->hvy += cl((d->craneY * 1.6f - d->hvy) * 4, -1.6f, 1.6f) * dt; d->hy = cl(d->hy + d->hvy * dt, 1, 9);
    if (d->hy >= 9 && d->hvy > 0) d->hvy = 0;
    if (!full) {
        float roof = v->h + HOOK_TO_BASE - .1f;
        if (fabsf(d->hx + d->sway - v->lat) < 1.5f && d->hy < roof) { d->hy = roof; if (d->hvy < 0) d->hvy = 0; }
        if (d->craneHook) {
            if (crane_can_hook(d)) { d->load = d->cur; d->hvy = 0; say(d, "Hooked on! Now lift", ""); }
            else say(d, over(d) ? "A little lower" : d->hx + d->sway < v->lat ? "Swing to the right" : "Swing to the left", "");
        }
    } else {
        v->lat = d->hx + d->sway; v->h = d->hy - HOOK_TO_BASE; v->tilt *= expf(-dt * 1.6f);
        bool track = fabsf(v->lat) < 2.4f; float floor_ = track ? 0 : -.45f;
        if (v->h <= floor_) {
            bool bump = d->hvy < -1.05f; v->h = floor_; d->hy = floor_ + HOOK_TO_BASE; if (d->hvy < 0) d->hvy = 0;
            if (bump) { d->bumped = true; fault(d, F_BUMP, 4, "Bump! Lower it softly"); }
            if (fabsf(v->lat) < .6f) { // the crew guide the wheels on and let go
                v->lat = v->h = v->tilt = 0; v->on = 1; d->load = -1; d->cur--;
                if (!bump) say(d, "Back on the rails! Hooray!", "");
                if (d->cur < 0) { d->cur = 0; d->stage = R_COUPLE; d->hx = d->hvx = d->sway = d->swayV = 0; d->hy = 7; for (int i = 0; i < d->nm; i++) if (d->mark[i].type == M_SITE) d->mark[i].done = 1; if (!bump) say(d, "All back on! Now couple up gently", ""); }
            } else if (d->craneY < 0 && d->msgT <= 0) say(d, track ? "Nearly! Line it up with the rails" : "That is the grass. Try the rails", "");
        }
    }
}
static void nudge(Drive *d, float at, const char *ok) { // couple up to something standing at `at`
    if (d->v * MPH > 4.5f) { fault(d, F_BUMP, cl((d->v * MPH - 4.5f) * 2.5f, 2, 20), "Bump! Couple below 4 mph"); d->bumped = true; } else say(d, ok, "");
    d->s -= consist_front(d) - at; d->v *= .3f; d->roughCd = 2;
}
static void step_rescue(Drive *d) {
    if (d->stage == R_FETCH && d->s >= d->craneS) {
        nudge(d, d->craneS, "Good morning, Derrick!"); d->stage = R_PUSH; d->loadMass += 40;
        for (int i = 0; i < d->nm; i++) if (d->mark[i].type == M_CRANE) d->mark[i].done = 1;
    } else if (d->stage == R_PUSH) {
        float gap = d->site - 2 - CRANE_LEN - d->s;
        if (gap < -1.5f) { if (d->v > .6f) { fault(d, F_BUMP, cl(d->v * 4, 2, 20), "Stop at the red flag!"); d->bumped = true; } d->s += gap + 1.5f; d->v = 0; d->roughCd = 2; }
        if (fabsf(gap) < 3 && fabsf(d->v) < .12f) { d->stage = R_LIFT; d->v = 0; d->regulator = 0; d->brake = 1; d->hx = d->hvx = 0; say(d, "Derrick is ready. Swing the hook over", ""); }
    } else if (d->stage == R_COUPLE && consist_front(d) >= d->stray[0].s) {
        nudge(d, d->stray[0].s, "Coupled up. Home we go!"); d->stage = R_HOME; d->loadMass += N_STRAYS * 14;
    }
    if (d->stage == R_HOME) for (int i = 0; i < N_STRAYS; i++) d->stray[i].s = d->s + CRANE_LEN + i * WAGON_LEN;
}
// ---------------------------------------------------------------- snow
static float step_drifts(Drive *d, float dt) { // returns the extra drag
    if (d->spray > 0) d->spray -= dt;
    for (int i = 0; i < d->nd; i++) {
        Drift *f = &d->drift[i]; if (f->done || d->s < f->s) continue;
        if (d->s > f->s + DRIFT_LEN) { f->done = 1; say(d, "Whoosh! All clear", ""); continue; }
        if (d->kit == KIT_PLOUGH) { if (d->v > .5f) d->spray = .4f; return .16f; }
        // Without a plough the crew dig us out: slow, but nobody minds.
        d->roughCd = 2; d->v *= expf(-dt * 2.5f);
        if (d->stuck <= 0 && d->v < .3f) { d->stuck = 9; fault(d, F_STUCK, 8, "Stuck in the snow! Time to dig"); }
        if (d->stuck > 0) { d->v = 0; if ((d->stuck -= dt) <= 0) { f->done = 1; d->stuck = 0; say(d, "Dug out! A plough would help", ""); } }
        return 0;
    }
    return 0;
}
static void step_marks(Drive *d, float olds, float dt) {
    if (d->v * MPH > d->limit + 3) {
        d->fault[F_SPEED] += dt * (1.0f + (d->v * MPH - d->limit) * 0.06f);
        if (d->msgT <= 0) say(d, "Too fast! Mind the sign", "");
    }
    d->next = -1;
    for (int i = 0; i < d->nm; i++) {
        Mark *m = &d->mark[i]; bool passed = olds < m->s && d->s >= m->s; float gap = m->s - d->s;
        switch (m->type) {
        case M_LIMIT: if (passed) { d->limit = m->value; m->done = 1; } break;
        case M_WHISTLE:
            if (!m->done && gap < 130 && gap > -8 && d->whistle) { m->done = 1; say(d, "Lovely whistle!", ""); }
            if (!m->done && gap <= -8) { m->done = 1; fault(d, F_WHISTLE, 5, "Whistle before the crossing!"); }
            break;
        case M_SIGNAL:
            if (m->done) break;
            if (!m->clear && gap < 260) { m->wait += dt * (fabsf(d->v) < 0.3f ? 2.0f : 1.0f); if (m->wait > 16) { m->clear = 1; say(d, "Signal clear!", ""); } }
            if (passed) { m->done = 1; if (!m->clear) fault(d, F_SIGNAL, 25, "That signal was red!"); }
            break;
        case M_CRANE: case M_SITE: break; // see step_rescue
        case M_STATION:
            if (m->done || i == 0) break;
            if (!m->value) { if (passed) { m->done = 1; } break; }
            if (d->boarding == i) {
                if (fabsf(d->v) > 0.4f) { fault(d, F_STATION, 8, "Wait for the guard's flag!"); d->boarding = -1; m->done = 1; break; }
                if ((d->board -= dt) <= 0) {
                    m->done = 1; d->boarding = -1;
                    if (i == d->nm - 1) finish(d); else say(d, "Green flag! Off we go", "");
                }
            } else if (fabsf(gap) < 14 && fabsf(d->v) < 0.12f) {
                d->boarding = i; d->board = 4.5f;
                float off = fabsf(gap) - 3; if (off > 0) d->fault[F_STATION] += off * 0.7f;
                say(d, fabsf(gap) < 3 ? "Perfect stop at " : "Stopped at ", STATIONS[m->station].name);
            } else if (gap < -55) {
                m->done = 1; fault(d, F_STATION, 25, "You ran past the station!");
                if (i == d->nm - 1) finish(d);
            }
        }
        if (!m->done && d->next < 0 && m->s > d->s - 60 && !(m->type == M_STATION && !m->value)) d->next = i;
    }
}
void drive_step(Drive *d, float dt) {
    if (d->state == D_DONE) return;
    const EngineDef *E = &ENGINES[d->engine];
    d->time += dt; if (d->msgT > 0) d->msgT -= dt; if (d->shovel > 0) d->shovel -= dt; if (d->roughCd > 0) d->roughCd -= dt;
    d->bumped = false;
    if (d->rescue && d->stage == R_LIFT) { step_crane(d, dt); d->craneHook = false; return; }
    // Boiler
    float sp = fabsf(d->v), use = d->regulator * (0.25f + sp * 0.06f) * (d->reverser ? 1 : 0);
    d->fire = cl(d->fire - dt * (0.006f + 0.007f * use), 0, 1);
    d->choke = cl(d->choke - dt * (.03f + .03f * use), 0, 1); if (d->choke < .1f) d->choked = false; // it burns through in the end
    if (d->water >= .98f && !d->flooded) { d->flooded = true; fault(d, F_FLOOD, 2, "Too much water! Hold Steam to drain"); } else if (d->water < .9f) d->flooded = false;
    float rise = d->fire * (1 - .85f * d->choke) * 5.0f - use * 4.2f - 0.9f; if (rise > 0 && d->pressure > 190) rise *= .35f; // the last of it builds slowly
    d->pressure += dt * rise;
    if (d->pressure > P_HIGH && !d->hot) { d->hot = true; say(d, "Lots of steam! Let some off", ""); } else if (d->pressure < P_HIGH - 12) d->hot = false;
    if (d->vent && (d->pressure > 60 || d->flooded)) { d->pressure -= dt * (d->flooded ? 8 : 26); d->water = cl(d->water - dt * (d->flooded ? .035f : .008f), 0, 1); d->plume = cl(d->plume + dt * 5, 0, 1); d->burst = false; } else d->plume = cl(d->plume - dt * .7f, 0, 1);
    if (d->pressure >= P_MAX) { d->pressure = 150; d->water = cl(d->water - .12f, .05f, 1); d->plume = 1; d->burst = true; fault(d, F_STEAM, 2, "Whoosh! The safety valve lifted"); }
    d->pressure = cl(d->pressure, 20, P_MAX);
    step_supplies(d, dt, use);
    if (d->water <= 0) { d->fire = 0; if (!d->fault[F_WATER]) fault(d, F_WATER, 25, "The boiler is thirsty! Add water"); }
    // Motion
    float mass = E->mass + d->loadMass + d->coupled * 14.0f;
    float te = E->te * (0.65f + 0.35f * cl(d->useful / FIRST_RATE, 0, 1)) * cl(d->pressure / 170.0f, 0, 1.1f) * (d->flooded ? .5f : 1);
    float vmax = E->mph / MPH, fade = sp < vmax * 0.35f ? 1 : cl((vmax * 1.15f - sp) / (vmax * 0.8f), 0, 1);
    if (d->shunt) te *= 0.4f;
    if (d->rescue && te > .8f * mass) te = .8f * mass; // no jack-rabbit starts with a light engine
    float grip = 1; bool fit = d->kit == kit_for(d->q.weather);
    switch (d->q.weather) { case W_SNOW: grip = fit ? .8f : .6f; break; case W_RAIN: grip = .8f; break; case W_LEAVES: grip = fit ? 1 : .5f; break; default: break; }
    float drag = step_drifts(d, dt);
    float pull = te * d->regulator * fade * d->reverser, maxPull = E->mass * 2.6f * grip;
    d->slip = fabsf(pull) > maxPull ? 1 : 0; if (d->slip) pull = pull > 0 ? maxPull * 0.55f : -maxPull * 0.55f;
    Samp a = drive_at(d, d->s - 15), b = drive_at(d, d->s + 5);
    float slope = (b.y - a.y) / 20.0f;
    float force = pull - mass * 9.8f * slope;
    float hold = mass * (0.035f + drag + 0.00012f * sp * sp + d->brake * 1.15f * (0.6f + 0.4f * grip));
    float ov = d->v, acc;
    if (sp < 0.02f && fabsf(force) <= hold) { d->v = 0; acc = 0; }
    else {
        float sgn = sp >= 0.02f ? (d->v > 0 ? 1 : -1) : (force > 0 ? 1 : -1);
        acc = (force - sgn * hold) / mass; d->v += acc * dt;
        if (ov != 0 && ov * d->v < 0) d->v = 0; // friction stops, it never reverses
    }
    d->acc += (acc - d->acc) * cl(dt * 4, 0, 1);
    if (d->v < 0.3f && ov >= 0 && !d->shunt && d->s < 20 && d->v < 0) d->v = 0;
    float fragile = d->q.type == Q_CARGO || d->q.type == Q_SPECIAL ? 0.72f : 0.95f;
    if (!d->shunt && fabsf(d->acc) > fragile && sp > 2 && d->roughCd <= 0) { fault(d, F_ROUGH, 4, "Gently! That was a jolt"); d->roughCd = 2; }
    float olds = d->s; d->s += d->v * dt; d->wheel += d->v * dt;
    if (d->s < 15) { d->s = 15; d->v = 0; }
    if (d->rough > .45f && d->time > 9 && d->time - dt <= 9) say(d, "So smoky! Clean and oil this engine", "");
    d->puffPhase += (fabsf(d->v) * (d->slip ? 3 : 1) + (d->slip ? 3 : 0)) * dt / 1.25f;
    if (d->puffPhase >= 1) { d->puffPhase -= (int)d->puffPhase; d->puffs++; }
    if (d->shunt) step_yard(d, olds); else { if (d->rescue) step_rescue(d); step_marks(d, olds, dt); }
}
