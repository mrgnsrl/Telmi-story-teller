#ifndef STORYTELLER_APP_STATS__
#define STORYTELLER_APP_STATS__

#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "utils/json.h"
#include "./app_parameters.h"

//
// Listening statistics, read by Telmi Sync (GET /api/stats over Wi-Fi, or from the SD card):
// {
//   "days": {"2026-12-04": 4800, ...},                 seconds of playback per day (last 60 days)
//   "stories": {"<story folder>": {"seconds": 1234, "lastPlayed": 1796400000}, ...},
//   "music": 3600, "total": 9999                       seconds
// }
// Days and lastPlayed need a trusted clock (set by Telmi Sync): without it only the totals grow.
// Also enforces the daily listening limit (parameter "dailyLimitMinutes", 0 = none).
//

#define STATS_PATH "/mnt/SDCARD/Saves/.listeningStats"
#define STATS_SAVE_INTERVAL 60
#define STATS_DAYS_KEPT 60

static cJSON *app_stats = NULL;
static time_t app_stats_lastTick = 0;
static time_t app_stats_lastSave = 0;
static bool app_stats_dirty = false;

static bool stats_clockTrusted(void) {
    struct stat st;
    return stat(APP_PARAMETERS_TIME_SYNCED_PATH, &st) == 0;
}

static void stats_todayKey(char *out, size_t size) {
    time_t now = time(NULL);
    struct tm t;
    gmtime_r(&now, &t); // the clock holds local wall time (see telmiRemote /api/time)
    strftime(out, size, "%Y-%m-%d", &t);
}

static cJSON *stats_object(cJSON *parent, const char *key) {
    cJSON *o = cJSON_GetObjectItem(parent, key);
    if (!cJSON_IsObject(o)) {
        cJSON_DeleteItemFromObject(parent, key);
        o = cJSON_AddObjectToObject(parent, key);
    }
    return o;
}

static void stats_addNumber(cJSON *parent, const char *key, double value) {
    cJSON *n = cJSON_GetObjectItem(parent, key);
    if (cJSON_IsNumber(n)) {
        cJSON_SetNumberValue(n, n->valuedouble + value);
    } else {
        cJSON_DeleteItemFromObject(parent, key);
        cJSON_AddNumberToObject(parent, key, value);
    }
}

static void stats_setNumber(cJSON *parent, const char *key, double value) {
    cJSON_DeleteItemFromObject(parent, key);
    cJSON_AddNumberToObject(parent, key, value);
}

void stats_init(void) {
    app_stats = json_load(STATS_PATH);
    if (!cJSON_IsObject(app_stats)) {
        cJSON_Delete(app_stats);
        app_stats = cJSON_CreateObject();
    }
    app_stats_lastTick = time(NULL);
    app_stats_lastSave = app_stats_lastTick;
}

// Keeps the last STATS_DAYS_KEPT days ("YYYY-MM-DD" keys sort as dates).
static void stats_pruneDays(cJSON *days) {
    while (cJSON_GetArraySize(days) > STATS_DAYS_KEPT) {
        cJSON *oldest = NULL;
        cJSON *d;
        cJSON_ArrayForEach(d, days) {
            if (oldest == NULL || strcmp(d->string, oldest->string) < 0) {
                oldest = d;
            }
        }
        cJSON_DeleteItemFromObject(days, oldest->string);
    }
}

void stats_save(void) {
    if (app_stats == NULL || !app_stats_dirty) {
        return;
    }
    char *out = cJSON_PrintUnformatted(app_stats);
    if (out == NULL) {
        return;
    }
    char tmp[sizeof(STATS_PATH) + 8];
    snprintf(tmp, sizeof(tmp), "%s.tmp", STATS_PATH);
    FILE *fp = fopen(tmp, "w");
    if (fp != NULL) {
        bool ok = fputs(out, fp) >= 0;
        ok = fclose(fp) == 0 && ok;
        if (ok && rename(tmp, STATS_PATH) == 0) {
            app_stats_dirty = false;
        } else {
            unlink(tmp);
        }
    }
    cJSON_free(out);
}

/**
 * Call regularly (about once per second).
 * @param playing true when audio is playing (not paused)
 * @param storyDir story being listened to, "" for music
 */
void stats_tick(bool playing, const char *storyDir) {
    if (app_stats == NULL) {
        return;
    }
    time_t now = time(NULL);
    double elapsed = difftime(now, app_stats_lastTick);
    app_stats_lastTick = now;
    if (playing && elapsed > 0 && elapsed < 5) {
        bool trusted = stats_clockTrusted();
        stats_addNumber(app_stats, "total", elapsed);
        if (trusted) {
            char today[16];
            stats_todayKey(today, sizeof(today));
            cJSON *days = stats_object(app_stats, "days");
            stats_addNumber(days, today, elapsed);
            stats_pruneDays(days);
        }
        if (storyDir[0] != '\0') {
            cJSON *story = stats_object(stats_object(app_stats, "stories"), storyDir);
            stats_addNumber(story, "seconds", elapsed);
            if (trusted) {
                stats_setNumber(story, "lastPlayed", (double) now);
            }
        } else {
            stats_addNumber(app_stats, "music", elapsed);
        }
        app_stats_dirty = true;
    }
    if (now - app_stats_lastSave >= STATS_SAVE_INTERVAL || now < app_stats_lastSave) {
        app_stats_lastSave = now;
        stats_save();
    }
}

// Seconds listened today (0 without a trusted clock).
static double stats_todaySeconds(void) {
    if (app_stats == NULL || !stats_clockTrusted()) {
        return 0;
    }
    char today[16];
    stats_todayKey(today, sizeof(today));
    cJSON *seconds = cJSON_GetObjectItem(cJSON_GetObjectItem(app_stats, "days"), today);
    return cJSON_IsNumber(seconds) ? seconds->valuedouble : 0;
}

// Seconds of listening left today, or -1 when there is no limit (or no trusted clock).
int stats_dailyLimitRemaining(void) {
    int limit = parameters_getDailyLimitMinutes();
    if (limit <= 0 || app_stats == NULL || !stats_clockTrusted()) {
        return -1;
    }
    double left = (double) limit * 60.0 - stats_todaySeconds();
    return left > 0 ? (int) left : 0;
}

// True when today's listening time reached the daily limit (only with a trusted clock).
bool stats_isDailyLimitReached(void) {
    return stats_dailyLimitRemaining() == 0;
}

#endif // STORYTELLER_APP_STATS__
