#include "../source/drive.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
static Game g; static Drive d;
// A simple careful driver: keeps to limits, brakes for red signals and stops.
static void autodrive(Drive *d) {
    float target = (d->limit - 2) / MPH;
    for (int i = 0; i < d->nm; i++) {
        Mark *m = &d->mark[i]; float gap = m->s - d->s; if (m->done || gap < -14) continue;
        float end = -1;
        if (m->type == M_LIMIT) end = (m->value - 2) / MPH;
        if (m->type == M_SIGNAL && !m->clear) { end = 0; gap -= 12; }
        if (m->type == M_STATION && m->value) end = 0;
        if (m->type == M_CRANE) end = 1.2f;
        if (m->type == M_SITE) end = 0;
        if (end >= 0) { float v = sqrtf(end * end + 2 * 0.38f * (gap > 0 ? gap : 0)); if (v < target) target = v; }
        d->whistle = d->whistle || (m->type == M_WHISTLE && gap < 80);
    }
    if (d->boarding >= 0) target = 0;
    if (d->rescue && d->stage == R_COUPLE) target = 1;
    if (d->rescue && d->stage == R_LIFT) { // work the crane like a careful player
        const Stray *v = &d->stray[d->cur]; bool full = d->load >= 0; float want = full ? 0 : v->lat, x = d->hx + d->sway, off = want - x;
        bool there = fabsf(off) < .3f && fabsf(d->swayV) < .15f; d->craneX = full && v->h < 1 && !there ? 0 : fmaxf(-1, fminf(1, off * .8f));
        d->craneY = full ? (there ? -.45f : v->h < 1.2f ? .7f : 0) : there ? -.5f : 0; d->craneHook = crane_can_hook(d); return;
    }
    float err = target - d->v;
    d->regulator = err > 0.2f ? fminf(d->q.type == Q_SPECIAL || d->q.type == Q_CARGO ? .6f : 1, err * 0.4f + 0.15f) : 0;
    d->brake = err < -0.1f ? fminf(0.6f, -err * 0.7f) : (target < 0.2f ? 0.5f : 0);
    d->injector = d->water < 0.5f; if (d->fire < 0.7f) drive_shovel(d); d->vent = d->pressure > P_HIGH + 5;
    if (drive_can_fill(d) && d->boarding >= -1) { bool start = d->s < 65; if (start || d->boarding >= 0) { d->fillCoal |= d->coal < d->coalMax * .97f; d->fillWater |= d->tank < d->tankMax * .97f; } if (start && (d->fillCoal || d->fillWater)) { d->regulator = 0; d->brake = 1; } }
}
static void go(Drive *d, int dir, float target, float slow) { // shunt to a position
    for (int i = 0; i < 60 * 400; i++) {
        float gap = (target - consist_front(d)) * dir; if (gap < 0.1f) break;
        float near = 1e9f; for (int w = 0; w < d->nw; w++) if (d->wag[w].siding == drive_siding(d) && d->wag[w].s > consist_front(d) - 1) near = fminf(near, d->wag[w].s - consist_front(d));
        float want = fminf(near > 40 ? 4 : slow, sqrtf(0.5f * gap) + 0.15f), sp = d->v * dir;
        d->reverser = dir; d->regulator = sp < want ? 0.35f : 0; d->brake = sp > want + 0.1f ? 0.5f : 0;
        if (d->fire < 0.6f) drive_shovel(d); d->injector = d->water < 0.5f; d->vent = d->pressure > P_HIGH;
        int c = d->coupled; drive_step(d, 1 / 60.f); if (d->coupled != c || d->state == D_DONE) break;
    }
    d->regulator = 0; d->brake = 1; for (int i = 0; i < 180 && d->state != D_DONE; i++) drive_step(d, 1 / 60.f);
}
static void route(Drive *d, int k) { if (d->points[0] != (k == 0)) assert(drive_toggle_points(d, 0)); if (k && d->points[1] != (k == 1)) assert(drive_toggle_points(d, 1)); }
int main(void) { setvbuf(stdout, NULL, _IONBF, 0);
    game_new(&g, 4);
    for (int l = 0; l < N_LINES; l++) for (int t = 0; t < N_QTYPES; t++) if (t != Q_SHUNT) for (int e = 0; e < N_ENGINES; e += 3) for (int back = 0; back < 2; back++) for (int w = 0; w < (t == Q_RESCUE ? 3 : N_WEATHERS); w++) {
        int n = LINES[l].stops - 1; if (n > 3) n = 3;
        for (int s = 0; s < 4; s++) g.line[l].sec[s].signal = 1;
        g.quest[0] = (Quest){.live = 1, .type = t, .line = l, .from = back ? n : 0, .to = back ? 0 : n, .seed = 1234 + l * 77 + t, .weather = w, .story = w};
        g.eng[e].useful = 55; g.eng[e].kit = kit_for(w);
        drive_start(&d, &g, 0, e); assert(d.ns < MAX_SAMP && d.nm < MAX_MARKS);
        int i = 0; for (; i < 60 * 60 * 12 && d.state != D_DONE; i++) { d.whistle = false; autodrive(&d); drive_step(&d, 1 / 60.f); assert(isfinite(d.s) && isfinite(d.v)); }
        if (d.state != D_DONE || d.score < 70 || (e == 0 && !back && !w)) { printf("%-15s %-9s %-10s len %4.0f time %3.0f par %3.0f score %d |", LINES[l].name, qtype_name(t), ENGINES[e].name, d.len, d.time, d.par, d.score); for (int f = 0; f < N_FAULTS; f++) printf(" %.0f", d.fault[f]); printf(" p%.0f w%.2f s%.0f\n", d.pressure, d.water, d.s); }
        assert(d.state == D_DONE && d.score >= 70 && !d.fault[F_STUCK]);
        if (w == W_SNOW) { int all = 0; for (int k = 0; k < d.nd; k++) all += d.drift[k].done; assert(d.nd > 1 && all == d.nd); }
    }
    // Without the plough the same run still finishes, but costs points.
    g.quest[0] = (Quest){.live = 1, .type = Q_PASSENGER, .line = 3, .from = 0, .to = 2, .seed = 42, .weather = W_SNOW}; g.eng[0].kit = KIT_NONE; drive_start(&d, &g, 0, 0);
    for (int i = 0; i < 60 * 900 && d.state != D_DONE; i++) { d.whistle = false; autodrive(&d); drive_step(&d, 1 / 60.f); }
    printf("snow without a plough: score %d, stuck -%.0f\n", d.score, d.fault[F_STUCK]); assert(d.state == D_DONE && d.fault[F_STUCK] > 7 && d.score >= 40);
    // Every rescue site is on open track, clear of tunnels, bridges and crossings.
    for (int l = 0; l < N_LINES; l++) for (int sec = 0; sec < LINES[l].stops - 1; sec++) for (int back = 0; back < 2; back++) for (int seed = 1; seed < 20; seed++) {
        g.quest[0] = (Quest){.live = 1, .type = Q_RESCUE, .line = l, .from = sec + back, .to = sec + 1 - back, .seed = seed * 7919, .story = seed}; drive_start(&d, &g, 0, 0); assert(rescue_section(&d.q) == sec);
        for (int i = 0; i < d.nf; i++) assert(d.site - CRANE_LEN > d.feat[i].s1 || d.site + N_STRAYS * WAGON_LEN < d.feat[i].s0);
    }
    // Tunnels, bridges and crossings: fixed to the place, clear of stations, signals and each other.
    int kinds[3] = {0};
    for (int l = 0; l < N_LINES; l++) for (int sec = 0; sec < LINES[l].stops - 1; sec++) {
        Feat a[2]; float len = section_px(l, sec) * 14;
        for (int back = 0; back < 2; back++) {
            g.quest[0] = (Quest){.live = 1, .type = Q_EXPRESS, .line = l, .from = sec + back, .to = sec + 1 - back, .seed = 5 + back * 99}; drive_start(&d, &g, 0, 0);
            assert(d.nf == 2 && d.feat[0].s1 + 20 < d.feat[1].s0 && d.feat[0].s0 > 60 + 125 && d.feat[1].s1 < 60 + len - 125);
            for (int i = 0; i < 2; i++) {
                if (!back) { a[i] = d.feat[i]; kinds[a[i].type]++; if (getenv("FEATS")) printf("line %d sec %d %s %.0f-%.0f style %d\n", l, sec, a[i].type == 0 ? "tunnel" : a[i].type == 1 ? "bridge" : "crossing", a[i].s0, a[i].s1, a[i].style); }
                else assert(a[1 - i].type == d.feat[i].type && fabsf(a[1 - i].s0 - 60 - (len - (d.feat[i].s1 - 60))) < .1f);
                int boards = 0; for (int m = 0; m < d.nm; m++) { const Mark *k = &d.mark[m]; if (k->type == M_SIGNAL) assert(k->s < d.feat[i].s0 - 10 || k->s > d.feat[i].s1 + 10); if (k->type == M_SIGNAL) for (int o = 0; o < d.nm; o++) assert(d.mark[o].type != M_LIMIT || fabsf(d.mark[o].s - k->s) > 8); if (k->type == M_WHISTLE && k->s < d.feat[i].s0 && k->s > d.feat[i].s0 - 70) boards++; }
                assert(d.feat[i].type != FT_CROSSING || boards == 1);
            }
            for (int m = 1; m < d.nm; m++) assert(d.mark[m].s >= d.mark[m - 1].s);
        }
    }
    printf("tunnels %d, bridges %d, crossings %d\n", kinds[0], kinds[1], kinds[2]); assert(kinds[0] && kinds[1] && kinds[2]);
    // Reckless driving must fail.
    g.quest[0] = (Quest){.live = 1, .type = Q_EXPRESS, .line = 0, .from = 0, .to = 3, .seed = 9}; drive_start(&d, &g, 0, 4);
    for (int i = 0; i < 60 * 600 && d.state != D_DONE; i++) { d.regulator = 1; d.brake = 0; if (d.fire < .7f) drive_shovel(&d); d.injector = d.water < .5f; drive_step(&d, 1 / 60.f); }
    printf("reckless score %d\n", d.score); assert(d.state == D_DONE && d.score < 40);
    // Every yard can be solved.
    for (int seed = 1; seed < 30; seed++) {
        g.quest[0] = (Quest){.live = 1, .type = Q_SHUNT, .line = 0, .from = 0, .to = 1, .seed = seed * 7919}; drive_start(&d, &g, 0, seed % N_ENGINES);
        assert(drive_can_fill(&d)); d.fillCoal = d.fillWater = true; for (int i = 0; i < 480; i++) drive_step(&d, 1 / 60.f);
        for (int pass = 0; pass < 12 && d.state != D_DONE; pass++) {
            int w = -1; for (int i = 0; i < d.nw; i++) if (d.wag[i].want && d.wag[i].siding != d.wag[i].want - 1) { w = i; break; }
            if (w < 0) break;
            int k = d.wag[w].siding; route(&d, k); for (int n = 0; n < 6 && d.wag[w].siding >= 0; n++) go(&d, 1, YARD0 + YARD_END, 1.2f);
            assert(d.wag[w].siding < 0);
            int at = 0; for (int i = 0; i < d.coupled; i++) if (d.order[i] == w) at = i;
            d.keep = at + 1; if (d.keep < d.coupled) { drive_uncouple(&d); }
            go(&d, -1, YARD0 - 5, 3); assert(consist_front(&d) < YARD0);
            route(&d, d.wag[w].want - 1); go(&d, 1, YARD0 + 80, 1.2f);
            d.keep = at; for (int i = 0; i < d.coupled; i++) if (d.order[i] == w) d.keep = i;
            drive_uncouple(&d); go(&d, -1, YARD0 - 5, 3);
            if (d.coupled) { route(&d, k); go(&d, 1, YARD0 + 80, 1.2f); d.keep = 0; drive_uncouple(&d); go(&d, -1, YARD0 - 5, 3); }
        }
        if (seed < 4 || d.state != D_DONE) printf("yard %d state %d time %.0f par %.0f score %d coupled %d %s\n", seed, d.state, d.time, d.par, d.score, d.coupled, d.msg);
        assert(d.state == D_DONE && d.score >= 70);
    }
    // Flat out into the crane and the red flag: points lost, but the rescue carries on.
    g.quest[0] = (Quest){.live = 1, .type = Q_RESCUE, .line = 0, .from = 0, .to = 2, .seed = 9}; drive_start(&d, &g, 0, 4);
    for (int i = 0; i < 60 * 400 && d.stage != R_LIFT; i++) { d.regulator = .6f; d.brake = 0; if (d.fire < .7f) drive_shovel(&d); d.injector = d.water < .5f; drive_step(&d, 1 / 60.f); }
    assert(d.stage == R_LIFT && d.fault[F_BUMP] > 5);
    // Coal and water: what leaves the tender arrives in the engine, and it only fills beside a platform.
    g.quest[0] = (Quest){.live = 1, .type = Q_PASSENGER, .line = 0, .from = 0, .to = 2, .seed = 9}; drive_start(&d, &g, 0, 0); d.fire = .3f; d.water = .4f; float c0 = d.coal, t0 = d.tank;
    assert(drive_shovel(&d) && d.coal == c0 - 1 && fabsf(d.fire - .44f) < .001f && !drive_shovel(&d));
    d.injector = true; for (int i = 0; i < 120; i++) drive_step(&d, 1 / 60.f); assert(fabsf((t0 - d.tank) - (d.water - .4f)) < .001f && t0 - d.tank > .08f); d.injector = false;
    assert(drive_can_fill(&d)); d.fillCoal = d.fillWater = true; for (int i = 0; i < 60 * 9; i++) drive_step(&d, 1 / 60.f); assert(d.coal == d.coalMax && d.tank == d.tankMax && !d.fillCoal && !d.fillWater);
    d.s = 300; assert(!drive_can_fill(&d)); d.coal = 5; d.fillCoal = true; drive_step(&d, 1 / 60.f); assert(!d.fillCoal && d.coal < 5.01f);
    // Too much coal warns, then smothers the fire, which clears by itself. Too much water halves the pull until it is drained.
    { Drive o; drive_start(&o, &g, 0, 0); o.fire = .9f; o.coal = 9; assert(drive_shovel(&o) && !o.choked && o.fault[F_COAL] == 0); o.shovel = 0; assert(drive_shovel(&o) && o.choked && o.fault[F_COAL] == 2 && o.coal == 7);
      float p = o.pressure; for (int i = 0; i < 60 * 5; i++) drive_step(&o, 1 / 60.f); assert(o.choked && o.pressure < p + 3); for (int i = 0; i < 60 * 25; i++) drive_step(&o, 1 / 60.f); assert(!o.choked && o.choke == 0);
      drive_start(&o, &g, 0, 0); o.tank = 1; o.injector = true; for (int i = 0; i < 60 * 5; i++) drive_step(&o, 1 / 60.f); assert(o.flooded && o.fault[F_FLOOD] == 2); o.injector = false; o.vent = true; int n = 0; while (o.flooded && ++n < 600) drive_step(&o, 1 / 60.f); printf("drained in %.1f s, steam left %.0f\n", n / 60.f, o.pressure); assert(n < 300 && o.pressure > 120); }
    d.coal = 0; d.tank = 0; d.fire = 0; d.water = .5f; float late = d.time; for (int i = 0; i < 60 * 5; i++) drive_step(&d, 1 / 60.f); assert(d.coal >= 6 && d.tank > .4f && d.pressure > 100 && d.time > late + 25); // help arrives
    // Steam: a hot fire at rest goes over the top; letting some off prevents it.
    for (int careful = 0; careful < 2; careful++) { drive_start(&d, &g, 0, 0); d.fire = 1; float top = 0; for (int i = 0; i < 60 * 60; i++) { d.vent = careful && d.pressure > P_HIGH; drive_step(&d, 1 / 60.f); if (d.pressure > top) top = d.pressure; } printf("steam %s: top %.0f, fault %.0f\n", careful ? "let off" : "left alone", top, d.fault[F_STEAM]); assert(careful ? d.fault[F_STEAM] == 0 && top < P_HIGH + 2 : d.fault[F_STEAM] > 0); }
    puts("drive ok"); return 0;
}
