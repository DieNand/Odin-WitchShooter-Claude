// Desktop audio: raylib's audio device, music stream and sounds.
#include <stdlib.h>

#include "raylib.h"

#include "audio.h"

#define EXPLODE_VOICES 4

static Music music;
static unsigned char *music_bytes; // must stay alive while the music stream is used
static Sound sounds[SFX_COUNT];
static Sound explode_aliases[EXPLODE_VOICES - 1];
static int explode_idx;

static void put32(unsigned char *b, int off, uint32_t v)
{
    b[off] = (unsigned char)v;
    b[off + 1] = (unsigned char)(v >> 8);
    b[off + 2] = (unsigned char)(v >> 16);
    b[off + 3] = (unsigned char)(v >> 24);
}

static void put16(unsigned char *b, int off, uint16_t v)
{
    b[off] = (unsigned char)v;
    b[off + 1] = (unsigned char)(v >> 8);
}

// Wraps mono 16-bit PCM in a minimal WAV file so raylib can stream it.
static unsigned char *wav_from_pcm(const Pcm *pcm, int *size)
{
    const int data_bytes = pcm->count * 2;
    unsigned char *buf = malloc((size_t)(44 + data_bytes));
    if (buf == NULL) return NULL;
    const char *tags[4] = { "RIFF", "WAVE", "fmt ", "data" };
    const int tag_offsets[4] = { 0, 8, 12, 36 };
    for (int t = 0; t < 4; t++) {
        for (int c = 0; c < 4; c++) buf[tag_offsets[t] + c] = (unsigned char)tags[t][c];
    }
    put32(buf, 4, (uint32_t)(36 + data_bytes));
    put32(buf, 16, 16);
    put16(buf, 20, 1); // PCM
    put16(buf, 22, 1); // mono
    put32(buf, 24, SYNTH_RATE);
    put32(buf, 28, SYNTH_RATE * 2);
    put16(buf, 32, 2);
    put16(buf, 34, 16);
    put32(buf, 40, (uint32_t)data_bytes);
    for (int i = 0; i < pcm->count; i++) put16(buf, 44 + i * 2, (uint16_t)pcm->samples[i]);
    *size = 44 + data_bytes;
    return buf;
}

static Sound sound_from(SfxKind kind)
{
    Pcm pcm = synth_sfx(kind);
    Wave wave = {
        .frameCount = (unsigned int)pcm.count,
        .sampleRate = SYNTH_RATE,
        .sampleSize = 16,
        .channels = 1,
        .data = pcm.samples,
    };
    Sound sound = LoadSoundFromWave(wave); // copies the samples
    pcm_free(&pcm);
    return sound;
}

void audio_init(void)
{
    InitAudioDevice();

    Pcm pcm = synth_music();
    int size = 0;
    music_bytes = wav_from_pcm(&pcm, &size);
    pcm_free(&pcm);
    if (music_bytes != NULL) {
        music = LoadMusicStreamFromMemory(".wav", music_bytes, size);
        music.looping = true;
        SetMusicVolume(music, 0.55f);
        PlayMusicStream(music);
    }

    for (int k = 0; k < SFX_COUNT; k++) sounds[k] = sound_from((SfxKind)k);
    SetSoundVolume(sounds[SFX_SHOOT], 0.18f);
    SetSoundVolume(sounds[SFX_HIT], 0.25f);
    for (int i = 0; i < EXPLODE_VOICES - 1; i++) explode_aliases[i] = LoadSoundAlias(sounds[SFX_EXPLODE]);
    SetSoundVolume(sounds[SFX_EXPLODE], 0.5f);
    for (int i = 0; i < EXPLODE_VOICES - 1; i++) SetSoundVolume(explode_aliases[i], 0.5f);
    SetSoundVolume(sounds[SFX_WIN], 0.7f);
}

void audio_update(void)
{
    if (music_bytes != NULL) UpdateMusicStream(music);
}

void audio_shutdown(void)
{
    for (int i = 0; i < EXPLODE_VOICES - 1; i++) UnloadSoundAlias(explode_aliases[i]);
    for (int k = 0; k < SFX_COUNT; k++) UnloadSound(sounds[k]);
    if (music_bytes != NULL) {
        UnloadMusicStream(music);
        free(music_bytes);
        music_bytes = NULL;
    }
    CloseAudioDevice();
}

void audio_play(SfxKind kind)
{
    if (kind == SFX_EXPLODE) {
        PlaySound(explode_idx == 0 ? sounds[SFX_EXPLODE] : explode_aliases[explode_idx - 1]);
        explode_idx = (explode_idx + 1) % EXPLODE_VOICES;
        return;
    }
    PlaySound(sounds[kind]);
}

void audio_set_music_volume(float volume)
{
    if (music_bytes != NULL) SetMusicVolume(music, volume);
}

void audio_restart_music(void)
{
    if (music_bytes != NULL) SeekMusicStream(music, 0);
}
