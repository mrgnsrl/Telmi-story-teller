#ifndef STORYTELLER_APP_SLEEPTIMER__
#define STORYTELLER_APP_SLEEPTIMER__

#include <stdbool.h>
#include <time.h>

#include "./app_parameters.h"
#include "./mp3_reader.h"

// Sleep timer: after `sleepTimerMinutes` of actual playback (pauses don't count),
// the volume fades out over SLEEPTIMER_FADE_SECONDS, then the console shuts down
// (the main loop exits: app_save() keeps the position, so the story resumes at next start).

#define SLEEPTIMER_FADE_SECONDS 20.0

static double app_sleeptimer_played = 0.0;
static double app_sleeptimer_lastTick = -1.0;
static bool app_sleeptimer_fading = false;

static double sleeptimer_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double) ts.tv_sec + (double) ts.tv_nsec / 1e9;
}

// Restarts the countdown (e.g. when the child presses a button).
void sleeptimer_reset(void) {
    app_sleeptimer_played = 0.0;
    if (app_sleeptimer_fading) {
        app_sleeptimer_fading = false;
        audio_setFadeGain(1.0f);
    }
}

// Seconds of playback left before the fade-out, or -1 when no sleep timer is set (status bar).
int sleeptimer_secondsLeft(void) {
    int minutes = parameters_getSleepTimerMinutes();
    if (minutes <= 0) {
        return -1;
    }
    double left = (double) minutes * 60.0 - app_sleeptimer_played;
    return left > 0 ? (int) left : 0;
}

// Call once per main loop iteration. Returns true when the fade-out is over.
bool sleeptimer_update(void) {
    double now = sleeptimer_now();
    double elapsed = app_sleeptimer_lastTick < 0 ? 0.0 : now - app_sleeptimer_lastTick;
    app_sleeptimer_lastTick = now;

    int minutes = parameters_getSleepTimerMinutes();
    if (minutes <= 0) {
        if (app_sleeptimer_fading) {
            app_sleeptimer_fading = false;
            audio_setFadeGain(1.0f);
        }
        app_sleeptimer_played = 0.0;
        return false;
    }

    if ((app_sleeptimer_fading || (audio_isPlaying() && !audio_isPaused())) && elapsed > 0.0 && elapsed < 5.0) {
        app_sleeptimer_played += elapsed;
    }

    double limit = (double) minutes * 60.0;
    if (app_sleeptimer_played < limit) {
        if (app_sleeptimer_fading) { // timer extended remotely during the fade
            app_sleeptimer_fading = false;
            audio_setFadeGain(1.0f);
        }
        return false;
    }

    app_sleeptimer_fading = true;
    double progress = (app_sleeptimer_played - limit) / SLEEPTIMER_FADE_SECONDS;
    if (progress >= 1.0) {
        audio_setFadeGain(0.0f);
        return true;
    }
    audio_setFadeGain((float) (1.0 - progress));
    return false;
}

#endif // STORYTELLER_APP_SLEEPTIMER__
