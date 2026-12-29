// Builds the view from the cab as coloured triangles. Portable C.
#pragma once
#include "drive.h"
#define MAX_VERTS 21000
typedef struct { float x, y, z; uint8_t r, g, b, a; } Vert;
typedef struct { float yaw, pitch; int sky; } Camera; // vertices are camera-relative; the first `sky` of them are backdrop
// back: 0 facing forwards, 1 turned right round to face the train
// look: -1 leaning out left, 0 in the cab, +1 leaning out right (in-between while moving)
int scene_build(Vert *out, int max, const Drive *d, float look, float back, float pan, float t, Camera *cam);
uint32_t scene_sky(int weather);
