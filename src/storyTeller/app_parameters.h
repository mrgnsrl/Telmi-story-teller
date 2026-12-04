#ifndef STORYTELLER_APP_PARAMETERS__
#define STORYTELLER_APP_PARAMETERS__

#include <sys/stat.h>
#include <time.h>

#include "utils/json.h"

static double app_parameters_audioVolumeStartup = 0.3;
static double app_parameters_audioVolumeMax = 0.6;
static double app_parameters_systemAudioVolumeMax = 25.0;
static double app_parameters_screenBrightnessStartup = 0.3;
static double app_parameters_screenBrightnessMax = 0.6;
static double app_parameters_systemScreenBrightnessMax = 10.0;
static int app_parameters_screenOnInactivityTime = 120;
static int app_parameters_screenOffInactivityTime = 300;
static int app_parameters_musicInactivityTime = 3600;
static int app_parameters_sleepTimerMinutes = 0; // 0 = disabled
static int app_parameters_speakerProfile = 1; // speaker sound shaping: 0 off, 1 soft, 2 strong
// Quiet hours: minutes since midnight, disabled when start == end. Volume capped to quietHoursVolumeMax.
static int app_parameters_quietHoursStart = 0;
static int app_parameters_quietHoursEnd = 0;
static double app_parameters_quietHoursVolumeMax = 0.3;
// Remote lock (parents): console unusable while true, or during the lock hours (minutes since midnight)
static bool app_parameters_remoteLock = false;
static int app_parameters_lockHoursStart = 0;
static int app_parameters_lockHoursEnd = 0;
static bool app_parameters_storyDisplayTiles = false;
static bool app_parameters_storyDisableNightMode = false;
static bool app_parameters_storyDisableTimeline = false;
static bool app_parameters_musicDisableRepeatModes = false;

#define APP_PARAMETERS_PATH "/mnt/SDCARD/Saves/.parameters"
#define APP_PARAMETERS_RELOAD_CHECK_INTERVAL 2

// Created by telmiRemote when Telmi Sync sets the clock: the console has no reliable clock otherwise.
#define APP_PARAMETERS_TIME_SYNCED_PATH "/tmp/.telmiTimeSynced"

static time_t app_parameters_mtime = 0;
static time_t app_parameters_lastCheck = 0;

int parameters_getAudioVolumeStartup() {
    return (int) (app_parameters_audioVolumeStartup * app_parameters_systemAudioVolumeMax + 0.5);
}

/**
 * True during the quiet hours, only when the clock was set by Telmi Sync since boot.
 * The minute of the day uses the system clock as wall time (Telmi Sync sends local time).
 */
// True when the current minute of the day is in [start, end[ (window may go over midnight).
static bool parameters_isInDailyWindow(int start, int end) {
    if (start == end) {
        return false;
    }
    struct stat st;
    if (stat(APP_PARAMETERS_TIME_SYNCED_PATH, &st) != 0) {
        return false;
    }
    time_t now = time(NULL);
    struct tm t;
    gmtime_r(&now, &t);
    int minute = t.tm_hour * 60 + t.tm_min;
    if (start < end) {
        return minute >= start && minute < end;
    }
    return minute >= start || minute < end;
}

// Console locked by the parents (remotely or by the lock hours).
bool parameters_isLocked(void) {
    return app_parameters_remoteLock || parameters_isInDailyWindow(app_parameters_lockHoursStart, app_parameters_lockHoursEnd);
}

bool parameters_isQuietTime(void) {
    if (app_parameters_quietHoursStart == app_parameters_quietHoursEnd) {
        return false;
    }
    struct stat st;
    if (stat(APP_PARAMETERS_TIME_SYNCED_PATH, &st) != 0) {
        return false;
    }
    time_t now = time(NULL);
    struct tm t;
    gmtime_r(&now, &t);
    int minute = t.tm_hour * 60 + t.tm_min;
    if (app_parameters_quietHoursStart < app_parameters_quietHoursEnd) {
        return minute >= app_parameters_quietHoursStart && minute < app_parameters_quietHoursEnd;
    }
    return minute >= app_parameters_quietHoursStart || minute < app_parameters_quietHoursEnd; // over midnight
}

int parameters_getAudioVolumeMax() {
    double max = app_parameters_audioVolumeMax;
    if (app_parameters_quietHoursVolumeMax < max && parameters_isQuietTime()) {
        max = app_parameters_quietHoursVolumeMax;
    }
    return (int) (max * app_parameters_systemAudioVolumeMax + 0.5);
}

int parameters_getSystemAudioVolumeMax(void) {
    return app_parameters_systemAudioVolumeMax;
}

int parameters_getAudioVolumeValidation(int audioVolume) {
    return audioVolume > parameters_getAudioVolumeMax() ? parameters_getAudioVolumeMax() : audioVolume;
}

int parameters_getScreenBrightnessStartup() {
    return (int) (app_parameters_screenBrightnessStartup * app_parameters_systemScreenBrightnessMax + 0.5);
}

int parameters_getScreenBrightnessMax() {
    return (int) (app_parameters_screenBrightnessMax * app_parameters_systemScreenBrightnessMax + 0.5);
}

int parameters_getSystemScreenBrightnessMax(void) {
    return app_parameters_systemScreenBrightnessMax;
}

int parameters_getScreenBrightnessValidation(int brightness) {
    return brightness > parameters_getScreenBrightnessMax() ? parameters_getScreenBrightnessMax() : brightness;
}

int parameters_getScreenOnInactivityTime() {
    return app_parameters_screenOnInactivityTime;
}

int parameters_getScreenOffInactivityTime() {
    return app_parameters_screenOffInactivityTime;
}

int parameters_getMusicInactivityTime() {
    return app_parameters_musicInactivityTime;
}

int parameters_getSpeakerProfile() {
    return app_parameters_speakerProfile;
}

int parameters_getSleepTimerMinutes() {
    return app_parameters_sleepTimerMinutes;
}

bool parameters_getStoryDisplayNine() {
    return app_parameters_storyDisplayTiles;
}

bool parameters_getStoryDisableNightMode() {
    return app_parameters_storyDisableNightMode;
}

bool parameters_getStoryDisableTimeline() {
    return app_parameters_storyDisableTimeline;
}

bool parameters_getMusicDisableRepeatModes() {
    return app_parameters_musicDisableRepeatModes;
}

void parameters_init(void) {
    struct stat st;
    if (stat(APP_PARAMETERS_PATH, &st) == 0) {
        app_parameters_mtime = st.st_mtime;
    }
    cJSON *parameters = json_load(APP_PARAMETERS_PATH);
    if (parameters != NULL) {
        json_getDouble(parameters, "audioVolumeStartup", &app_parameters_audioVolumeStartup);
        json_getDouble(parameters, "audioVolumeMax", &app_parameters_audioVolumeMax);
        json_getDouble(parameters, "screenBrightnessStartup", &app_parameters_screenBrightnessStartup);
        json_getDouble(parameters, "screenBrightnessMax", &app_parameters_screenBrightnessMax);
        json_getInt(parameters, "screenOnInactivityTime", &app_parameters_screenOnInactivityTime);
        json_getInt(parameters, "screenOffInactivityTime", &app_parameters_screenOffInactivityTime);
        json_getInt(parameters, "musicInactivityTime", &app_parameters_musicInactivityTime);
        json_getInt(parameters, "sleepTimerMinutes", &app_parameters_sleepTimerMinutes);
        json_getInt(parameters, "speakerProfile", &app_parameters_speakerProfile);
        if (app_parameters_speakerProfile < 0 || app_parameters_speakerProfile > 2) {
            app_parameters_speakerProfile = 1;
        }
        json_getInt(parameters, "quietHoursStart", &app_parameters_quietHoursStart);
        json_getInt(parameters, "quietHoursEnd", &app_parameters_quietHoursEnd);
        json_getDouble(parameters, "quietHoursVolumeMax", &app_parameters_quietHoursVolumeMax);
        // absent keys mean "not locked" (a reload must be able to remove the lock)
        app_parameters_remoteLock = false;
        app_parameters_lockHoursStart = app_parameters_lockHoursEnd = 0;
        if (!cJSON_IsNull(cJSON_GetObjectItem(parameters, "remoteLock"))) {
            json_getBool(parameters, "remoteLock", &app_parameters_remoteLock);
        }
        json_getInt(parameters, "lockHoursStart", &app_parameters_lockHoursStart);
        json_getInt(parameters, "lockHoursEnd", &app_parameters_lockHoursEnd);
        if (app_parameters_lockHoursStart < 0 || app_parameters_lockHoursStart > 1439 ||
            app_parameters_lockHoursEnd < 0 || app_parameters_lockHoursEnd > 1439) {
            app_parameters_lockHoursStart = app_parameters_lockHoursEnd = 0;
        }
        if (app_parameters_quietHoursStart < 0 || app_parameters_quietHoursStart > 1439 ||
            app_parameters_quietHoursEnd < 0 || app_parameters_quietHoursEnd > 1439) {
            app_parameters_quietHoursStart = app_parameters_quietHoursEnd = 0;
        }
        if (app_parameters_sleepTimerMinutes < 0) {
            app_parameters_sleepTimerMinutes = 0;
        }
        if (!cJSON_IsNull(cJSON_GetObjectItem(parameters, "storyDisplayTiles"))) {
            json_getBool(parameters, "storyDisplayTiles", &app_parameters_storyDisplayTiles);
        }
        if (!cJSON_IsNull(cJSON_GetObjectItem(parameters, "storyDisableNightMode"))) {
            json_getBool(parameters, "storyDisableNightMode", &app_parameters_storyDisableNightMode);
        }
        if (!cJSON_IsNull(cJSON_GetObjectItem(parameters, "storyDisableTimeline"))) {
            json_getBool(parameters, "storyDisableTimeline", &app_parameters_storyDisableTimeline);
        }
        if (!cJSON_IsNull(cJSON_GetObjectItem(parameters, "musicDisableRepeatModes"))) {
            json_getBool(parameters, "musicDisableRepeatModes", &app_parameters_musicDisableRepeatModes);
        }
        cJSON_Delete(parameters);
    }
}

/**
 * Re-reads the parameters file when it changed on disk (e.g. written by telmiRemote over Wi-Fi).
 * Cheap: one stat() every APP_PARAMETERS_RELOAD_CHECK_INTERVAL seconds.
 * @return true if the parameters were reloaded.
 */
bool parameters_reloadIfChanged(void) {
    time_t now = time(NULL);
    if (now - app_parameters_lastCheck < APP_PARAMETERS_RELOAD_CHECK_INTERVAL && now >= app_parameters_lastCheck) {
        return false;
    }
    app_parameters_lastCheck = now;

    struct stat st;
    if (stat(APP_PARAMETERS_PATH, &st) != 0 || st.st_mtime == app_parameters_mtime) {
        return false;
    }
    parameters_init();
    return true;
}

#endif // STORYTELLER_APP_PARAMETERS__