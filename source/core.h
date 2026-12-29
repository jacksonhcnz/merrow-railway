// Railway simulation: portable C, no 3DS headers, so it can be tested on a PC.
#pragma once
#define GAME_VERSION "0.12.1" // shown on the title menu and in the options; raise it with every update
#include <stdbool.h>
#include <stdint.h>

#define N_STATIONS 16
#define N_LINES 6
#define N_ENGINES 8
#define MAX_SEC 4
#define MAX_STOPS (MAX_SEC + 1)
#define N_QUESTS N_ENGINES // quest[e] is engine e's own job (the player sees "jobs")
#define DAY_START 360   // 06:00, in minutes
#define DAY_END 1320    // 22:00
#define DAYS_PER_WEEK 5
#define FIRST_RATE 90.0f // usefulness at or above this works at 100%

typedef struct { const char *name; short x, y; unsigned char size, goods; } StationDef;
typedef struct {
    const char *name; bool main; unsigned char stops; signed char st[MAX_STOPS];
    uint32_t color; signed char coast; // which side the sea is on: -1, 0, +1
    float grade; const char *blurb;
} LineDef;
typedef struct {
    const char *name, *wheels; uint32_t body, trim;
    int mph; float te, mass; unsigned char pax, goods, shunt; // 1..3 suitability
    const char *blurb;
} EngineDef;

#define N_PAINTS 12
// What it takes to welcome an engine or open a line: engines that have ever been
// First Rate, and quests of two kinds.
extern const uint32_t PAINTS[N_PAINTS];
extern const StationDef STATIONS[N_STATIONS];
extern const LineDef LINES[N_LINES];
extern const EngineDef ENGINES[N_ENGINES];
extern const int LIMITS[4];
typedef struct { uint8_t first, type[2], n[2]; } Need;
extern const Need ENGINE_NEED[N_ENGINES], LINE_NEED[N_LINES];

typedef enum { JOB_PASSENGER, JOB_CARGO, JOB_SHUNT, N_JOBS } Job;
typedef enum { ES_STATION, ES_RUNNING, ES_BROKEN, ES_WORKSHOP } EngState;
typedef enum { Q_PASSENGER, Q_CARGO, Q_SHUNT, Q_EXPRESS, Q_SPECIAL, Q_RESCUE, N_QTYPES } QType;
typedef enum { W_CLEAR, W_SUNSET, W_RAIN, W_SNOW, W_FOG, W_LEAVES, N_WEATHERS } Weather;
typedef enum { KIT_NONE, KIT_PLOUGH, KIT_LAMP, KIT_BRUSH, N_KITS } Kit; // one fitting at a time on the front of an engine

typedef struct { uint8_t limit, signal, blocked; float cond; } Section;
typedef struct {
    uint8_t owned, crew, weather, forecast; Section sec[MAX_SEC];
    float pax[MAX_STOPS], cargo[MAX_STOPS]; float today, yesterday; // passengers and cargo carried
} Line;
typedef struct {
    uint8_t owned, job, state, firstRate; int8_t line, stop, dir; uint8_t kit;
    float useful, cond, pos, timer; int load; float carried; // today
} Engine;
typedef struct { uint8_t paint[3]; float clean, oil; } Care; // paint: body, trim, wheels; 0 = as built
typedef struct {
    uint8_t live, type, line, from, to, weather, story; uint32_t seed; int unused, days; // the unused fields once held money; saves keep their places
} Quest;
typedef enum { G_PASSENGERS, G_CARGO, G_QUESTS, G_FIRST, N_GOALS } GoalType;
typedef struct {
    int week, pax, cargo, quests, incidents; float unused[2];
    int grade, standing; uint8_t met[2]; GoalType goal[2]; int target[2];
} Report;

typedef struct {
    uint32_t magic, version;
    uint32_t rng; int day; float minute, unused, rep;
    Line line[N_LINES]; Engine eng[N_ENGINES]; Quest shared[4]; // before version 4, jobs were not tied to engines
    Report now, last; uint8_t reportReady, seenIntro, jobs, unused2; // jobs: done by the track gang today
    char news[72]; float newsAge;
    // Added in version 2. Older saves end here.
    Care care[N_ENGINES]; uint16_t done[N_QTYPES]; uint32_t earned; // quests finished by kind; engines that have been First Rate
    // Added in version 4.
    Quest quest[N_QUESTS];
} Game;

void  game_new(Game *g, uint32_t seed);
void  game_tick(Game *g, float minutes);
float engine_power(const Engine *e);          // 0..1 how well it works right now
int   job_stars(int engine, int job);
int   quest_job(int qtype);
bool  engine_assign(Game *g, int e, int line, int job); // line -1 = shed
int   first_rates(const Game *g);
int   need_have(const Game *g, const Need *n, int i); // i: 0 First Rate engines, 1 and 2 quests
int   need_want(const Need *n, int i);
bool  need_met(const Game *g, const Need *n);
bool  line_joins(const Game *g, int l);
uint32_t engine_paint(const Game *g, int e, int part);
void  engine_cleaned(Game *g, int e);
void  engine_oiled(Game *g, int e);
#define GANG_JOBS 3 // relaying and signal building each day
int   gang_left(const Game *g);
void  gang_send(Game *g, int l);                // the big gang looks after one line at a time
const char *quest_helps(const Game *g, int type); // who or what this kind of quest brings closer, or NULL
bool  service_engine(Game *g, int e);
bool  relay_section(Game *g, int l, int s);
bool  build_signal(Game *g, int l, int s);
void  cycle_limit(Game *g, int l, int s);
int   safe_limit(float cond);                 // highest safe index into LIMITS
int   goal_value(const Game *g, int i);
const char *goal_text(int type);
int   quest_finish(Game *g, int q, int e, int score); // returns usefulness gained
const char *quest_title(const Quest *q);
const char *quest_story(const Quest *q);
const char *qtype_name(int t);
float section_px(int l, int s);
void  engine_xy(const Game *g, int e, float *x, float *y);
int   kit_for(int weather);                     // the fitting a kind of weather calls for
const char *kit_name(int kit);
const char *weather_name(int weather);
void  engine_fit(Game *g, int e, int kit);
float weather_pace(const Game *g, int e);      // how much the weather slows an engine at work
int   rescue_section(const Quest *q);          // where the rescue is needed
void  game_upgrade(Game *g);                   // brings a save from an older version up to date
bool  game_valid(const Game *g);
uint32_t rnd(uint32_t *s);
float rndf(uint32_t *s);
