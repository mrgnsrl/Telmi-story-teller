#ifndef STORYTELLER_SPEAKER_DSP__
#define STORYTELLER_SPEAKER_DSP__

#include <math.h>
#include <stdint.h>
#include <stddef.h>

//
// Sound shaping for the small built-in speaker (parameter "speakerProfile").
// The Miyoo Mini speaker cannot reproduce bass: bass only makes the membrane hit its limits
// (saturation) and steals loudness. Voices are also harsh around 2.5-4 kHz.
// Chain, per sample (stereo summed to mono: there is a single speaker):
//   high-pass (remove what the speaker cannot play) -> presence cut (less "screechy")
//   -> high-shelf cut (less hiss) -> compressor + make-up (louder at a lower peak level)
//   -> peak limiter + soft clip (never hard clipping).
// Profiles: 0 = off, 1 = soft, 2 = strong (both for the tiny built-in speaker),
// 3 = big speaker, 4 = big speaker with more bass: a 40 mm speaker in a closed box (the case of the console).
// It plays down to ~150 Hz: only the deep bass it cannot move is removed, a low shelf gives back the warmth
// a small closed box loses, and the compressor keeps the boosted bass from pushing the membrane too far.
// All filters: RBJ Audio EQ Cookbook biquads.
//

#define SPEAKER_DSP_RATE 44100.0f

typedef struct {
    float b0, b1, b2, a1, a2;
    float z1, z2;
} SpeakerBiquad;

typedef struct {
    float hpFreq, hpQ;
    float lowFreq, lowGainDb; // low shelf (0 dB: none)
    float peakFreq, peakGainDb, peakQ;
    float shelfFreq, shelfGainDb;
    float thresholdDb, ratio, makeupDb;
    float ceiling;
} SpeakerProfile;

#define SPEAKER_PROFILES_COUNT 5

static const SpeakerProfile SPEAKER_PROFILES[SPEAKER_PROFILES_COUNT] = {
    {0},
    {200.0f, 0.707f, 0.0f, 0.0f, 3000.0f, -4.0f, 1.0f, 8000.0f, -3.0f, -20.0f, 2.5f, 4.0f, 0.71f},
    {320.0f, 0.707f, 0.0f, 0.0f, 2800.0f, -7.0f, 0.9f, 7000.0f, -5.0f, -24.0f, 4.0f, 6.0f, 0.63f},
    {140.0f, 0.707f, 400.0f, 4.0f, 3200.0f, -2.0f, 1.0f, 10000.0f, -1.0f, -18.0f, 2.0f, 3.0f, 0.85f},
    {150.0f, 0.8f, 450.0f, 6.0f, 3200.0f, -2.0f, 1.0f, 10000.0f, -1.0f, -22.0f, 3.0f, 4.0f, 0.80f},
};

static int speakerDsp_profile = 0;
static SpeakerBiquad speakerDsp_hp, speakerDsp_low, speakerDsp_peak, speakerDsp_shelf;
static float speakerDsp_env = 0.0f;
static float speakerDsp_limGain = 1.0f;
static float speakerDsp_attack = 0.0f, speakerDsp_release = 0.0f, speakerDsp_limRelease = 0.0f;

static void speakerDsp_setHighPass(SpeakerBiquad *f, float freq, float q) {
    float w0 = 2.0f * (float) M_PI * freq / SPEAKER_DSP_RATE, c = cosf(w0), alpha = sinf(w0) / (2.0f * q);
    float a0 = 1.0f + alpha;
    f->b0 = (1.0f + c) / 2.0f / a0;
    f->b1 = -(1.0f + c) / a0;
    f->b2 = (1.0f + c) / 2.0f / a0;
    f->a1 = -2.0f * c / a0;
    f->a2 = (1.0f - alpha) / a0;
}

static void speakerDsp_setPeak(SpeakerBiquad *f, float freq, float gainDb, float q) {
    float A = powf(10.0f, gainDb / 40.0f), w0 = 2.0f * (float) M_PI * freq / SPEAKER_DSP_RATE;
    float c = cosf(w0), alpha = sinf(w0) / (2.0f * q), a0 = 1.0f + alpha / A;
    f->b0 = (1.0f + alpha * A) / a0;
    f->b1 = -2.0f * c / a0;
    f->b2 = (1.0f - alpha * A) / a0;
    f->a1 = -2.0f * c / a0;
    f->a2 = (1.0f - alpha / A) / a0;
}

static void speakerDsp_setHighShelf(SpeakerBiquad *f, float freq, float gainDb) {
    float A = powf(10.0f, gainDb / 40.0f), w0 = 2.0f * (float) M_PI * freq / SPEAKER_DSP_RATE;
    float c = cosf(w0), alpha = sinf(w0) / 2.0f * sqrtf(2.0f), sA = 2.0f * sqrtf(A) * alpha; // shelf slope S = 1
    float a0 = (A + 1.0f) - (A - 1.0f) * c + sA;
    f->b0 = A * ((A + 1.0f) + (A - 1.0f) * c + sA) / a0;
    f->b1 = -2.0f * A * ((A - 1.0f) + (A + 1.0f) * c) / a0;
    f->b2 = A * ((A + 1.0f) + (A - 1.0f) * c - sA) / a0;
    f->a1 = 2.0f * ((A - 1.0f) - (A + 1.0f) * c) / a0;
    f->a2 = ((A + 1.0f) - (A - 1.0f) * c - sA) / a0;
}

static void speakerDsp_setLowShelf(SpeakerBiquad *f, float freq, float gainDb) {
    float A = powf(10.0f, gainDb / 40.0f), w0 = 2.0f * (float) M_PI * freq / SPEAKER_DSP_RATE;
    float c = cosf(w0), alpha = sinf(w0) / 2.0f * sqrtf(2.0f), sA = 2.0f * sqrtf(A) * alpha; // shelf slope S = 1
    float a0 = (A + 1.0f) + (A - 1.0f) * c + sA;
    f->b0 = A * ((A + 1.0f) - (A - 1.0f) * c + sA) / a0;
    f->b1 = 2.0f * A * ((A - 1.0f) - (A + 1.0f) * c) / a0;
    f->b2 = A * ((A + 1.0f) - (A - 1.0f) * c - sA) / a0;
    f->a1 = -2.0f * ((A - 1.0f) + (A + 1.0f) * c) / a0;
    f->a2 = ((A + 1.0f) + (A - 1.0f) * c - sA) / a0;
}

static inline float speakerDsp_biquad(SpeakerBiquad *f, float x) {
    float y = f->b0 * x + f->z1; // transposed direct form II
    f->z1 = f->b1 * x - f->a1 * y + f->z2;
    f->z2 = f->b2 * x - f->a2 * y;
    return y;
}

// Not thread safe: call with the audio callback locked.
static void speakerDsp_setProfile(int profile) {
    if (profile < 0 || profile >= SPEAKER_PROFILES_COUNT) {
        profile = 0;
    }
    if (profile == speakerDsp_profile) {
        return;
    }
    speakerDsp_profile = profile;
    if (profile == 0) {
        return;
    }
    const SpeakerProfile *p = &SPEAKER_PROFILES[profile];
    speakerDsp_setHighPass(&speakerDsp_hp, p->hpFreq, p->hpQ);
    speakerDsp_setLowShelf(&speakerDsp_low, p->lowFreq > 0.0f ? p->lowFreq : 200.0f, p->lowGainDb);
    speakerDsp_setPeak(&speakerDsp_peak, p->peakFreq, p->peakGainDb, p->peakQ);
    speakerDsp_setHighShelf(&speakerDsp_shelf, p->shelfFreq, p->shelfGainDb);
    speakerDsp_hp.z1 = speakerDsp_hp.z2 = 0.0f;
    speakerDsp_low.z1 = speakerDsp_low.z2 = 0.0f;
    speakerDsp_peak.z1 = speakerDsp_peak.z2 = 0.0f;
    speakerDsp_shelf.z1 = speakerDsp_shelf.z2 = 0.0f;
    speakerDsp_env = 0.0f;
    speakerDsp_limGain = 1.0f;
    speakerDsp_attack = 1.0f - expf(-1.0f / (0.005f * SPEAKER_DSP_RATE));     // 5 ms
    speakerDsp_release = 1.0f - expf(-1.0f / (0.150f * SPEAKER_DSP_RATE));    // 150 ms
    speakerDsp_limRelease = 1.0f - expf(-1.0f / (0.080f * SPEAKER_DSP_RATE)); // 80 ms
}

// Processes interleaved stereo int16 samples in place.
static void speakerDsp_process(int16_t *samples, size_t frames) {
    if (speakerDsp_profile == 0) {
        return;
    }
    const SpeakerProfile *p = &SPEAKER_PROFILES[speakerDsp_profile];
    const float makeup = powf(10.0f, p->makeupDb / 20.0f);
    const float slope = 1.0f - 1.0f / p->ratio;

    for (size_t i = 0; i < frames; i++) {
        float x = ((float) samples[2 * i] + (float) samples[2 * i + 1]) * (0.5f / 32768.0f);
        x = speakerDsp_biquad(&speakerDsp_hp, x);
        if (p->lowGainDb != 0.0f) {
            x = speakerDsp_biquad(&speakerDsp_low, x);
        }
        x = speakerDsp_biquad(&speakerDsp_peak, x);
        x = speakerDsp_biquad(&speakerDsp_shelf, x);

        // compressor (peak envelope, gain computed in dB)
        float level = fabsf(x);
        speakerDsp_env += (level > speakerDsp_env ? speakerDsp_attack : speakerDsp_release) * (level - speakerDsp_env);
        float gain = makeup;
        if (speakerDsp_env > 1e-6f) {
            float levelDb = 20.0f * log10f(speakerDsp_env);
            if (levelDb > p->thresholdDb) {
                gain *= powf(10.0f, -(levelDb - p->thresholdDb) * slope / 20.0f);
            }
        }
        float y = x * gain;

        // peak limiter: instant attack, smooth release
        float peak = fabsf(y) * speakerDsp_limGain;
        if (peak > p->ceiling) {
            speakerDsp_limGain = p->ceiling / fabsf(y);
        } else {
            speakerDsp_limGain += speakerDsp_limRelease * (1.0f - speakerDsp_limGain);
        }
        y *= speakerDsp_limGain;

        // soft clip, safety net
        y = p->ceiling * tanhf(y / p->ceiling);

        int32_t s = (int32_t) lrintf(y * 32767.0f);
        if (s > 32767) {
            s = 32767;
        } else if (s < -32768) {
            s = -32768;
        }
        samples[2 * i] = (int16_t) s;
        samples[2 * i + 1] = (int16_t) s;
    }
}

#endif // STORYTELLER_SPEAKER_DSP__
