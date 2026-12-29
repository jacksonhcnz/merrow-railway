#include "../source/drive.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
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
        if (end >= 0) { float v = sqrtf(end * end + 2 * 0.38f * (gap > 0 ? gap : 0)); if (v < target) target = v; }
        d->whistle = d->whistle || (m->type == M_WHISTLE && gap < 80);
    }
    if (d->boarding >= 0) target = 0;
    float err = target - d->v;
    d->regulator = err > 0.2f ? fminf(1, err * 0.4f + 0.15f) : 0;
    d->brake = err < -0.1f ? fminf(0.6f, -err * 0.7f) : (target < 0.2f ? 0.5f : 0);
    d->injector = d->water < 0.5f; if (d->fire < 0.7f) drive_shovel(d);
}
static void go(Drive *d, int dir, float target, float slow) { // shunt to a position
    for (int i = 0; i < 60 * 400; i++) {
        float gap = (target - consist_front(d)) * dir; if (gap < 0.1f) break;
        float near = 1e9f; for (int w = 0; w < d->nw; w++) if (d->wag[w].siding == drive_siding(d) && d->wag[w].s > consist_front(d) - 1) near = fminf(near, d->wag[w].s - consist_front(d));
        float want = fminf(near > 40 ? 4 : slow, sqrtf(0.5f * gap) + 0.15f), sp = d->v * dir;
        d->reverser = dir; d->regulator = sp < want ? 0.35f : 0; d->brake = sp > want + 0.1f ? 0.5f : 0;
        if (d->fire < 0.6f) drive_shovel(d); d->injector = d->water < 0.5f;
        int c = d->coupled; drive_step(d, 1 / 60.f); if (d->coupled != c || d->state == D_DONE) break;
    }
    d->regulator = 0; d->brake = 1; for (int i = 0; i < 180 && d->state != D_DONE; i++) drive_step(d, 1 / 60.f);
}
static void route(Drive *d, int k) { if (d->points[0] != (k == 0)) assert(drive_toggle_points(d, 0)); if (k && d->points[1] != (k == 1)) assert(drive_toggle_points(d, 1)); }
int main(void) { setvbuf(stdout, NULL, _IONBF, 0);
    game_new(&g, 4);
    for (int l = 0; l < N_LINES; l++) for (int t = 0; t < N_QTYPES; t++) if (t != Q_SHUNT) for (int e = 0; e < N_ENGINES; e += 3) for (int back = 0; back < 2; back++) {
        int n = LINES[l].stops - 1; if (n > 3) n = 3;
        for (int s = 0; s < 4; s++) g.line[l].sec[s].signal = 1;
        g.quest[0] = (Quest){.live = 1, .type = t, .line = l, .from = back ? n : 0, .to = back ? 0 : n, .seed = 1234 + l * 77 + t, .weather = t == Q_SPECIAL ? W_SNOW : W_CLEAR};
        g.eng[e].useful = 55;
        drive_start(&d, &g, 0, e); assert(d.ns < MAX_SAMP && d.nm < MAX_MARKS);
        int i = 0; for (; i < 60 * 60 * 12 && d.state != D_DONE; i++) { d.whistle = false; autodrive(&d); drive_step(&d, 1 / 60.f); assert(isfinite(d.s) && isfinite(d.v)); }
        if (d.state != D_DONE || d.score < 70 || (e == 0 && !back)) { printf("%-15s %-9s %-10s len %4.0f time %3.0f par %3.0f score %d |", LINES[l].name, qtype_name(t), ENGINES[e].name, d.len, d.time, d.par, d.score); for (int f = 0; f < N_FAULTS; f++) printf(" %.0f", d.fault[f]); printf(" p%.0f w%.2f s%.0f\n", d.pressure, d.water, d.s); }
        assert(d.state == D_DONE);
    }
    // Reckless driving must fail.
    g.quest[0] = (Quest){.live = 1, .type = Q_EXPRESS, .line = 0, .from = 0, .to = 3, .seed = 9}; drive_start(&d, &g, 0, 4);
    for (int i = 0; i < 60 * 600 && d.state != D_DONE; i++) { d.regulator = 1; d.brake = 0; if (d.fire < .7f) drive_shovel(&d); d.injector = d.water < .5f; drive_step(&d, 1 / 60.f); }
    printf("reckless score %d\n", d.score); assert(d.state == D_DONE && d.score < 40);
    // Every yard can be solved.
    for (int seed = 1; seed < 30; seed++) {
        g.quest[0] = (Quest){.live = 1, .type = Q_SHUNT, .line = 0, .from = 0, .to = 1, .seed = seed * 7919}; drive_start(&d, &g, 0, seed % N_ENGINES);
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
    puts("drive ok"); return 0;
}
