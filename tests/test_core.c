#include "../source/core.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
static Game g;
static void run(int days) { int d = g.day + days; while (g.day < d) { game_tick(&g, 1); g.reportReady = 0; } }
int main(void) {
    game_new(&g, 5); assert(game_valid(&g));
    // First Rate engines work at 100%, tired ones do not, and a good quest restores them.
    g.eng[0].useful = 95; assert(engine_power(&g.eng[0]) == 1.0f);
    g.eng[0].useful = 40; assert(engine_power(&g.eng[0]) < 0.7f);
    quest_finish(&g, 0, 0, 85); assert(g.eng[0].useful == 100 && g.eng[0].firstRate && !g.quest[0].live);
    float u = g.eng[0].useful; run(2); assert(g.eng[0].useful < u); run(4); assert(!g.eng[0].firstRate);
    // Engines and lines arrive by milestone, never before.
    game_new(&g, 5); run(3); assert(!g.eng[2].owned && !g.line[2].owned);
    g.quest[0] = (Quest){.live = 1, .type = Q_SHUNT, .line = 0, .from = 0, .to = 1}; quest_finish(&g, 0, 0, 60); assert(!g.eng[2].owned && g.done[Q_SHUNT] == 1);
    g.quest[0] = (Quest){.live = 1, .type = Q_EXPRESS, .line = 0, .from = 0, .to = 1}; quest_finish(&g, 0, 0, 90); assert(g.eng[2].owned && first_rates(&g) == 1);
    assert(engine_assign(&g, 2, 0, JOB_SHUNT)); assert(service_engine(&g, 2)); assert(!engine_assign(&g, 2, 1, JOB_CARGO)); run(1); assert(g.eng[2].state != ES_WORKSHOP);
    // Cleaning and oiling help, but cannot make an engine First Rate.
    g.eng[1].useful = 88; g.care[1].clean = 0; engine_cleaned(&g, 1); assert(g.eng[1].useful < FIRST_RATE && g.care[1].clean == 100);
    g.eng[1].cond = 50; g.care[1].oil = 0; engine_oiled(&g, 1); assert(g.eng[1].cond == 60);
    // Never more than two trains in a signalled section, one otherwise.
    game_new(&g, 9);
    for (int e = 2; e < 6; e++) { g.eng[e].owned = 1; g.eng[e].line = -1; }
    for (int e = 0; e < 6; e++) assert(engine_assign(&g, e, 0, JOB_PASSENGER));
    build_signal(&g, 0, 1);
    for (int i = 0; i < 960 * 12; i++) {
        game_tick(&g, 1); g.reportReady = 0; int c[MAX_SEC] = {0};
        for (int e = 0; e < 6; e++) if (g.eng[e].state == ES_RUNNING && g.eng[e].pos > 0) c[g.eng[e].dir > 0 ? g.eng[e].stop : g.eng[e].stop - 1]++;
        for (int s = 0; s < 4; s++) assert(c[s] <= (s == 1 ? 2 : 1));
        assert(game_valid(&g));
    }
    // Unsafe speed on worn track eventually blocks the line; relaying reopens it.
    game_new(&g, 3); g.line[0].crew = 0; for (int s = 0; s < 4; s++) { g.line[0].sec[s].limit = 3; g.line[0].sec[s].cond = 25; }
    run(8); int b = -1; for (int s = 0; s < 4; s++) if (g.line[0].sec[s].blocked) b = s;
    int r = 0; for (int q = 0; q < N_QUESTS; q++) r += g.quest[q].live && g.quest[q].type == Q_RESCUE; assert(r);
    assert(b >= 0 && relay_section(&g, 0, b) && !g.line[0].sec[b].blocked);
    // Balance report: does nothing / keeps up with quests and upkeep.
    for (int mode = 0; mode < 2; mode++) for (int seed = 1; seed <= 3; seed++) {
        game_new(&g, seed * 17);
        printf("%s seed %d:", mode ? "active" : "idle  ", seed);
        for (int w = 0; w < 10; w++) {
            for (int d = 0; d < 5; d++) {
                run(1);
                if (mode) {
                    int e = -1; for (int k = 0; k < N_ENGINES; k++) if (g.eng[k].owned && g.quest[k].live && (e < 0 || g.eng[k].useful < g.eng[e].useful)) e = k;
                    if (e >= 0) quest_finish(&g, e, e, 78);
                    for (int k = 0; k < N_ENGINES; k++) if (g.eng[k].owned && g.eng[k].cond < 45) service_engine(&g, k);
                    for (int l = 0; l < N_LINES; l++) for (int s = 0; s < LINES[l].stops - 1; s++)
                        if (g.line[l].owned && (g.line[l].sec[s].blocked || g.line[l].sec[s].cond < 50)) relay_section(&g, l, s);
                    for (int k = 0; k < N_ENGINES; k++) if (g.eng[k].owned && g.eng[k].line < 0) { int L = 0, low = 99; for (int l = 0; l < N_LINES; l++) if (g.line[l].owned) { int n = 0; for (int o = 0; o < N_ENGINES; o++) n += g.eng[o].owned && g.eng[o].line == l; if (n < low) { low = n; L = l; } } engine_assign(&g, k, L, job_stars(k, 0) > 1 ? JOB_PASSENGER : JOB_CARGO); }
                }
            }
            printf(" %d[%d]", (int)g.rep, g.last.grade);
        }
        int le = 0, ee = 0; for (int i = 0; i < N_LINES; i++) le += g.line[i].owned; for (int i = 0; i < N_ENGINES; i++) ee += g.eng[i].owned;
        assert(mode == 0 || (le == N_LINES && ee == N_ENGINES)); // every milestone can be reached
        printf("  rep %.0f lines %d engines %d\n", g.rep, le, ee);
    }
    // Weather: the right fitting keeps an engine at full speed, and helps the others on the line.
    game_new(&g, 6); g.eng[1].line = 0; g.line[0].weather = W_SNOW; assert(weather_pace(&g, 0) == .5f && weather_pace(&g, 1) == .5f);
    engine_fit(&g, 0, KIT_PLOUGH); assert(weather_pace(&g, 0) == 1 && weather_pace(&g, 1) > .8f); assert(engine_assign(&g, 0, 1, JOB_CARGO) && g.eng[0].kit == KIT_PLOUGH);
    int seen[N_WEATHERS] = {0}, rescues = 0; for (int i = 0; i < 200; i++) { run(1); assert(game_valid(&g)); for (int l = 0; l < N_LINES; l++) seen[g.line[l].weather]++; for (int q = 0; q < N_QUESTS; q++) rescues += g.quest[q].live && g.quest[q].type == Q_RESCUE; }
    printf("weather over 1200 line-days: clear %d snow %d fog %d leaves %d\n", seen[W_CLEAR], seen[W_SNOW], seen[W_FOG], seen[W_LEAVES]); assert(seen[W_SNOW] > 20 && seen[W_FOG] > 20 && seen[W_LEAVES] > 20 && rescues);
    // A good rescue clears a blocked section.
    g.line[0].sec[2].blocked = 1; g.quest[0] = (Quest){.live = 1, .type = Q_RESCUE, .line = 0, .from = 1, .to = 3, .days = 2}; quest_finish(&g, 0, 0, 80); assert(!g.line[0].sec[2].blocked);
    // Saves from version 1 are brought up to date, whatever was in the unused bytes.
    game_new(&g, 8); g.version = 1; g.unused = -5000; g.unused2 = 1; g.eng[0].kit = 200; g.line[1].weather = 99; assert(!game_valid(&g)); game_upgrade(&g); assert(game_valid(&g) && !g.eng[0].kit);
    g.version = 2; g.now.goal[1] = G_FIRST; g.now.target[1] = 800; g.done[Q_CARGO] = 3; g.earned = 5; g.jobs = 1; memset(g.quest, 0, sizeof g.quest); g.eng[4].owned = 1; g.shared[2] = (Quest){.live = 1, .type = Q_CARGO, .line = 1, .from = 0, .to = 2, .days = 3}; game_upgrade(&g); assert(g.quest[0].type == Q_CARGO && g.quest[1].live && g.quest[4].live && !g.quest[2].live && game_valid(&g) && g.now.target[1] < 5 && g.done[Q_CARGO] == 3 && g.earned == 5 && gang_left(&g) == GANG_JOBS);
    // The gang does three jobs a day, and the big gang minds one line at a time.
    game_new(&g, 2); assert(build_signal(&g, 0, 0) && relay_section(&g, 0, 1) && relay_section(&g, 1, 0) && !relay_section(&g, 1, 1)); run(1); assert(relay_section(&g, 1, 1));
    gang_send(&g, 1); gang_send(&g, 0); assert(g.line[0].crew == 2 && g.line[1].crew == 1); assert(quest_helps(&g, Q_SHUNT) && !strcmp(quest_helps(&g, Q_SHUNT), "Pocket"));
    // Every engine has its own job, a new one each morning. One that goes badly waits for another go.
    game_new(&g, 4); for (int e = 0; e < N_ENGINES; e++) assert(g.quest[e].live == g.eng[e].owned);
    quest_finish(&g, 0, 0, 20); assert(g.quest[0].live); quest_finish(&g, 0, 0, 90); assert(!g.quest[0].live); run(1); assert(g.quest[0].live); assert(!g.eng[2].owned == !g.quest[2].live);
    puts("core ok"); return 0;
}
