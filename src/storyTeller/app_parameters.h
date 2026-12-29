#ifndef STORYTELLER_APP_PARAMETERS__
#define STORYTELLER_APP_PARAMETERS__

#include <stdio.h>
#include <string.h>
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
static int app_parameters_speakerProfile = 1; // speaker sound shaping: 0 off, 1 soft, 2 strong, 3 big speaker, 4 big + bass
// Remote lock (parents): console unusable while true
static bool app_parameters_remoteLock = false;
// Wi-Fi: 0 always, 1 while charging, 3 a few minutes after power-on then on demand (default).
// No mode by the hour: the console only knows the time when Telmi Sync gave it over Wi-Fi (2, the former
// "during some hours", is read as 3).
static int app_parameters_wifiMode = 3;
// Night mode (playlist played with the screen off): at most this many episodes (1 to 16), and stopped after this
// many minutes of listening (0 = no time limit; the console then fades out and goes to sleep)
#define NIGHT_MODE_EPISODES_MAX 16
static int app_parameters_nightModeEpisodes = NIGHT_MODE_EPISODES_MAX;
static int app_parameters_nightModeMinutes = 0;
// Night light: sounds and dim light, stopped after this many minutes
static int app_parameters_nightLightMinutes = 30;
// code asked before the settings page of the START + SELECT menu, 4 digits; -1 = no code
static int app_parameters_settingsCode = 6927;
static bool app_parameters_storyDisplayTiles = false;
static bool app_parameters_storyDisableNightMode = false;
static bool app_parameters_storyDisableTimeline = false;
static bool app_parameters_musicDisableRepeatModes = false;

#define APP_PARAMETERS_PATH "/mnt/SDCARD/Saves/.parameters"
#define APP_PARAMETERS_RELOAD_CHECK_INTERVAL 2

static time_t app_parameters_mtime = 0;
static time_t app_parameters_lastCheck = 0;

int parameters_getAudioVolumeStartup() {
    return (int) (app_parameters_audioVolumeStartup * app_parameters_systemAudioVolumeMax + 0.5);
}

// Console locked by the parents (remotely).
bool parameters_isLocked(void) {
    return app_parameters_remoteLock;
}

bool parameters_isRemoteLocked(void) {
    return app_parameters_remoteLock;
}

// Wi-Fi wanted now (see wifiMode), charging told by the caller.
bool parameters_isWifiWanted(bool charging) {
    switch (app_parameters_wifiMode) {
        case 1:
            return charging;
        case 3:
            return false; // power-on window and on demand: handled by app_care.h
        default:
            return true;
    }
}

int parameters_getWifiMode(void) {
    return app_parameters_wifiMode;
}

int parameters_getSettingsCode(void) {
    return app_parameters_settingsCode;
}

int parameters_getNightLightMinutes(void) {
    return app_parameters_nightLightMinutes;
}

int parameters_getAudioVolumeMax() {
    return (int) (app_parameters_audioVolumeMax * app_parameters_systemAudioVolumeMax + 0.5);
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

// Episodes a night mode playlist holds (1 to 16).
int parameters_getNightModeEpisodes(void) {
    return app_parameters_nightModeEpisodes;
}

// Minutes of listening before the night mode stops (0 = no limit).
int parameters_getNightModeMinutes(void) {
    return app_parameters_nightModeMinutes;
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
        if (app_parameters_speakerProfile < 0 || app_parameters_speakerProfile > 4) {
            app_parameters_speakerProfile = 1;
        }
        // absent keys mean "not locked" (a reload must be able to remove the lock)
        app_parameters_remoteLock = false;
        if (!cJSON_IsNull(cJSON_GetObjectItem(parameters, "remoteLock"))) {
            json_getBool(parameters, "remoteLock", &app_parameters_remoteLock);
        }
        app_parameters_wifiMode = 3;
        json_getInt(parameters, "wifiMode", &app_parameters_wifiMode);
        if (app_parameters_wifiMode < 0 || app_parameters_wifiMode > 3 || app_parameters_wifiMode == 2) {
            app_parameters_wifiMode = 3; // 2: the former Wi-Fi hours
        }
        app_parameters_nightModeEpisodes = NIGHT_MODE_EPISODES_MAX;
        json_getInt(parameters, "nightModeEpisodes", &app_parameters_nightModeEpisodes);
        if (app_parameters_nightModeEpisodes < 1 || app_parameters_nightModeEpisodes > NIGHT_MODE_EPISODES_MAX) {
            app_parameters_nightModeEpisodes = NIGHT_MODE_EPISODES_MAX;
        }
        app_parameters_nightModeMinutes = 0;
        json_getInt(parameters, "nightModeMinutes", &app_parameters_nightModeMinutes);
        if (app_parameters_nightModeMinutes < 0 || app_parameters_nightModeMinutes > 720) {
            app_parameters_nightModeMinutes = 0;
        }
        app_parameters_settingsCode = 6927;
        json_getInt(parameters, "settingsCode", &app_parameters_settingsCode);
        if (app_parameters_settingsCode < -1 || app_parameters_settingsCode > 9999) {
            app_parameters_settingsCode = 6927;
        }
        app_parameters_nightLightMinutes = 30;
        json_getInt(parameters, "nightLightMinutes", &app_parameters_nightLightMinutes);
        if (app_parameters_nightLightMinutes < 1 || app_parameters_nightLightMinutes > 720) {
            app_parameters_nightLightMinutes = 30;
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
 * Changes one value of the parameters file from the console itself (START + SELECT menu) and applies it.
 * Other keys, written by Telmi Sync, are kept as they are.
 */
void parameters_set(const char *key, double value, bool isBool) {
    cJSON *parameters = json_load(APP_PARAMETERS_PATH);
    if (parameters == NULL) {
        parameters = cJSON_CreateObject();
    }
    cJSON *item = isBool ? cJSON_CreateBool(value != 0.0) : cJSON_CreateNumber(value);
    if (cJSON_GetObjectItem(parameters, key) != NULL) {
        cJSON_ReplaceItemInObject(parameters, key, item);
    } else {
        cJSON_AddItemToObject(parameters, key, item);
    }
    json_save(parameters, APP_PARAMETERS_PATH);
    cJSON_Delete(parameters);
    parameters_init(); // reads it back (also records the new modification time: no second reload)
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