// Sweeps every line and kind of job, checking the 3D scene stays inside its vertex budget.
#include "../source/scene.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
static Vert v[MAX_VERTS]; static uint16_t idx[MAX_VERTS]; static Batch b[MAX_BATCHES]; static int most_b;
// Every triangle must land in exactly one batch.
static void batches(int m, int sky) {
    int n = scene_batches(m, sky, idx, b), k = 0; static uint8_t seen[MAX_VERTS]; assert(n <= MAX_BATCHES); if (n > most_b) most_b = n; memset(seen, 0, m);
    for (int i = 0; i < n; i++) { assert(b[i].first == k && b[i].count > 0 && b[i].count % 3 == 0 && b[i].surf < N_SURF); k += b[i].count; } assert(k == m); for (int i = 0; i < m; i++) { assert(idx[i] < m && !seen[idx[i]]); seen[idx[i]] = 1; }
}
static Game g; static Drive d;
int main(void) {
    int worst = 0; long sum = 0, n = 0; Camera c; game_new(&g, 1);
    for (int l = 0; l < N_LINES; l++) for (int t = 0; t < N_QTYPES; t++) for (int w = 0; w < N_WEATHERS; w++) {
        for (int s = 0; s < 4; s++) g.line[l].sec[s].signal = 1;
        g.quest[0] = (Quest){.live = 1, .type = t, .line = l, .from = 0, .to = 2, .weather = w, .seed = 99 + w + t * 5};
        for (int e = 0; e < N_ENGINES; e++) g.eng[e].kit = kit_for(w); drive_start(&d, &g, 0, t); if (d.rescue) d.stage = w % 2 ? R_PUSH : R_HOME;
        for (float s = 20; s < d.len; s += 80) for (int k = -1; k <= 3; k++) { if (k == 0 && s > 400) continue;
            d.s = s; d.regulator = 1; int m = scene_build(v, MAX_VERTS, &d, k > 1 ? k * 2 - 5 : k, k > 1, 0, s, &c); if (m > worst) worst = m; sum += m; n++; batches(m, c.sky);
            assert(m < MAX_VERTS - 24 && m % 3 == 0 && c.sky % 3 == 0); for (int i = 0; i < m; i += 7) assert(isfinite(v[i].x + v[i].y + v[i].z));
        }
    }
    // The crane at work, and the roundhouse.
    for (int l = 0; l < N_LINES; l++) for (int story = 0; story < 3; story++) { g.quest[0] = (Quest){.live = 1, .type = Q_RESCUE, .line = l, .from = 0, .to = 2, .story = story, .seed = 5 + l}; drive_start(&d, &g, 0, 7); d.stage = R_LIFT; d.s = d.site - 15; for (int i = 0; i < 6; i++) { d.hx = i - 3; d.cur = i & 1; d.load = i > 2 ? d.cur : -1; int m = scene_build(v, MAX_VERTS, &d, 0, 0, 0, i, &c); if (m > worst) worst = m; assert(m < MAX_VERTS - 24 && m % 3 == 0); } }
    int most = 0; for (int own = 0; own < 2; own++) for (int e = -1; e < N_ENGINES; e++) for (int i = 0; i <= 4; i++) { for (int k = 0; k < N_ENGINES; k++) { g.eng[k].owned = own; g.care[k].clean = 100; } int m = scene_round(v, MAX_VERTS, &g, e, i / 4.f, i, i, &c); if (m > most) most = m; batches(m, c.sky); assert(m < MAX_VERTS - 24 && m % 3 == 0); for (int k = 0; k < m; k += 5) assert(isfinite(v[k].x + v[k].y + v[k].z)); }
    // The title screen, all along its run.
    int title = 0; for (int e = 0; e < N_ENGINES; e++) { g.quest[0] = (Quest){.live = 1, .type = Q_PASSENGER, .line = 0, .from = 0, .to = 2, .seed = 21}; drive_start(&d, &g, 0, e); d.v = 13; d.regulator = .7f; for (d.s = 170; d.s < 750; d.s += 5) { d.wheel = d.s; int m = scene_title(v, MAX_VERTS, &d, 11 + e, 3 + e * .3f, 2.5f, d.s / 13, &c); if (m > title) title = m; assert(m < MAX_VERTS - 24 && m % 3 == 0); batches(m, c.sky); for (int i = 0; i < m; i += 7) assert(isfinite(v[i].x + v[i].y + v[i].z)); } }
    printf("title: at most %d vertices\n", title);
    printf("roundhouse: at most %d vertices\n", most);
    printf("batches: at most %d\n", most_b); printf("scene ok: %ld views, average %ld vertices, worst %d of %d\n", n, sum / n, worst, MAX_VERTS); return 0;
}
