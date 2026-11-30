// Music and sound effect synthesis.
//
// Pure C with no raylib dependency, so the same code feeds raylib's audio on
// desktop and the PSP mixer. All math is single precision, matching the
// original game sample for sample (values that only depend on time since a
// note started are tabulated, which gives identical results much faster).
#include "synth.h"

#include <math.h>
#include <stdlib.h>

#include "util.h"

#define RATE SYNTH_RATE

static float midi_freq(int n)
{
    return 440.0f * powf(2.0f, (float)(n - 69) / 12.0f);
}

// 8 bars of 16th notes. >0 = new note (MIDI), 0 = hold, -1 = silence.
static const int LEAD[128] = {
    // Am
    76, 0, -1, 76, 74, 0, 72, 0, 69, 0, 72, 0, 76, 0, 81, 0,
    // F
    79, 0, 77, 0, 76, 0, 72, 0, 77, 0, 0, 0, 76, 0, 72, 0,
    // G
    74, 0, -1, 74, 72, 0, 71, 0, 67, 0, 71, 0, 74, 0, 79, 0,
    // E
    76, 0, 0, 0, 80, 0, 0, 0, 76, 0, 74, 0, 71, 0, 68, 0,
    // Am arpeggio
    69, 72, 76, 81, 76, 72, 69, 72, 76, 81, 84, 81, 76, 72, 69, 72,
    // F arpeggio
    65, 69, 72, 77, 72, 69, 65, 69, 72, 77, 81, 77, 72, 69, 65, 69,
    // G arpeggio
    67, 71, 74, 79, 74, 71, 67, 71, 74, 79, 83, 79, 74, 71, 67, 71,
    // E turnaround
    76, 0, 80, 0, 83, 0, 80, 0, 88, 0, 0, 0, 0, 0, -1, 0,
};

static const int BASS_ROOTS[8] = { 45, 41, 43, 40, 45, 41, 43, 40 };

// Number of sample offsets k with k / RATE < limit: the length of an
// envelope that lasts `limit` seconds.
static int window_length(float limit)
{
    int k = 0;
    while ((float)k / RATE < limit) k++;
    return k;
}

static Pcm pcm_from(const float *samples, int count, float gain)
{
    Pcm pcm = { 0 };
    pcm.samples = malloc((size_t)count * sizeof(int16_t));
    if (pcm.samples == NULL) return pcm;
    pcm.count = count;
    for (int i = 0; i < count; i++) pcm.samples[i] = (int16_t)(clampf(samples[i] * gain, -1, 1) * 32000);
    return pcm;
}

void pcm_free(Pcm *pcm)
{
    free(pcm->samples);
    pcm->samples = NULL;
    pcm->count = 0;
}

Pcm synth_music(void)
{
    const float bpm = 156.0f;
    const int sps = (int)((float)RATE * 60.0f / bpm / 4.0f); // samples per 16th step
    const int steps = (int)(sizeof(LEAD) / sizeof(LEAD[0]));
    const int total = sps * steps;

    Pcm pcm = { 0 };
    float *out = calloc((size_t)total, sizeof(float));
    float *lead_buf = calloc((size_t)total, sizeof(float));
    if (out == NULL || lead_buf == NULL) {
        free(out);
        free(lead_buf);
        return pcm;
    }

    Rng rng = { 12345 };
    const int FAR = -10000000;
    int lead_note = 0, lead_start = 0;
    int bass_note = 0, bass_start = 0;
    int kick_start = FAR, snare_start = FAR, hat_start = FAR;
    float hat_amp = 0;
    float lead_phase = 0, bass_phase = 0, kick_phase = 0;
    float prev_noise = 0;
    const float step_sec = (float)sps / RATE;

    // Every envelope below depends only on dt, the time since its note or
    // drum hit started, and dt starts over with each hit. Tabulating the
    // envelopes by sample offset computes each value once instead of once per
    // sample - the same results, about three times faster on the PSP. The
    // window tests (k < *_len) are exactly the original dt < limit tests.
    int lead_len = 0; // longest lead note, in samples
    {
        int note = 0, start = 0;
        for (int step = 0; step < steps; step++) {
            const int v = LEAD[step];
            if (v > 0) {
                note = v;
                start = step * sps;
            } else if (v < 0) {
                note = 0;
            }
            if (note > 0 && (step + 1) * sps - start > lead_len) lead_len = (step + 1) * sps - start;
        }
    }
    const float bass_limit = step_sec * 1.8f;
    const int bass_len = window_length(bass_limit);
    const int kick_len = window_length(0.3f);
    const int snare_len = window_length(0.25f);
    const int hat_len = window_length(0.05f);
    float *tables = malloc(sizeof(float) * (size_t)(2 * lead_len + bass_len + 2 * kick_len + 2 * snare_len + hat_len));
    if (tables == NULL) {
        free(out);
        free(lead_buf);
        return pcm;
    }
    float *lead_fm = tables, *lead_env = lead_fm + lead_len;
    float *bass_env = lead_env + lead_len;
    float *kick_f = bass_env + bass_len, *kick_env = kick_f + kick_len;
    float *snare_env = kick_env + kick_len, *snare_tone = snare_env + snare_len;
    float *hat_env = snare_tone + snare_len;
    for (int k = 0; k < lead_len; k++) {
        const float dt = (float)k / RATE;
        lead_fm[k] = 1 + 0.006f * sinf(dt * 35) * minf(dt * 4, 1);
        lead_env[k] = 0.35f + 0.65f * expf(-dt * 7);
    }
    for (int k = 0; k < bass_len; k++) bass_env[k] = 0.6f + 0.4f * expf(-((float)k / RATE) * 10);
    for (int k = 0; k < kick_len; k++) {
        const float dt = (float)k / RATE;
        kick_f[k] = 45 + 140 * expf(-dt * 30);
        kick_env[k] = expf(-dt * 9);
    }
    for (int k = 0; k < snare_len; k++) {
        const float dt = (float)k / RATE;
        snare_env[k] = expf(-dt * 16);
        snare_tone[k] = sinf(TAU * 185 * dt) * 0.14f * expf(-dt * 30);
    }
    for (int k = 0; k < hat_len; k++) hat_env[k] = expf(-((float)k / RATE) * 70);

    for (int step = 0; step < steps; step++) {
        const int bar = step / 16;
        const int sb = step % 16;
        const int s0 = step * sps;

        const int v = LEAD[step];
        if (v > 0) {
            lead_note = v;
            lead_start = s0;
        } else if (v < 0) {
            lead_note = 0;
        }
        if (sb % 2 == 0) {
            bass_note = BASS_ROOTS[bar] + ((sb / 2) % 2 == 1 ? 12 : 0);
            bass_start = s0;
        }
        if (sb == 0 || sb == 6 || sb == 8 || (sb == 11 && bar % 2 == 1)) kick_start = s0;
        if (sb == 4 || sb == 12 || (bar == 7 && sb >= 13)) snare_start = s0;
        hat_start = s0;
        hat_amp = sb % 4 == 2 ? 0.09f : 0.035f;

        // midi_freq() only depends on the note, so evaluating it once per step
        // gives exactly the per-sample values while saving a powf per sample.
        const float lead_freq = lead_note > 0 ? midi_freq(lead_note) : 0.0f;
        const float bass_inc = midi_freq(bass_note) / RATE;

        for (int i = s0; i < s0 + sps; i++) {
            float x = 0;

            // Lead: 25% pulse wave with a little delayed vibrato.
            if (lead_note > 0) {
                const int k = i - lead_start;
                const float f = lead_freq * lead_fm[k];
                lead_phase += f / RATE;
                if (lead_phase >= 1) lead_phase -= 1;
                const float sq = lead_phase < 0.25f ? 1.0f : -1.0f;
                lead_buf[i] = sq * lead_env[k] * 0.12f;
            }

            // Bass: triangle wave, octave-bouncing eighth notes.
            {
                const int k = i - bass_start;
                if (k < bass_len) {
                    bass_phase += bass_inc;
                    if (bass_phase >= 1) bass_phase -= 1;
                    const float tri = 4 * fabsf(bass_phase - 0.5f) - 1;
                    x += tri * 0.22f * bass_env[k];
                }
            }

            // Kick: pitch-swept sine.
            {
                const int k = i - kick_start;
                if (k < kick_len) {
                    kick_phase += kick_f[k] / RATE;
                    x += sinf(TAU * kick_phase) * 0.5f * kick_env[k];
                }
            }

            const float noise = rng_next(&rng);
            // Snare: noise + tone.
            {
                const int k = i - snare_start;
                if (k < snare_len) x += noise * 0.2f * snare_env[k] + snare_tone[k];
            }
            // Hi-hat: high-passed noise.
            {
                const int k = i - hat_start;
                if (k < hat_len) x += (noise - prev_noise) * hat_amp * hat_env[k];
            }
            prev_noise = noise;
            out[i] = x;
        }
    }
    free(tables);

    // Lead with a 3-step echo, wrapped so the loop is seamless.
    const int delay = sps * 3;
    for (int i = 0; i < total; i++) {
        out[i] += lead_buf[i] + lead_buf[(i - delay + total) % total] * 0.35f;
    }

    pcm = pcm_from(out, total, 0.9f);
    free(out);
    free(lead_buf);
    return pcm;
}

Pcm synth_sfx(SfxKind kind)
{
    float dur = 0;
    switch (kind) {
    case SFX_SHOOT:   dur = 0.07f; break;
    case SFX_HIT:     dur = 0.05f; break;
    case SFX_EXPLODE: dur = 0.45f; break;
    case SFX_BIG:     dur = 1.8f; break;
    case SFX_DEATH:   dur = 1.1f; break;
    case SFX_WARNING: dur = 1.4f; break;
    case SFX_PHASE:   dur = 0.9f; break;
    case SFX_WIN:     dur = 1.2f; break;
    default: break;
    }
    const int n = (int)(dur * RATE);

    Pcm pcm = { 0 };
    float *buf = calloc((size_t)(n > 0 ? n : 1), sizeof(float));
    if (buf == NULL) return pcm;

    Rng rng = { (uint32_t)kind * 7919u + 1u };
    float phase = 0, lp = 0;

    // Phase step of each note of the win jingle, worked out once per note.
    static const int WIN_NOTES[6] = { 72, 76, 79, 84, 88, 91 };
    float win_inc[6] = { 0 };
    if (kind == SFX_WIN) {
        for (int k = 0; k < 6; k++) win_inc[k] = midi_freq(WIN_NOTES[k]) / RATE;
    }

    for (int i = 0; i < n; i++) {
        const float t = (float)i / RATE;
        const float k = t / dur;
        const float noise = rng_next(&rng);
        float x = 0;
        switch (kind) {
        case SFX_SHOOT:
            phase += (1500 - 9000 * t) / RATE;
            x = (fmodf(phase, 1) < 0.5f ? 1.0f : -1.0f) * 0.25f * (1 - k);
            break;
        case SFX_HIT:
            // Integer division, so this adds 0 and the tone part stays a
            // constant offset. Kept from the original for an identical sound.
            phase += 420 / RATE;
            x = (noise * 0.25f + (4 * fabsf(fmodf(phase, 1) - 0.5f) - 1) * 0.2f) * (1 - k);
            break;
        case SFX_EXPLODE:
        case SFX_BIG: {
            const float decay = kind == SFX_BIG ? 2.0f : 6.0f;
            const float a = 0.5f * expf(-t * (kind == SFX_BIG ? 1.6f : 5.0f)) + 0.03f;
            lp += (noise - lp) * a;
            phase += (55 * expf(-t * 2)) / RATE;
            x = (lp * 0.9f + sinf(TAU * phase) * 0.5f) * expf(-t * decay);
            break;
        }
        case SFX_DEATH:
            phase += (700 * expf(-t * 2.5f)) / RATE;
            lp += (noise - lp) * 0.2f;
            x = (fmodf(phase, 1) < 0.5f ? 1.0f : -1.0f) * 0.25f * (1 - k) + lp * 0.5f * expf(-t * 4);
            break;
        case SFX_WARNING: {
            const float f = (int)(t / 0.175f) % 2 == 0 ? 440.0f : 330.0f;
            phase += f / RATE;
            const float env = minf(1, k * 10) * minf(1, (1 - k) * 6);
            x = (fmodf(phase, 1) < 0.5f ? 1.0f : -1.0f) * 0.22f * env;
            break;
        }
        case SFX_PHASE:
            phase += (200 + 1600 * k * k) / RATE;
            lp += (noise - lp) * 0.3f;
            x = ((4 * fabsf(fmodf(phase, 1) - 0.5f) - 1) * 0.35f + lp * 0.2f) * (1 - k);
            break;
        case SFX_WIN: {
            int idx = (int)(t / 0.1f);
            if (idx > 5) idx = 5;
            phase += win_inc[idx];
            const float local = idx < 5 ? t - (float)idx * 0.1f : t - 0.5f;
            x = (fmodf(phase, 1) < 0.25f ? 1.0f : -1.0f) * 0.22f * expf(-local * (idx < 5 ? 6.0f : 2.5f));
            break;
        }
        default:
            break;
        }
        buf[i] = x;
    }

    pcm = pcm_from(buf, n, 1.0f);
    free(buf);
    return pcm;
}
