// Plain C helpers shared by the game and the synthesizer (no raylib here).
#ifndef WS_UTIL_H
#define WS_UTIL_H

#include <stdint.h>

#define TAU 6.28318530717958647692f

static inline float minf(float a, float b) { return a < b ? a : b; }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float clampf(float x, float lo, float hi) { return minf(maxf(x, lo), hi); }

// Deterministic LCG. Used for audio noise and purely cosmetic effects only.
typedef struct {
    uint32_t s;
} Rng;

static inline float rng_next(Rng *r)
{
    r->s = r->s * 1664525u + 1013904223u;
    return (float)(r->s >> 8) / (float)(1 << 24) * 2.0f - 1.0f;
}

#endif
