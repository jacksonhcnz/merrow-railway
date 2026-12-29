// Every sound effect is made here at start-up; there are no sample files.
#include "platform.h"
#include <math.h>
#include <stdlib.h>
static float nz(void) { return rand() / (float)RAND_MAX * 2 - 1; }
int synth(int k, s16 *out) {
    static const float secs[N_SOUNDS] = {.22f, .5f, .05f, .3f, .3f, .9f, .3f, .5f};
    int n = secs[k] * SND_RATE; float lp = 0, lp2 = 0;
    if (out) for (int i = 0; i < n; i++) {
        float t = i / (float)SND_RATE, v = 0, w = 6.28318f * t;
        switch (k) {
            case S_CHUFF: lp += (nz() - lp) * .22f; lp2 += (lp - lp2) * .5f; v = lp2 * 2.6f * exp(-t * 17) * fminf(1, t * 200) + sinf(w * 72) * .3f * exp(-t * 25); break;
            case S_WHISTLE: v = .2f * (sinf(w * 660) + sinf(w * 832) + .8f * sinf(w * 990)) + nz() * .04f; break; // whole cycles in 0.5 s, so it loops
            case S_CLICK: v = sinf(w * 900) * exp(-t * 110) * .5f; break;
            case S_COIN: v = (sinf(w * 1318) * (t < .08f) + sinf(w * 1760) * (t >= .08f)) * exp(-t * 9) * .4f; break;
            case S_CLANK: v = (sinf(w * 523) + sinf(w * 1187) + sinf(w * 2210) + nz() * .8f) * .25f * exp(-t * 18); break;
            case S_BELL: v = (sinf(w * 1046) + .5f * sinf(w * 2093) + .3f * sinf(w * 3150)) * .3f * exp(-t * 4.5f); break;
            case S_COAL: lp += (nz() - lp) * .5f; v = lp * .7f * exp(-t * 9) * (.6f + .4f * sinf(w * 31)); break;
            case S_BAD: v = (sinf(w * 196) + .5f * sinf(w * 208)) * .35f * exp(-t * 5); break;
        }
        out[i] = (s16)(fmaxf(-1, fminf(1, v)) * 30000);
    }
    return n;
}
