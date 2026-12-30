// Cab driving and shunting, also portable C.
#pragma once
#include "core.h"
#define STEP 5.0f
#define MAX_SAMP 700
#define MAX_MARKS 32
#define MAX_WAG 8
#define MPH 2.23694f
typedef struct { float x, y, z, h; } Samp;           // world position, heading
typedef enum { M_LIMIT, M_SIGNAL, M_STATION, M_WHISTLE, M_CRANE, M_SITE } MarkType;
typedef struct { uint8_t type, done, clear, station; int value; float s, wait; } Mark;
typedef enum { FT_TUNNEL, FT_BRIDGE, FT_CROSSING } FeatType;
typedef struct { uint8_t type, style; float s0, s1; } Feat; // something the line passes through or over
#define MAX_FEATS 8
typedef struct { float s; int8_t siding; uint8_t color, want; } Wagon; // s = near end; siding -1 = coupled; want 0 none, else siding+1
typedef struct { float s; uint8_t done; } Drift;     // deep snow across the rails
#define DRIFT_LEN 14.0f
#define MAX_DRIFTS 8
// A rescue: fetch the crane, push it to the red flag, lift each stray back, take everyone home.
typedef enum { R_FETCH, R_PUSH, R_LIFT, R_COUPLE, R_HOME } Rescue;
typedef struct { uint8_t kind, on; float s, lat, h, tilt; } Stray; // kind 0-3 wagon, 4 coach, 5 little engine
#define N_STRAYS 2
#define CRANE_LEN 13.0f
#define PIVOT 6.5f       // the jib turns this far back from the front of the crane
#define HOOK_TO_BASE 3.6f // from the hook down to the wheels of what it carries
typedef enum { D_RUN, D_DONE } DState;
typedef enum { F_SPEED, F_SIGNAL, F_STATION, F_ROUGH, F_LATE, F_BUMP, F_WHISTLE, F_WATER, F_STUCK, F_STEAM, F_COAL, F_FLOOD, N_FAULTS } Fault;
typedef struct {
    // inputs, set by the player each frame
    float regulator, brake; int reverser; bool injector, whistle, fillCoal, fillWater, vent; int points[2]; // points: 1 = diverge
    float craneX, craneY; bool craneHook; // crane: -1..1 across and up, and hook on
    // state
    uint32_t paint[3]; int kit; Drift drift[MAX_DRIFTS]; int nd; float stuck, spray;
    bool rescue; Rescue stage; float craneS, site; Stray stray[N_STRAYS]; int cur, load; // load: stray on the hook, or -1
    float hx, hvx, hy, hvy, sway, swayV, reach; // hook across, height, swing, and how far out it is
    Quest q; int engine; float useful, rough; // rough: 0 burns cleanly .. 1 badly kept, so it smokes
    Samp samp[MAX_SAMP]; int ns; float len, s, v, acc;
    float pressure, water, fire, shovel, wheel;     // water and fire: 0..1, in the boiler and firebox
    float choke; bool choked, flooded; // too much coal smothers the fire (0..1); too much water gets into the cylinders
    float plume; bool burst, hot; // steam being let off, whether by the safety valve, and a warning given
    float coal, coalMax, tank, tankMax, dry; bool lowCoal, lowTank; // in the tender: shovelfuls, and boilerfuls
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
#define FIRE_HIGH .88f     // the red parts at the top of the coal and water gauges
#define WATER_HIGH .93f
#define P_HIGH 210.0f    // the red part of the steam gauge
#define P_MAX 240.0f     // where the safety valve lifts by itself
bool  drive_shovel(Drive *d);                     // true if coal went on
bool  drive_can_fill(const Drive *d);             // standing by a water crane and coal heap
void  drive_uncouple(Drive *d);
bool  drive_toggle_points(Drive *d, int i);
Samp  drive_at(const Drive *d, float s);
bool  drive_in_tunnel(const Drive *d, float s);
float siding_off(int siding, float s);
int   drive_siding(const Drive *d);
bool  crane_can_hook(const Drive *d);
float consist_front(const Drive *d);
const char *fault_name(int f);
extern const char *const WAGON_NAMES[4];
#define WAGON_LEN 9.0f
#define YARD0 240.0f     // route distance where the first points are
#define YARD_END 130.0f  // buffers, measured from YARD0
#define P2_AT 20.0f      // second points
#define YARD_CLEAR 55.0f // wagons left beyond here foul nothing
