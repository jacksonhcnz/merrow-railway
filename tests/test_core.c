#include "../source/core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static Game g;
static void run(int days) { int d = g.day + days; while (g.day < d && !g.over) { game_tick(&g, 1); g.reportReady = 0; } }
int main(void) {
    game_new(&g, 5); assert(game_valid(&g));
    // First Rate engines work at 100%, tired ones do not, and a good quest restores them.
    g.eng[0].useful = 95; assert(engine_power(&g.eng[0]) == 1.0f);
    g.eng[0].useful = 40; assert(engine_power(&g.eng[0]) < 0.7f);
    quest_finish(&g, 0, 0, 85); assert(g.eng[0].useful == 100 && g.eng[0].firstRate && !g.quest[0].live);
    float u = g.eng[0].useful; run(2); assert(g.eng[0].useful < u); run(4); assert(!g.eng[0].firstRate);
    // Purchases need money and a connection.
    g.money = 10; assert(!buy_line(&g, 2)); g.money = 20000;
    assert(!buy_line(&g, 4)); assert(buy_line(&g, 3)); assert(buy_line(&g, 4)); assert(!buy_line(&g, 4));
    assert(buy_engine(&g, 2)); assert(!buy_engine(&g, 2)); assert(engine_assign(&g, 2, 3, JOB_SHUNT));
    assert(service_engine(&g, 2)); assert(!engine_assign(&g, 2, 1, JOB_CARGO)); run(1); assert(g.eng[2].state != ES_WORKSHOP);
    // Never more than two trains in a signalled section, one otherwise.
    game_new(&g, 9); g.money = 1e6;
    for (int e = 2; e < 6; e++) { assert(buy_engine(&g, e)); }
    for (int e = 0; e < 6; e++) assert(engine_assign(&g, e, 0, JOB_PASSENGER));
    buy_signal(&g, 0, 1);
    for (int i = 0; i < 960 * 12; i++) {
        game_tick(&g, 1); g.reportReady = 0; int c[MAX_SEC] = {0};
        for (int e = 0; e < 6; e++) if (g.eng[e].state == ES_RUNNING && g.eng[e].pos > 0) c[g.eng[e].dir > 0 ? g.eng[e].stop : g.eng[e].stop - 1]++;
        for (int s = 0; s < 4; s++) assert(c[s] <= (s == 1 ? 2 : 1));
        assert(game_valid(&g));
    }
    // Unsafe speed on worn track eventually blocks the line; relaying reopens it.
    game_new(&g, 3); g.money = 1e6; g.line[0].crew = 0; for (int s = 0; s < 4; s++) { g.line[0].sec[s].limit = 3; g.line[0].sec[s].cond = 25; }
    run(8); int b = -1; for (int s = 0; s < 4; s++) if (g.line[0].sec[s].blocked) b = s;
    assert(b >= 0 && relay_section(&g, 0, b) && !g.line[0].sec[b].blocked);
    // Balance report: does nothing / keeps up with quests and upkeep.
    for (int mode = 0; mode < 2; mode++) for (int seed = 1; seed <= 3; seed++) {
        game_new(&g, seed * 17);
        printf("%s seed %d:", mode ? "active" : "idle  ", seed);
        for (int w = 0; w < 10 && !g.over; w++) {
            for (int d = 0; d < 5; d++) {
                run(1);
                if (mode) {
                    int e = 0; for (int k = 0; k < N_ENGINES; k++) if (g.eng[k].owned && g.eng[k].useful < g.eng[e].useful) e = k;
                    for (int q = 0; q < N_QUESTS; q++) if (g.quest[q].live) { quest_finish(&g, q, e, 78); break; }
                    for (int k = 0; k < N_ENGINES; k++) if (g.eng[k].owned && g.eng[k].cond < 45) service_engine(&g, k);
                    for (int l = 0; l < N_LINES; l++) for (int s = 0; s < LINES[l].stops - 1; s++)
                        if (g.line[l].owned && (g.line[l].sec[s].blocked || g.line[l].sec[s].cond < 50)) relay_section(&g, l, s);
                    for (int k = 2; k < N_ENGINES; k++) if (!g.eng[k].owned && g.money > ENGINES[k].price + 300) { if (buy_engine(&g, k)) { int L = 0; for (int l = 0; l < N_LINES; l++) if (g.line[l].owned) L = l; engine_assign(&g, k, L, ENGINES[k].pax >= ENGINES[k].goods ? JOB_PASSENGER : JOB_CARGO); } break; }
                    for (int l = 2; l < N_LINES; l++) if (!g.line[l].owned && g.money > LINES[l].price + 300) { buy_line(&g, l); break; }
                }
            }
            printf(" %d[%d]", (int)g.money, g.last.grade);
        }
        int le = 0, ee = 0; for (int i = 0; i < N_LINES; i++) le += g.line[i].owned; for (int i = 0; i < N_ENGINES; i++) ee += g.eng[i].owned;
        printf("  rep %.0f lines %d engines %d over %d\n", g.rep, le, ee, g.over);
    }
    puts("core ok"); return 0;
}
