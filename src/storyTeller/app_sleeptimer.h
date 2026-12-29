#ifndef STORYTELLER_APP_SLEEPTIMER__
#define STORYTELLER_APP_SLEEPTIMER__

#include <stdbool.h>
#include <time.h>

#include "./app_parameters.h"
#include "./mp3_reader.h"

// Listening limits: after so many minutes of actual playback (pauses don't count) the volume goes down over
// SLEEPTIMER_FADE_SECONDS, stays low for SLEEPTIMER_HOLD_SECONDS more (a button still restarts the count and the
// sound comes back), then the console shuts down (the main loop exits: app_save() keeps the position, so the
// story resumes at next start).
//  - sleepTimerMinutes: everywhere;
//  - nightModeMinutes: while the night mode plays its playlist (the playlist is then not resumed at next start);
//  - musicMinutes: in the music player.
// The first limit reached wins. Any button restarts the count: someone awake is using the console.

#define SLEEPTIMER_FADE_SECONDS 20.0
#define SLEEPTIMER_HOLD_SECONDS 20.0
#define SLEEPTIMER_LOW_GAIN 0.15f // volume kept while low (fraction of the normal volume)

static double app_sleeptimer_played = 0.0;
static double app_sleeptimer_lastTick = -1.0;
static bool app_sleeptimer_fading = false;
static bool app_sleeptimer_night = false;
static bool app_sleeptimer_music = false;
static bool app_sleeptimer_nightOver = false; // the console went to sleep during the night mode

static double sleeptimer_now(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double) ts.tv_sec + (double) ts.tv_nsec / 1e9;
}

// Restarts the countdown (a button was pressed).
void sleeptimer_reset(void) {
    app_sleeptimer_played = 0.0;
    if (app_sleeptimer_fading) {
        app_sleeptimer_fading = false;
        audio_setFadeGain(1.0f);
    }
}

// True when a limit ended the night mode: the playlist is not resumed at next start.
bool sleeptimer_isNightOver(void) {
    return app_sleeptimer_nightOver;
}

// Night mode playlist started (true) or over (false).
void sleeptimer_setNightMode(bool on) {
    if (on && !app_sleeptimer_night) {
        sleeptimer_reset(); // nightModeMinutes counts from the start of the playlist
    }
    app_sleeptimer_night = on;
}

// Music player open (true) or not.
void sleeptimer_setMusic(bool on) {
    app_sleeptimer_music = on;
}

// Minutes of the limit that applies now (the smallest one set), 0 when there is none.
static int sleeptimer_limitMinutes(void) {
    int limits[3] = {
        parameters_getSleepTimerMinutes(),
        app_sleeptimer_night ? parameters_getNightModeMinutes() : 0,
        app_sleeptimer_music ? parameters_getMusicMinutes() : 0
    };
    int limit = 0;
    for (int i = 0; i < 3; i++) {
        if (limits[i] > 0 && (limit == 0 || limits[i] < limit)) {
            limit = limits[i];
        }
    }
    return limit;
}

// Seconds of playback left before the fade-out, or -1 when there is no limit (status bar).
int sleeptimer_secondsLeft(void) {
    int minutes = sleeptimer_limitMinutes();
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

    int minutes = sleeptimer_limitMinutes();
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

    double over = app_sleeptimer_played - (double) minutes * 60.0;
    if (over < 0) {
        if (app_sleeptimer_fading) { // limit extended remotely during the fade
            app_sleeptimer_fading = false;
            audio_setFadeGain(1.0f);
        }
        return false;
    }

    app_sleeptimer_fading = true;
    if (over >= SLEEPTIMER_FADE_SECONDS + SLEEPTIMER_HOLD_SECONDS) {
        audio_setFadeGain(0.0f);
        app_sleeptimer_nightOver = app_sleeptimer_night;
        return true;
    }
    if (over >= SLEEPTIMER_FADE_SECONDS) {
        audio_setFadeGain(SLEEPTIMER_LOW_GAIN); // low, then off
        return false;
    }
    double progress = over / SLEEPTIMER_FADE_SECONDS;
    audio_setFadeGain((float) (1.0 - (1.0 - SLEEPTIMER_LOW_GAIN) * progress));
    return false;
}

#endif // STORYTELLER_APP_SLEEPTIMER__
