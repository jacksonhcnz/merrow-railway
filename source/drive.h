// Cab driving and shunting, also portable C.
#pragma once
#include "core.h"
#define STEP 5.0f
#define MAX_SAMP 700
#define MAX_MARKS 32
#define MAX_WAG 8
#define MPH 2.23694f
typedef struct { float x, y, z, h; } Samp;           // world position, heading
typedef enum { M_LIMIT, M_SIGNAL, M_STATION, M_WHISTLE } MarkType;
typedef struct { uint8_t type, done, clear, station; int value; float s, wait; } Mark;
typedef enum { FT_TUNNEL, FT_BRIDGE, FT_CROSSING } FeatType;
typedef struct { uint8_t type, style; float s0, s1; } Feat; // something the line passes through or over
#define MAX_FEATS 8
typedef struct { float s; int8_t siding; uint8_t color, want; } Wagon; // s = near end; siding -1 = coupled; want 0 none, else siding+1
typedef enum { D_RUN, D_DONE } DState;
typedef enum { F_SPEED, F_SIGNAL, F_STATION, F_ROUGH, F_LATE, F_BUMP, F_WHISTLE, F_WATER, N_FAULTS } Fault;
typedef struct {
    // inputs, set by the player each frame
    float regulator, brake; int reverser; bool injector, whistle; int points[2]; // points: 1 = diverge
    // state
    Quest q; int engine; float useful;
    Samp samp[MAX_SAMP]; int ns; float len, s, v, acc;
    float pressure, water, fire, shovel, wheel;
    Mark mark[MAX_MARKS]; int nm; int next; Feat feat[MAX_FEATS]; int nf;
    int sec[4]; float secStart[5]; int nsec; int limit;
    float time, par, board; int boarding, ready; // mark index being served, or -1
    float loadMass; int wagons;
    // shunting
    bool shunt; Wagon wag[MAX_WAG]; int nw, coupled, keep; int order[MAX_WAG]; // order[0] is next to the engine
    DState state; float fault[N_FAULTS]; int score; float roughCd, slip;
    char msg[56]; float msgT; float puffPhase; int puffs; bool bumped;
} Drive;
void  drive_start(Drive *d, const Game *g, int quest, int engine);
void  drive_step(Drive *d, float dt);
void  drive_shovel(Drive *d);
void  drive_uncouple(Drive *d);
bool  drive_toggle_points(Drive *d, int i);
Samp  drive_at(const Drive *d, float s);
bool  drive_in_tunnel(const Drive *d, float s);
float siding_off(int siding, float s);
int   drive_siding(const Drive *d);
float consist_front(const Drive *d);
const char *fault_name(int f);
extern const char *const WAGON_NAMES[4];
#define WAGON_LEN 9.0f
#define YARD0 240.0f     // route distance where the first points are
#define YARD_END 130.0f  // buffers, measured from YARD0
#define P2_AT 20.0f      // second points
#define YARD_CLEAR 55.0f // wagons left beyond here foul nothing
