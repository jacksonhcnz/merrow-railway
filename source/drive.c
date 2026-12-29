#include "drive.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
const char *const WAGON_NAMES[4] = {"red van", "blue tank", "yellow truck", "green wagon"};
static float cl(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static void say(Drive *d, const char *a, const char *b) { snprintf(d->msg, sizeof d->msg, "%s%s", a, b); d->msgT = 4; }
static void fault(Drive *d, Fault f, float pts, const char *why) { d->fault[f] += pts; if (why) say(d, why, ""); }
const char *fault_name(int f) {
    static const char *const n[N_FAULTS] = {"Too fast for the signs", "Passed a red signal", "Station stops", "Rough handling", "Running late", "Bumped wagons", "Forgot to whistle", "Ran out of water"};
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
float consist_front(const Drive *d) { return d->s + d->coupled * WAGON_LEN; }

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
    d->par = 300;
    say(d, "Move each marked wagon to its siding", "");
}
void drive_start(Drive *d, const Game *g, int qi, int e) {
    memset(d, 0, sizeof *d);
    d->q = g->quest[qi]; d->engine = e; d->useful = g->eng[e].useful;
    d->reverser = 1; d->pressure = 190; d->water = 0.85f; d->fire = 0.7f; d->boarding = -1; d->brake = 1;
    const Quest *q = &d->q; const LineDef *L = &LINES[q->line];
    uint32_t r = q->seed;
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
            s += len;
            bool stop = q->type != Q_EXPRESS || st + dir == q->to;
            if (q->type == Q_CARGO && st + dir != q->to) stop = false;
            add(d, M_STATION, s, stop, L->st[st + dir]);
            d->par += len / (0.70f * LIMITS[lim] / MPH) + (stop ? 24 : 4) + (S->signal || q->type == Q_EXPRESS ? 14 : 0);
        }
        d->par += 12; d->len = s + 140; d->s = 60;
        static const int wg[N_QTYPES] = {4, 9, 0, 4, 5};
        d->wagons = wg[q->type]; d->loadMass = d->wagons * (q->type == Q_CARGO ? 17 : 19);
        say(d, "Whistle, then away you go!", "");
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
}
void drive_shovel(Drive *d) { if (d->shovel <= 0) { d->fire = cl(d->fire + 0.14f, 0, 1); d->shovel = 0.55f; } }

static void finish(Drive *d) {
    float t = 0;
    float late = d->time - d->par; if (late > 0) d->fault[F_LATE] += cl(late * (d->shunt ? 0.15f : 0.35f), 0, 30);
    static const float cap[N_FAULTS] = {40, 60, 60, 35, 30, 40, 16, 40};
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
            if (d->v * MPH > 4.5f) { fault(d, F_BUMP, cl((d->v * MPH - 4.5f) * 2.5f, 2, 20), "Ouch! Couple below 4 mph"); d->bumped = true; }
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
            if (passed) { m->done = 1; if (!m->clear) fault(d, F_SIGNAL, 25, "You passed a signal at danger!"); }
            break;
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
    // Boiler
    float sp = fabsf(d->v), use = d->regulator * (0.25f + sp * 0.06f) * (d->reverser ? 1 : 0);
    d->fire = cl(d->fire - dt * (0.006f + 0.007f * use), 0, 1);
    d->pressure += dt * (d->fire * 5.0f - use * 4.2f - 0.9f - (d->injector ? 2.2f : 0));
    d->pressure = cl(d->pressure, 20, 220);
    d->water = cl(d->water - dt * use * 0.0065f + (d->injector ? dt * 0.045f : 0), 0, 1);
    if (d->water <= 0) { d->fire = 0; if (!d->fault[F_WATER]) fault(d, F_WATER, 25, "Boiler dry! Use the injector"); }
    // Motion
    float mass = E->mass + d->loadMass + d->coupled * 14.0f;
    float te = E->te * (0.65f + 0.35f * cl(d->useful / FIRST_RATE, 0, 1)) * cl(d->pressure / 170.0f, 0, 1.1f);
    float vmax = E->mph / MPH, fade = sp < vmax * 0.35f ? 1 : cl((vmax * 1.15f - sp) / (vmax * 0.8f), 0, 1);
    if (d->shunt) te *= 0.4f;
    float grip = d->q.weather == W_SNOW ? 0.6f : d->q.weather == W_RAIN ? 0.8f : 1.0f;
    float pull = te * d->regulator * fade * d->reverser, maxPull = E->mass * 2.6f * grip;
    d->slip = fabsf(pull) > maxPull ? 1 : 0; if (d->slip) pull = pull > 0 ? maxPull * 0.55f : -maxPull * 0.55f;
    Samp a = drive_at(d, d->s - 15), b = drive_at(d, d->s + 5);
    float slope = (b.y - a.y) / 20.0f;
    float force = pull - mass * 9.8f * slope;
    float hold = mass * (0.035f + 0.00012f * sp * sp + d->brake * 1.15f * (0.6f + 0.4f * grip));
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
    d->puffPhase += (fabsf(d->v) * (d->slip ? 3 : 1) + (d->slip ? 3 : 0)) * dt / 1.25f;
    if (d->puffPhase >= 1) { d->puffPhase -= (int)d->puffPhase; d->puffs++; }
    if (d->shunt) step_yard(d, olds); else step_marks(d, olds, dt);
}
