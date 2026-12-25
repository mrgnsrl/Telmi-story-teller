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
// Schedules per kind of day (school day, weekend, school holidays). The weekend and holiday values
// are optional ("...Weekend" / "...Holiday" keys, -1 or absent = same as a school day).
#define DAY_SCHOOL 0
#define DAY_WEEKEND 1
#define DAY_HOLIDAY 2
static const char *app_parameters_daySuffix[3] = {"", "Weekend", "Holiday"};
// daily listening limit in minutes, 0 = none
static int app_parameters_dailyLimitMinutes[3] = {0, -1, -1};
// Quiet hours: minutes since midnight, disabled when start == end. Volume capped to quietHoursVolumeMax.
static int app_parameters_quietHoursStart[3] = {0, -1, -1};
static int app_parameters_quietHoursEnd[3] = {0, -1, -1};
static double app_parameters_quietHoursVolumeMax = 0.3;
// Remote lock (parents): console unusable while true, or during the lock hours (minutes since midnight)
static bool app_parameters_remoteLock = false;
static int app_parameters_lockHoursStart[3] = {0, -1, -1};
static int app_parameters_lockHoursEnd[3] = {0, -1, -1};
// Wi-Fi: 0 always on, 1 only while charging, 2 only during wifiHoursStart..wifiHoursEnd
// 0 always, 1 while charging, 2 during wifiHours, 3 a few minutes after power-on then on demand (default)
static int app_parameters_wifiMode = 3;
static int app_parameters_wifiHoursStart = 0;
static int app_parameters_wifiHoursEnd = 0;
// Night light: sounds and dim light, stopped after this many minutes
static int app_parameters_nightLightMinutes = 30;
// code asked before the settings page of the START + SELECT menu, 4 digits; -1 = no code
static int app_parameters_settingsCode = 6927;
static bool app_parameters_storyDisplayTiles = false;
static bool app_parameters_storyDisableNightMode = false;
static bool app_parameters_storyDisableTimeline = false;
static bool app_parameters_musicDisableRepeatModes = false;

#define APP_PARAMETERS_PATH "/mnt/SDCARD/Saves/.parameters"
// School holidays written by Telmi Sync: [["2026-12-19","2027-01-03"], ...] (first and last day off, inclusive)
#define APP_PARAMETERS_HOLIDAYS_PATH "/mnt/SDCARD/Saves/.holidays"
#define APP_PARAMETERS_HOLIDAYS_MAX 64
#define APP_PARAMETERS_RELOAD_CHECK_INTERVAL 2

// Created by telmiRemote when Telmi Sync sets the clock: the console has no reliable clock otherwise.
#define APP_PARAMETERS_TIME_SYNCED_PATH "/tmp/.telmiTimeSynced"

static time_t app_parameters_mtime = 0;
static time_t app_parameters_holidaysMtime = 0;
static time_t app_parameters_lastCheck = 0;
static char app_parameters_holidays[APP_PARAMETERS_HOLIDAYS_MAX][2][11];
static int app_parameters_holidaysCount = 0;

int parameters_getAudioVolumeStartup() {
    return (int) (app_parameters_audioVolumeStartup * app_parameters_systemAudioVolumeMax + 0.5);
}

static bool parameters_clockTrusted(void) {
    struct stat st;
    return stat(APP_PARAMETERS_TIME_SYNCED_PATH, &st) == 0;
}

// The clock holds local wall time (Telmi Sync sends local time), read it as UTC.
static void parameters_now(struct tm *t) {
    time_t now = time(NULL);
    gmtime_r(&now, t);
}

static bool parameters_isHoliday(const struct tm *t) {
    char day[11];
    strftime(day, sizeof(day), "%Y-%m-%d", t);
    for (int i = 0; i < app_parameters_holidaysCount; i++) {
        if (strcmp(day, app_parameters_holidays[i][0]) >= 0 && strcmp(day, app_parameters_holidays[i][1]) <= 0) {
            return true;
        }
    }
    return false;
}

// Kind of day: school holidays first, then Saturday / Sunday, otherwise a school day.
static int parameters_dayType(const struct tm *t) {
    if (parameters_isHoliday(t)) {
        return DAY_HOLIDAY;
    }
    return (t->tm_wday == 0 || t->tm_wday == 6) ? DAY_WEEKEND : DAY_SCHOOL;
}

static int parameters_dayTypeOffset(int days) {
    time_t when = time(NULL) + (time_t) days * 86400;
    struct tm t;
    gmtime_r(&when, &t);
    return parameters_dayType(&t);
}

// value for a kind of day, the school day value when not set
static int parameters_forDay(const int values[3], int dayType) {
    return values[dayType] >= 0 ? values[dayType] : values[DAY_SCHOOL];
}

/**
 * True when now is in a daily window [start, end[ (minutes since midnight), only with a trusted clock.
 * A window going over midnight belongs to the night: its evening part follows the next day's schedule
 * (Friday evening uses the weekend hours, Sunday evening the school day hours), its morning part today's.
 */
static bool parameters_isInSchedule(const int starts[3], const int ends[3]) {
    if (!parameters_clockTrusted()) {
        return false;
    }
    struct tm t;
    parameters_now(&t);
    int minute = t.tm_hour * 60 + t.tm_min;
    int today = parameters_dayType(&t), tomorrow = parameters_dayTypeOffset(1);

    int start = parameters_forDay(starts, today), end = parameters_forDay(ends, today);
    if (start != end) {
        if (start < end && minute >= start && minute < end) {
            return true;
        }
        if (start > end && minute < end) { // morning part of last night's window
            return true;
        }
    }
    start = parameters_forDay(starts, tomorrow);
    end = parameters_forDay(ends, tomorrow);
    return start > end && minute >= start; // evening part of tonight's window
}

// True when the current minute of the day is in [start, end[ (window may go over midnight).
static bool parameters_isInDailyWindow(int start, int end) {
    int starts[3] = {start, -1, -1}, ends[3] = {end, -1, -1};
    return parameters_isInSchedule(starts, ends);
}

// Console locked by the parents (remotely or by the lock hours).
bool parameters_isLocked(void) {
    return app_parameters_remoteLock || parameters_isInSchedule(app_parameters_lockHoursStart, app_parameters_lockHoursEnd);
}

// End of the lock hours in progress ("7:30"), "" when not in the lock hours.
void parameters_lockUntil(char *out, size_t size) {
    out[0] = '\0';
    if (!parameters_isInSchedule(app_parameters_lockHoursStart, app_parameters_lockHoursEnd)) {
        return;
    }
    struct tm t;
    parameters_now(&t);
    int minute = t.tm_hour * 60 + t.tm_min;
    int today = parameters_dayType(&t), tomorrow = parameters_dayTypeOffset(1);
    int start = parameters_forDay(app_parameters_lockHoursStart, today), end = parameters_forDay(app_parameters_lockHoursEnd, today);
    if (!((start < end && minute >= start && minute < end) || (start > end && minute < end))) {
        end = parameters_forDay(app_parameters_lockHoursEnd, tomorrow); // tonight: until tomorrow morning
    }
    snprintf(out, size, "%d:%02d", end / 60, end % 60);
}

bool parameters_isRemoteLocked(void) {
    return app_parameters_remoteLock;
}

bool parameters_isQuietTime(void) {
    return parameters_isInSchedule(app_parameters_quietHoursStart, app_parameters_quietHoursEnd);
}

// Wi-Fi wanted now (see wifiMode), charging told by the caller.
bool parameters_isWifiWanted(bool charging) {
    switch (app_parameters_wifiMode) {
        case 1:
            return charging;
        case 2:
            return parameters_isInDailyWindow(app_parameters_wifiHoursStart, app_parameters_wifiHoursEnd);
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

// Today's listening limit in minutes (0 = none), following the kind of day.
int parameters_getDailyLimitMinutes() {
    struct tm t;
    parameters_now(&t);
    return parameters_forDay(app_parameters_dailyLimitMinutes, parameters_dayType(&t));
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

/**
 * Reads "<key>" (school day) or "<key>Weekend" / "<key>Holiday" into values[dayType].
 * School day: absent or out of range = 0. Weekend / holiday: absent, -1 or out of range = -1 (same as a school day).
 */
static void parameters_readDayValue(cJSON *parameters, const char *key, int dayType, int values[3], int min, int max) {
    char name[64];
    snprintf(name, sizeof(name), "%s%s", key, app_parameters_daySuffix[dayType]);
    int value = dayType == DAY_SCHOOL ? 0 : -1;
    json_getInt(parameters, name, &value);
    if (value < min || value > max) {
        value = dayType == DAY_SCHOOL ? 0 : -1;
    }
    values[dayType] = value;
}

static void parameters_loadHolidays(void) {
    struct stat st;
    app_parameters_holidaysCount = 0;
    app_parameters_holidaysMtime = stat(APP_PARAMETERS_HOLIDAYS_PATH, &st) == 0 ? st.st_mtime : 0;
    cJSON *list = json_load(APP_PARAMETERS_HOLIDAYS_PATH);
    if (!cJSON_IsArray(list)) {
        cJSON_Delete(list);
        return;
    }
    cJSON *range;
    cJSON_ArrayForEach(range, list) {
        cJSON *from = cJSON_GetArrayItem(range, 0), *to = cJSON_GetArrayItem(range, 1);
        if (app_parameters_holidaysCount < APP_PARAMETERS_HOLIDAYS_MAX && cJSON_IsString(from) && cJSON_IsString(to) &&
            strlen(from->valuestring) == 10 && strlen(to->valuestring) == 10) {
            strcpy(app_parameters_holidays[app_parameters_holidaysCount][0], from->valuestring);
            strcpy(app_parameters_holidays[app_parameters_holidaysCount][1], to->valuestring);
            app_parameters_holidaysCount++;
        }
    }
    cJSON_Delete(list);
}

void parameters_init(void) {
    parameters_loadHolidays();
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
        json_getDouble(parameters, "quietHoursVolumeMax", &app_parameters_quietHoursVolumeMax);
        // absent keys mean "not locked" (a reload must be able to remove the lock)
        app_parameters_remoteLock = false;
        if (!cJSON_IsNull(cJSON_GetObjectItem(parameters, "remoteLock"))) {
            json_getBool(parameters, "remoteLock", &app_parameters_remoteLock);
        }
        for (int d = 0; d < 3; d++) {
            parameters_readDayValue(parameters, "dailyLimitMinutes", d, app_parameters_dailyLimitMinutes, 0, 1440);
            parameters_readDayValue(parameters, "quietHoursStart", d, app_parameters_quietHoursStart, 0, 1439);
            parameters_readDayValue(parameters, "quietHoursEnd", d, app_parameters_quietHoursEnd, 0, 1439);
            parameters_readDayValue(parameters, "lockHoursStart", d, app_parameters_lockHoursStart, 0, 1439);
            parameters_readDayValue(parameters, "lockHoursEnd", d, app_parameters_lockHoursEnd, 0, 1439);
        }
        app_parameters_wifiMode = 3;
        app_parameters_wifiHoursStart = app_parameters_wifiHoursEnd = 0;
        json_getInt(parameters, "wifiMode", &app_parameters_wifiMode);
        json_getInt(parameters, "wifiHoursStart", &app_parameters_wifiHoursStart);
        json_getInt(parameters, "wifiHoursEnd", &app_parameters_wifiHoursEnd);
        if (app_parameters_wifiMode < 0 || app_parameters_wifiMode > 3) {
            app_parameters_wifiMode = 3;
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
    time_t holidaysMtime = stat(APP_PARAMETERS_HOLIDAYS_PATH, &st) == 0 ? st.st_mtime : 0;
    if (holidaysMtime != app_parameters_holidaysMtime) {
        parameters_loadHolidays();
    }
    if (stat(APP_PARAMETERS_PATH, &st) != 0 || st.st_mtime == app_parameters_mtime) {
        return false;
    }
    parameters_init();
    return true;
}

#endif // STORYTELLER_APP_PARAMETERS__