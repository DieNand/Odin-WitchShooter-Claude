// PSP audio: a small software mixer on one hardware channel.
//
// raylib's PSP port has no audio module, so the synthesized PCM is mixed
// here and fed to the PSP audio hardware (44.1 kHz stereo) by a dedicated
// thread in blocks of 1024 frames (23 ms).
//
// The game thread never touches mixer state directly: it only bumps a
// per-voice trigger counter or writes a volume, each a single 32-bit store.
// The mixer thread picks those up at the start of every block. No locks.
#include <pspaudio.h>
#include <pspkernel.h>
#include <psputils.h>

#include <stdbool.h>
#include <stdlib.h>

#include "raylib.h"

#include "audio.h"

#define MIX_FRAMES 1024
#define EXPLODE_VOICES 4
#define VOICE_COUNT (SFX_COUNT + EXPLODE_VOICES - 1)

// raylib (desktop) plays a centred sound at 0.5*x*(3 - x*x) with x = 0.5 on
// each channel. Use the same gain so the mix has the same loudness.
#define CENTER_GAIN 0.6875f

typedef struct {
    const int16_t *data; // explosion voices share one buffer
    int length;
    float volume;
    volatile unsigned int trigger; // bumped by the game thread to (re)start the voice
    unsigned int seen;             // mixer thread only, from here on
    int pos;
    bool playing;
} Voice;

static Pcm music;
static Pcm sfx[SFX_COUNT];
static Voice voices[VOICE_COUNT];
static int explode_idx; // game thread only

static volatile float music_volume = 0.55f;
static volatile unsigned int music_rewind;
static unsigned int music_rewind_seen;
static int music_pos;

static volatile bool running;
static SceUID thread_id = -1;
static int channel = -1;
static int16_t out_buf[2][MIX_FRAMES * 2] __attribute__((aligned(64)));
static float mix_buf[MIX_FRAMES];

// Voice slot of explosion number i (0..EXPLODE_VOICES-1).
static int explode_voice(int i) { return i == 0 ? SFX_EXPLODE : SFX_COUNT + i - 1; }

static void mix_block(int16_t *out)
{
    // Music loops forever, like raylib's looping music stream.
    const unsigned int rewind = music_rewind;
    if (rewind != music_rewind_seen) {
        music_rewind_seen = rewind;
        music_pos = 0;
    }
    const float mv = music_volume;
    for (int i = 0; i < MIX_FRAMES; i++) {
        float s = 0;
        if (music.count > 0) {
            s = (float)music.samples[music_pos] * mv;
            if (++music_pos >= music.count) music_pos = 0;
        }
        mix_buf[i] = s;
    }

    for (int v = 0; v < VOICE_COUNT; v++) {
        Voice *vc = &voices[v];
        const unsigned int t = vc->trigger;
        if (t != vc->seen) {
            vc->seen = t;
            vc->pos = 0;
            vc->playing = vc->length > 0;
        }
        if (!vc->playing) continue;
        int n = vc->length - vc->pos;
        if (n > MIX_FRAMES) n = MIX_FRAMES;
        const int16_t *src = vc->data + vc->pos;
        for (int i = 0; i < n; i++) mix_buf[i] += (float)src[i] * vc->volume;
        vc->pos += n;
        if (vc->pos >= vc->length) vc->playing = false;
    }

    for (int i = 0; i < MIX_FRAMES; i++) {
        const float s = mix_buf[i] * CENTER_GAIN;
        int v = (int)(s >= 0 ? s + 0.5f : s - 0.5f);
        if (v > 32767) v = 32767;
        if (v < -32768) v = -32768;
        out[2 * i] = (int16_t)v;
        out[2 * i + 1] = (int16_t)v;
    }
}

static int audio_thread(SceSize args, void *argp)
{
    (void)args;
    (void)argp;
    int b = 0;
    while (running) {
        mix_block(out_buf[b]);
        // The audio hardware reads the buffer from RAM, not the CPU cache.
        sceKernelDcacheWritebackRange(out_buf[b], sizeof(out_buf[b]));
        // Blocks until the hardware has room for this buffer, so the next
        // one is mixed while this one plays.
        sceAudioOutputPannedBlocking(channel, PSP_AUDIO_VOLUME_MAX, PSP_AUDIO_VOLUME_MAX, out_buf[b]);
        b ^= 1;
    }
    return 0;
}

void audio_init(void)
{
    music = synth_music();
    for (int k = 0; k < SFX_COUNT; k++) sfx[k] = synth_sfx((SfxKind)k);
    if (music.count == 0) TraceLog(LOG_WARNING, "AUDIO: not enough memory for the music");

    // Same volumes as the desktop build; unlisted sounds play at full volume.
    static const float volumes[SFX_COUNT] = {
        [SFX_SHOOT] = 0.18f, [SFX_HIT] = 0.25f, [SFX_EXPLODE] = 0.5f, [SFX_BIG] = 1.0f,
        [SFX_DEATH] = 1.0f, [SFX_WARNING] = 1.0f, [SFX_PHASE] = 1.0f, [SFX_WIN] = 0.7f,
    };
    for (int k = 0; k < SFX_COUNT; k++) {
        voices[k].data = sfx[k].samples;
        voices[k].length = sfx[k].count;
        voices[k].volume = volumes[k];
    }
    for (int i = 1; i < EXPLODE_VOICES; i++) {
        Voice *v = &voices[explode_voice(i)];
        v->data = voices[SFX_EXPLODE].data;
        v->length = voices[SFX_EXPLODE].length;
        v->volume = voices[SFX_EXPLODE].volume;
    }

    channel = sceAudioChReserve(PSP_AUDIO_NEXT_CHANNEL, MIX_FRAMES, PSP_AUDIO_FORMAT_STEREO);
    if (channel < 0) {
        TraceLog(LOG_WARNING, "AUDIO: no free hardware channel (0x%08X), running without sound", channel);
        channel = -1;
        return;
    }
    running = true;
    // Higher priority (lower number) than the main thread, so the mixer is
    // never starved by a busy frame.
    thread_id = sceKernelCreateThread("ws_audio", audio_thread, 0x12, 0x10000, PSP_THREAD_ATTR_USER, NULL);
    if (thread_id < 0 || sceKernelStartThread(thread_id, 0, NULL) < 0) {
        TraceLog(LOG_WARNING, "AUDIO: could not start the mixer thread, running without sound");
        running = false;
        if (thread_id >= 0) sceKernelDeleteThread(thread_id);
        thread_id = -1;
        sceAudioChRelease(channel);
        channel = -1;
    }
}

void audio_update(void) {}

void audio_shutdown(void)
{
    if (thread_id >= 0) {
        running = false;
        sceKernelWaitThreadEnd(thread_id, NULL); // returns within one block
        sceKernelDeleteThread(thread_id);
        thread_id = -1;
    }
    if (channel >= 0) {
        sceAudioChRelease(channel);
        channel = -1;
    }
    pcm_free(&music);
    for (int k = 0; k < SFX_COUNT; k++) pcm_free(&sfx[k]);
}

void audio_play(SfxKind kind)
{
    int v = (int)kind;
    if (kind == SFX_EXPLODE) {
        v = explode_voice(explode_idx);
        explode_idx = (explode_idx + 1) % EXPLODE_VOICES;
    }
    voices[v].trigger++;
}

void audio_set_music_volume(float volume) { music_volume = volume; }

void audio_restart_music(void) { music_rewind++; }
