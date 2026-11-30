// Sound playback. Implemented by audio_raylib.c (desktop) and audio_psp.c.
#ifndef WS_AUDIO_H
#define WS_AUDIO_H

#include "synth.h"

void audio_init(void);     // opens the device, synthesizes all audio, starts the music loop
void audio_update(void);   // call once per frame
void audio_shutdown(void);

// Starts a sound from the beginning (restarting it if it is still playing).
// Explosions rotate through four voices so several can overlap.
void audio_play(SfxKind kind);

void audio_set_music_volume(float volume);
void audio_restart_music(void);

#endif
