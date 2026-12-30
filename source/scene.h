// Builds the view from the cab as lit, textured triangles. Portable C.
#pragma once
#include "drive.h"
#ifndef MAX_VERTS
#define MAX_VERTS 32000
#endif
// Surfaces: each has a picture in gfx/surface. Mid grey leaves the colour alone. GLOSS shows what shiny paint reflects.
typedef enum { PLAIN, GRASS, BALLAST, WOOD, BRICK, STONE, SLATE, METAL, WATER, GRAIN, WINDOW, GLOSS, LEAF, PINE, TUFT, TYRE, WHEEL, SHADOW, PUFF, N_SURF } Surf;
#define SURF_NAMES {"plain", "grass", "ballast", "wood", "brick", "stone", "slate", "metal", "water", "grain", "window", "gloss", "leaf", "pine", "tuft", "tyre", "wheel", "shadow", "puff"}
#define UV_ONE 512 // this much u or v is one repeat of the picture; v runs downwards
typedef struct { float x, y, z; uint8_t r, g, b, a; int16_t u, v; } Vert;
// Triangles that share a surface, to be drawn in this order.
typedef enum { B_SKY, B_SOLID, B_GLOSS, B_CUTOUT, B_CLEAR } Blend; // sky ignores depth; clear is see-through and leaves depth alone
typedef struct { uint8_t surf, blend; int first, count; } Batch;
typedef struct { float yaw, pitch; int sky; } Camera; // vertices are camera-relative; the first `sky` of them are backdrop
// back: 0 facing forwards, 1 turned right round to face the train
// look: -1 leaning out left, 0 in the cab, +1 leaning out right (in-between while moving)
int scene_build(Vert *out, int max, const Drive *d, float look, float back, float pan, float t, Camera *cam);
// The title screen: the train seen from beside the line, `ahead` metres in front of it and `side` metres across.
int scene_title(Vert *out, int max, const Drive *d, float ahead, float side, float high, float t, Camera *cam);
#define STALL_FACING(i) (((i) - 3.5f) * .29f + 3.14159f) // which way engine i faces in its stall, and so where the turntable must point
// The roundhouse: outx 0 = everyone in their stalls, 1 = engine `sel` out on the turntable, which faces `turn`.
int scene_round(Vert *out, int max, const Game *g, int sel, float outx, float turn, float t, Camera *cam);
uint32_t scene_sky(int weather);
// Where the parts of the cab that carry lettering are on the screen, after scene_build.
enum { SPOT_SPEED, SPOT_STEAM, SPOT_WATER, SPOT_FIRE, N_SPOTS };
extern float cab_spot[N_SPOTS][2];
// Sorts the triangles just built into batches. Fills idx with n vertex numbers and returns how many batches there are.
#define MAX_BATCHES 160
int scene_batches(int n, int sky, uint16_t *idx, Batch *b);
