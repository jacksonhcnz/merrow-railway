// Railway simulation: portable C, no 3DS headers, so it can be tested on a PC.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define N_STATIONS 16
#define N_LINES 6
#define N_ENGINES 8
#define MAX_SEC 4
#define MAX_STOPS (MAX_SEC + 1)
#define N_QUESTS 4
#define DAY_START 360   // 06:00, in minutes
#define DAY_END 1320    // 22:00
#define DAYS_PER_WEEK 5
#define FIRST_RATE 90.0f // usefulness at or above this works at 100%

typedef struct { const char *name; short x, y; unsigned char size, goods; } StationDef;
typedef struct {
    const char *name; bool main; unsigned char stops; signed char st[MAX_STOPS];
    int price; uint32_t color; signed char coast; // which side the sea is on: -1, 0, +1
    float grade; const char *blurb;
} LineDef;
typedef struct {
    const char *name, *wheels; uint32_t body, trim;
    int mph; float te, mass; unsigned char pax, goods, shunt; // 1..3 suitability
    int price, upkeep; const char *blurb;
} EngineDef;

extern const StationDef STATIONS[N_STATIONS];
extern const LineDef LINES[N_LINES];
extern const EngineDef ENGINES[N_ENGINES];
extern const int LIMITS[4];

typedef enum { JOB_PASSENGER, JOB_CARGO, JOB_SHUNT, N_JOBS } Job;
typedef enum { ES_STATION, ES_RUNNING, ES_BROKEN, ES_WORKSHOP } EngState;
typedef enum { Q_PASSENGER, Q_CARGO, Q_SHUNT, Q_EXPRESS, Q_SPECIAL, N_QTYPES } QType;
typedef enum { W_CLEAR, W_SUNSET, W_RAIN, W_SNOW } Weather;

typedef struct { uint8_t limit, signal, blocked; float cond; } Section;
typedef struct {
    uint8_t owned, crew; Section sec[MAX_SEC];
    float pax[MAX_STOPS], cargo[MAX_STOPS]; float today, yesterday;
} Line;
typedef struct {
    uint8_t owned, job, state, firstRate; int8_t line, stop, dir;
    float useful, cond, pos, timer; int load; float earned;
} Engine;
typedef struct {
    uint8_t live, type, line, from, to, weather, story; uint32_t seed; int reward, days;
} Quest;
typedef enum { G_PASSENGERS, G_CARGO, G_QUESTS, G_PROFIT, N_GOALS } GoalType;
typedef struct {
    int week, pax, cargo, quests, incidents; float income, costs;
    int grade, bonus; uint8_t met[2]; GoalType goal[2]; int target[2];
} Report;

typedef struct {
    uint32_t magic, version;
    uint32_t rng; int day; float minute, money, rep;
    Line line[N_LINES]; Engine eng[N_ENGINES]; Quest quest[N_QUESTS];
    Report now, last; uint8_t reportReady, seenIntro, rescued, over;
    char news[72]; float newsAge;
} Game;

void  game_new(Game *g, uint32_t seed);
void  game_tick(Game *g, float minutes);
float engine_power(const Engine *e);          // 0..1 how well it works right now
int   job_stars(int engine, int job);
int   quest_job(int qtype);
bool  engine_assign(Game *g, int e, int line, int job); // line -1 = shed
bool  buy_line(Game *g, int l);
bool  buy_engine(Game *g, int e);
int   service_cost(const Game *g, int e);
bool  service_engine(Game *g, int e);
int   relay_cost(const Game *g, int l, int s);
bool  relay_section(Game *g, int l, int s);
int   signal_cost(void);
bool  buy_signal(Game *g, int l, int s);
void  cycle_limit(Game *g, int l, int s);
int   safe_limit(float cond);                 // highest safe index into LIMITS
int   crew_cost(int l, int level);
int   goal_value(const Game *g, int i);
const char *goal_text(int type);
int   quest_finish(Game *g, int q, int e, int score); // returns usefulness gained
const char *quest_title(const Quest *q);
const char *quest_story(const Quest *q);
const char *qtype_name(int t);
float section_px(int l, int s);
void  engine_xy(const Game *g, int e, float *x, float *y);
bool  game_valid(const Game *g);
uint32_t rnd(uint32_t *s);
float rndf(uint32_t *s);
