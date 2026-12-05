#ifndef STORYTELLER_NIGHT_LIGHT__
#define STORYTELLER_NIGHT_LIGHT__

#include <stdio.h>

#include "system/settings.h"
#include "system/display.h"

#include "./app_autosleep.h"
#include "./app_brightness.h"
#include "./app_parameters.h"
#include "./sdl_helper.h"
#include "./time_helper.h"

//
// Menu "Veilleuse": a dim amber moon and a soft sound (rain, waves, soft noise or silence) synthesized by the
// audio callback, stopped after the "nightLightMinutes" parameter; then the console goes to sleep.
//   left / right: sound   up / down: 10 more / fewer minutes   OK or START: sound on / off   home: back
//

#define NIGHT_LIGHT_SOUND_PATH "/mnt/SDCARD/Saves/.nightLightSound"
#define NIGHT_LIGHT_BRIGHTNESS 1

static const char *nightLightSoundNames[AMBIENT_COUNT] = {"Silence", "Pluie", "Vagues", "Bruit doux"};
static int nightLightSound = AMBIENT_RAIN;
static bool nightLightRunning = false;
static bool nightLightMuted = false;
static long int nightLightEndTime = 0;
static long int nightLightDrawnMinute = -1;
static int nightLightBrightnessBefore = -1;

static void nightlight_saveSound(void) {
    FILE *fp = fopen(NIGHT_LIGHT_SOUND_PATH, "w");
    if (fp != NULL) {
        fprintf(fp, "%d\n", nightLightSound);
        fclose(fp);
    }
}

static void nightlight_loadSound(void) {
    FILE *fp = fopen(NIGHT_LIGHT_SOUND_PATH, "r");
    if (fp != NULL) {
        int sound = AMBIENT_RAIN;
        if (fscanf(fp, "%d", &sound) == 1 && sound >= 0 && sound < AMBIENT_COUNT) {
            nightLightSound = sound;
        }
        fclose(fp);
    }
}

static void nightlight_draw(void) {
    long int left = nightLightEndTime - get_time();
    int minutes = left > 0 ? (int) ((left + 59) / 60) : 0;
    nightLightDrawnMinute = minutes;
    SDL_Color amber = {201, 138, 0}, dim = {125, 106, 156};
    video_screenBlack();
    video_screenAddImage(SYSTEM_RESOURCES, "storytellerMoon.png", 220, 80, 200);
    char line[64];
    snprintf(line, sizeof(line), "%s%s", nightLightSoundNames[nightLightSound], nightLightMuted ? " (coupé)" : "");
    video_screenWriteFont(line, fontBold20, amber, 320, 320, SDL_ALIGN_CENTER);
    snprintf(line, sizeof(line), "encore %d min", minutes);
    video_screenWriteFont(line, fontRegular18, dim, 320, 352, SDL_ALIGN_CENTER);
    video_screenWriteFont("< >  son      haut / bas  durée", fontRegular16, dim, 320, 440, SDL_ALIGN_CENTER);
    video_applyToVideo();
}

static void nightlight_applySound(void) {
    audio_setAmbient(nightLightMuted ? AMBIENT_NONE : nightLightSound);
}

void nightlight_init(void) {
    audio_free_music();
    nightlight_loadSound();
    nightLightMuted = false;
    nightLightRunning = true;
    nightLightEndTime = get_time() + (long int) parameters_getNightLightMinutes() * 60;
    nightLightBrightnessBefore = app_brightness_getCurrent();
    settings_setBrightness(NIGHT_LIGHT_BRIGHTNESS, true, false);
    autosleep_lock();
    display_setScreen(true);
    nightlight_applySound();
    nightlight_draw();
}

static void nightlight_stop(void) {
    nightLightRunning = false;
    audio_setAmbient(AMBIENT_NONE);
    if (nightLightBrightnessBefore >= 0) {
        settings_setBrightness(nightLightBrightnessBefore, true, false);
        nightLightBrightnessBefore = -1;
    }
}

void nightlight_update(void) {
    if (!nightLightRunning) {
        return;
    }
    long int now = get_time();
    if (now >= nightLightEndTime) {
        // time's up: sound off, screen off, the console goes to sleep shortly
        nightlight_stop();
        video_displayBlackScreen();
        display_setScreen(false);
        autosleep_unlock(5, 5);
        return;
    }
    long int left = nightLightEndTime - now;
    if ((left + 59) / 60 != nightLightDrawnMinute && display_enabled) {
        nightlight_draw();
    }
}

void nightlight_forceRefreshScreen(void) {
    if (nightLightRunning) {
        display_setScreen(true);
        nightlight_draw();
    } else {
        video_applyToVideo();
    }
}

static void nightlight_changeSound(int direction) {
    if (!nightLightRunning) {
        return;
    }
    nightLightSound = ((nightLightSound + direction) % AMBIENT_COUNT + AMBIENT_COUNT) % AMBIENT_COUNT;
    nightLightMuted = false;
    nightlight_saveSound();
    nightlight_applySound();
    nightlight_draw();
}

void nightlight_next(void) {
    nightlight_changeSound(1);
}

void nightlight_previous(void) {
    nightlight_changeSound(-1);
}

static void nightlight_changeTime(int minutes) {
    if (!nightLightRunning) {
        return;
    }
    nightLightEndTime += (long int) minutes * 60;
    long int min = get_time() + 5 * 60, max = get_time() + 12 * 3600;
    nightLightEndTime = nightLightEndTime < min ? min : (nightLightEndTime > max ? max : nightLightEndTime);
    nightlight_draw();
}

void nightlight_up(void) {
    nightlight_changeTime(10);
}

void nightlight_down(void) {
    nightlight_changeTime(-10);
}

void nightlight_ok(void) {
    if (!nightLightRunning) {
        nightlight_init(); // woken up after the end: start again
        return;
    }
    nightLightMuted = !nightLightMuted;
    nightlight_applySound();
    nightlight_draw();
}

bool nightlight_home(void) {
    nightlight_stop();
    autosleep_unlock(parameters_getScreenOnInactivityTime(), parameters_getScreenOffInactivityTime());
    return true;
}

#endif // STORYTELLER_NIGHT_LIGHT__
