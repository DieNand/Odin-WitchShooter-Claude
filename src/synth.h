// Music and sound effects, synthesized at startup (no asset files).
#ifndef WS_SYNTH_H
#define WS_SYNTH_H

#include <stdint.h>

#define SYNTH_RATE 44100

typedef enum {
    SFX_SHOOT,
    SFX_HIT,
    SFX_EXPLODE,
    SFX_BIG,
    SFX_DEATH,
    SFX_WARNING,
    SFX_PHASE,
    SFX_WIN,
    SFX_COUNT,
} SfxKind;

// Mono 16-bit PCM at SYNTH_RATE Hz. samples is NULL if allocation failed.
typedef struct {
    int16_t *samples;
    int count;
} Pcm;

Pcm synth_music(void); // the 8-bar music loop (about 12.3 s), seamless when looped
Pcm synth_sfx(SfxKind kind);
void pcm_free(Pcm *pcm);

#endif
