// Sweeps every line and kind of job, checking the 3D scene stays inside its vertex budget.
#include "../source/scene.h"
#include <assert.h>
#include <math.h>
#include <stdio.h>
static Vert v[MAX_VERTS]; static Game g; static Drive d;
int main(void) {
    int worst = 0; long sum = 0, n = 0; Camera c; game_new(&g, 1);
    for (int l = 0; l < N_LINES; l++) for (int t = 0; t < N_QTYPES; t++) for (int w = 0; w < 4; w++) {
        for (int s = 0; s < 4; s++) g.line[l].sec[s].signal = 1;
        g.quest[0] = (Quest){.live = 1, .type = t, .line = l, .from = 0, .to = 2, .weather = w, .seed = 99 + w + t * 5};
        drive_start(&d, &g, 0, t);
        for (float s = 20; s < d.len; s += 55) for (int k = -1; k <= 3; k++) { if (k == 0 && s > 400) continue;
            d.s = s; d.regulator = 1; int m = scene_build(v, MAX_VERTS, &d, k > 1 ? k * 2 - 5 : k, k > 1, 0, s, &c); if (m > worst) worst = m; sum += m; n++;
            assert(m < MAX_VERTS - 24 && m % 3 == 0 && c.sky % 3 == 0); for (int i = 0; i < m; i += 7) assert(isfinite(v[i].x + v[i].y + v[i].z));
        }
    }
    printf("scene ok: %ld views, average %ld vertices, worst %d of %d\n", n, sum / n, worst, MAX_VERTS); return 0;
}
