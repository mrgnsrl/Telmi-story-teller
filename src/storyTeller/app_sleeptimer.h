#ifndef STORYTELLER_APP_SLEEPTIMER__
#define STORYTELLER_APP_SLEEPTIMER__

#include <stdbool.h>
#include <time.h>

#include "./app_parameters.h"
#include "./mp3_reader.h"

// Sleep timer: after `sleepTimerMinutes` of actual playback (pauses don't count),
// the volume fades out over SLEEPTIMER_FADE_SECONDS, then the console shuts down
// (the main loop exits: app_save() keeps the position, so the story resumes at next start).
// The night mode has a limit of its own (nightModeMinutes): counted from the start of its playlist, a button does
// not restart it, and it ends the same way.

#define SLEEPTIMER_FADE_SECONDS 20.0

static double app_sleeptimer_played = 0.0;
static double app_sleeptimer_lastTick = -1.0;
static bool app_sleeptimer_fading = false;
static bool app_sleeptimer_night = false;
static double app_sleeptimer_nightPlayed = 0.0;
static bool app_sleeptimer_nightOver = false; // the night mode limit put the console to sleep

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

// True when the night mode time limit ended the playback: the playlist is not resumed at next start.
bool sleeptimer_isNightOver(void) {
    return app_sleeptimer_nightOver;
}

// Night mode playlist started (true) or over (false).
void sleeptimer_setNightMode(bool on) {
    app_sleeptimer_night = on;
    app_sleeptimer_nightPlayed = 0.0;
}

// Seconds of playback left before the fade-out, or -1 when there is no limit (status bar): the sleep timer, or
// the night mode limit when it comes first.
int sleeptimer_secondsLeft(void) {
    double left = -1.0;
    int minutes = parameters_getSleepTimerMinutes();
    if (minutes > 0) {
        left = (double) minutes * 60.0 - app_sleeptimer_played;
    }
    int night = app_sleeptimer_night ? parameters_getNightModeMinutes() : 0;
    if (night > 0) {
        double nightLeft = (double) night * 60.0 - app_sleeptimer_nightPlayed;
        if (left < 0 || nightLeft < left) {
            left = nightLeft;
        }
    }
    if (minutes <= 0 && night <= 0) {
        return -1;
    }
    return left > 0 ? (int) left : 0;
}

// Call once per main loop iteration. Returns true when the fade-out is over.
bool sleeptimer_update(void) {
    double now = sleeptimer_now();
    double elapsed = app_sleeptimer_lastTick < 0 ? 0.0 : now - app_sleeptimer_lastTick;
    app_sleeptimer_lastTick = now;

    int minutes = parameters_getSleepTimerMinutes();
    int night = app_sleeptimer_night ? parameters_getNightModeMinutes() : 0;
    bool counting = (app_sleeptimer_fading || (audio_isPlaying() && !audio_isPaused())) && elapsed > 0.0 && elapsed < 5.0;
    if (counting && app_sleeptimer_night) {
        app_sleeptimer_nightPlayed += elapsed;
    }
    if (minutes <= 0 && night <= 0) {
        if (app_sleeptimer_fading) {
            app_sleeptimer_fading = false;
            audio_setFadeGain(1.0f);
        }
        app_sleeptimer_played = 0.0;
        return false;
    }

    if (counting) {
        app_sleeptimer_played += elapsed;
    }

    // how far past its limit each timer is (negative: not reached)
    double over = -1e9;
    if (minutes > 0) {
        over = app_sleeptimer_played - (double) minutes * 60.0;
    }
    if (night > 0 && app_sleeptimer_nightPlayed - (double) night * 60.0 > over) {
        over = app_sleeptimer_nightPlayed - (double) night * 60.0;
    }
    if (over < 0) {
        if (app_sleeptimer_fading) { // timer extended remotely during the fade
            app_sleeptimer_fading = false;
            audio_setFadeGain(1.0f);
        }
        return false;
    }

    app_sleeptimer_fading = true;
    double progress = over / SLEEPTIMER_FADE_SECONDS;
    if (progress >= 1.0) {
        audio_setFadeGain(0.0f);
        app_sleeptimer_nightOver = night > 0 && app_sleeptimer_nightPlayed >= (double) night * 60.0;
        return true;
    }
    audio_setFadeGain((float) (1.0 - progress));
    return false;
}

#endif // STORYTELLER_APP_SLEEPTIMER__
