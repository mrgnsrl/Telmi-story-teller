/*
 * telmiRemote — small HTTP/1.0 server for Telmi Sync over Wi-Fi.
 *
 * Single threaded, one request at a time (enough for one desktop client).
 * Every /api/ route except /api/info requires the access code stored in
 * Saves/.remoteToken, sent in the X-Telmi-Token header. See WIFI_REMOTE.md.
 */
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#include "cjson/cJSON.h"

#ifndef SD_ROOT
#define SD_ROOT "/mnt/SDCARD"
#endif

#define DEFAULT_PORT 8080
#define PARAMETERS_PATH SD_ROOT "/Saves/.parameters"
#define TOKEN_PATH SD_ROOT "/Saves/.remoteToken"
#define NAME_PATH SD_ROOT "/Saves/.remoteName"
#define NAME_MAX_LEN 32
#define TIME_SYNCED_PATH "/tmp/.telmiTimeSynced"
/* tells storyTeller to read its stories / music lists again */
#define CONTENT_CHANGED_FLAG "/tmp/.telmiContentChanged"
#define POWER_ORDER_FLAG "/tmp/.telmiPowerOrder"
#define BATTERY_INFO_PATH "/tmp/.telmiBattery"
#define VERSION_PATH SD_ROOT "/.tmp_update/telmiVersion/version.txt"
/* Telmi OS update sent over Wi-Fi: staged here, applied by .tmp_update/updater at next boot */
#define UPDATE_STAGING SD_ROOT "/.update_staging"
#define UPDATE_READY UPDATE_STAGING "/.ready"
#define UPDATE_PREFIX "Update/"
#define UPDATE_COMMIT_MAX (512 * 1024)
/* Debug mode: runtime.sh and the scripts write logs only when this flag file exists */
#define LOGGING_FLAG SD_ROOT "/.tmp_update/config/.logging"
#define LOGS_DIR SD_ROOT "/.tmp_update/logs"
#define LOG_TAIL_MAX (32 * 1024)
#define TOKEN_LEN 6
#define PATH_MAX_LEN 1024
#define HEADER_MAX 8192
#define JSON_BODY_MAX 65536
#define UPLOAD_MAX (512L * 1024L * 1024L)
#define SOCKET_TIMEOUT_S 30

typedef struct {
    char method[8];
    char path[256];
    char query[1024];
    char token[64];
    long contentLength;
    char *bodyStart; /* bytes of the body already read with the headers */
    size_t bodyStartLen;
} Request;

static char accessToken[TOKEN_LEN + 1];

/* ---------------------------------------------------------------- responses */

static void sendAll(int fd, const char *data, size_t len) {
    while (len > 0) {
        ssize_t n = send(fd, data, len, MSG_NOSIGNAL);
        if (n <= 0) {
            return;
        }
        data += n;
        len -= (size_t) n;
    }
}

static void sendResponse(int fd, int code, const char *status, const char *type, const char *body, size_t len) {
    char header[256];
    int n = snprintf(header, sizeof(header),
                     "HTTP/1.0 %d %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n",
                     code, status, type, len);
    sendAll(fd, header, (size_t) n);
    if (len > 0) {
        sendAll(fd, body, len);
    }
}

static void sendJson(int fd, int code, const char *status, cJSON *json) {
    char *out = cJSON_PrintUnformatted(json);
    if (out == NULL) {
        const char *err = "{\"error\":\"serialization failed\"}";
        sendResponse(fd, 500, "Internal Server Error", "application/json", err, strlen(err));
        return;
    }
    sendResponse(fd, code, status, "application/json", out, strlen(out));
    cJSON_free(out);
}

static void sendJsonError(int fd, int code, const char *status, const char *message) {
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddStringToObject(obj, "error", message);
    sendJson(fd, code, status, obj);
    cJSON_Delete(obj);
}

static void sendOk(int fd) {
    const char *ok = "{\"ok\":true}";
    sendResponse(fd, 200, "OK", "application/json", ok, strlen(ok));
}

/* ------------------------------------------------------------------ helpers */

static int hexVal(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

/* Reads and URL-decodes a query parameter. Returns false if absent, malformed or too long. */
static bool queryGet(const char *query, const char *key, char *out, size_t outSize) {
    size_t keyLen = strlen(key);
    const char *p = query;
    while (p && *p) {
        if (strncmp(p, key, keyLen) == 0 && p[keyLen] == '=') {
            const char *v = p + keyLen + 1;
            size_t o = 0;
            while (*v && *v != '&') {
                char c = *v;
                if (c == '%') {
                    int h = hexVal(v[1]), l = h < 0 ? -1 : hexVal(v[2]);
                    if (h < 0 || l < 0) return false;
                    c = (char) (h * 16 + l);
                    v += 2;
                } else if (c == '+') {
                    c = ' ';
                }
                if (c == '\0' || o + 1 >= outSize) return false;
                out[o++] = c;
                v++;
            }
            out[o] = '\0';
            return true;
        }
        p = strchr(p, '&');
        if (p) p++;
    }
    return false;
}

static bool tokenEquals(const char *given) {
    /* constant time on the expected length */
    size_t len = strlen(given);
    unsigned char diff = (unsigned char) (len != TOKEN_LEN);
    for (size_t i = 0; i < TOKEN_LEN; i++) {
        diff |= (unsigned char) (accessToken[i] ^ (i < len ? given[i] : 0));
    }
    return diff == 0;
}

static cJSON *loadJsonFile(const char *path) {
    cJSON *root = NULL;
    FILE *fp = fopen(path, "r");
    if (fp == NULL) {
        return NULL;
    }
    fseek(fp, 0, SEEK_END);
    long size = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    if (size > 0 && size < JSON_BODY_MAX) {
        char *data = malloc((size_t) size + 1);
        if (data != NULL && fread(data, 1, (size_t) size, fp) == (size_t) size) {
            data[size] = '\0';
            root = cJSON_Parse(data);
        }
        free(data);
    }
    fclose(fp);
    return root;
}

/* Writes through a temporary file then renames it, so a cut never leaves half a file. */
static bool writeFileAtomic(const char *path, const char *data, size_t len) {
    char tmp[PATH_MAX_LEN];
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    FILE *fp = fopen(tmp, "w");
    if (fp == NULL) {
        return false;
    }
    bool ok = fwrite(data, 1, len, fp) == len;
    ok = (fflush(fp) == 0) && ok;
    fsync(fileno(fp));
    fclose(fp);
    if (!ok || rename(tmp, path) != 0) {
        unlink(tmp);
        return false;
    }
    return true;
}

static void loadOrCreateToken(void) {
    FILE *fp = fopen(TOKEN_PATH, "r");
    if (fp != NULL) {
        char line[32] = {0};
        if (fgets(line, sizeof(line), fp)) {
            line[strcspn(line, "\r\n ")] = '\0';
        }
        fclose(fp);
        if (strlen(line) == TOKEN_LEN && strspn(line, "0123456789") == TOKEN_LEN) {
            memcpy(accessToken, line, TOKEN_LEN + 1);
            return;
        }
    }
    unsigned int seed = (unsigned int) time(NULL) ^ (unsigned int) getpid();
    int ur = open("/dev/urandom", O_RDONLY);
    if (ur >= 0) {
        if (read(ur, &seed, sizeof(seed)) != sizeof(seed)) {
            seed ^= (unsigned int) clock();
        }
        close(ur);
    }
    srand(seed);
    snprintf(accessToken, sizeof(accessToken), "%06d", rand() % 1000000);
    char line[16];
    int n = snprintf(line, sizeof(line), "%s\n", accessToken);
    writeFileAtomic(TOKEN_PATH, line, (size_t) n);
}

static void readName(char *out, size_t size) {
    snprintf(out, size, "Telmi");
    FILE *fp = fopen(NAME_PATH, "r");
    if (fp != NULL) {
        char line[NAME_MAX_LEN + 8];
        if (fgets(line, sizeof(line), fp)) {
            line[strcspn(line, "\r\n")] = '\0';
            if (line[0]) {
                snprintf(out, size, "%s", line);
            }
        }
        fclose(fp);
    }
}

static void markContentChanged(void) {
    FILE *fp = fopen(CONTENT_CHANGED_FLAG, "w");
    if (fp != NULL) {
        fclose(fp);
    }
}

static bool hasAllowedExtension(const char *path) {
    const char *dot = strrchr(path, '.');
    if (dot == NULL) return false;
    return strcasecmp(dot, ".mp3") == 0 || strcasecmp(dot, ".png") == 0 ||
           strcasecmp(dot, ".json") == 0 || strcasecmp(dot, ".txt") == 0;
}

/* Counts the segments of a relative path; -1 if a segment is empty, ".", "..", or has a control char / backslash. */
static int countSafeSegments(const char *rel) {
    int segments = 0;
    const char *seg = rel;
    while (1) {
        const char *end = strchr(seg, '/');
        size_t len = end ? (size_t) (end - seg) : strlen(seg);
        if (len == 0 || (len == 1 && seg[0] == '.') || (len == 2 && seg[0] == '.' && seg[1] == '.')) {
            return -1;
        }
        for (size_t i = 0; i < len; i++) {
            if ((unsigned char) seg[i] < 32 || seg[i] == '\\') return -1;
        }
        segments++;
        if (!end) break;
        seg = end + 1;
    }
    return segments;
}

/*
 * Accepts "Stories/<dir>[/...]" or "Music/<file>": no absolute path, no "..", no "."
 * segment, no empty segment, no backslash, no control character.
 * minSegments: 2 for an item, 3 for a file inside a story.
 */
static bool isSafeRelPath(const char *rel, int minSegments, bool *isMusic) {
    if (strncmp(rel, "Stories/", 8) == 0) {
        *isMusic = false;
    } else if (strncmp(rel, "Music/", 6) == 0) {
        *isMusic = true;
    } else {
        return false;
    }
    int segments = 0;
    const char *seg = rel;
    while (1) {
        const char *end = strchr(seg, '/');
        size_t len = end ? (size_t) (end - seg) : strlen(seg);
        if (len == 0 || (len == 1 && seg[0] == '.') || (len == 2 && seg[0] == '.' && seg[1] == '.')) {
            return false;
        }
        for (size_t i = 0; i < len; i++) {
            if ((unsigned char) seg[i] < 32 || seg[i] == '\\') return false;
        }
        segments++;
        if (!end) break;
        seg = end + 1;
    }
    if (*isMusic) {
        return segments == 2 && segments >= minSegments;
    }
    return segments >= minSegments && segments <= 4;
}

static bool mkdirs(const char *dirPath) {
    char tmp[PATH_MAX_LEN];
    snprintf(tmp, sizeof(tmp), "%s", dirPath);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = '\0';
            if (mkdir(tmp, 0777) != 0 && errno != EEXIST) return false;
            *p = '/';
        }
    }
    return mkdir(tmp, 0777) == 0 || errno == EEXIST;
}

static bool removeRecursive(const char *path) {
    struct stat st;
    if (lstat(path, &st) != 0) return false;
    if (S_ISDIR(st.st_mode)) {
        DIR *dir = opendir(path);
        if (dir == NULL) return false;
        struct dirent *e;
        bool ok = true;
        while ((e = readdir(dir)) != NULL) {
            if (strcmp(e->d_name, ".") == 0 || strcmp(e->d_name, "..") == 0) continue;
            char child[PATH_MAX_LEN];
            snprintf(child, sizeof(child), "%s/%s", path, e->d_name);
            ok = removeRecursive(child) && ok;
        }
        closedir(dir);
        return rmdir(path) == 0 && ok;
    }
    return unlink(path) == 0;
}

/* Reads the request body into memory (small JSON bodies only). */
static char *readBody(int fd, Request *req) {
    if (req->contentLength < 0 || req->contentLength > JSON_BODY_MAX) {
        return NULL;
    }
    size_t len = (size_t) req->contentLength;
    char *body = malloc(len + 1);
    if (body == NULL) return NULL;
    size_t have = req->bodyStartLen < len ? req->bodyStartLen : len;
    memcpy(body, req->bodyStart, have);
    while (have < len) {
        ssize_t n = recv(fd, body + have, len - have, 0);
        if (n <= 0) {
            free(body);
            return NULL;
        }
        have += (size_t) n;
    }
    body[len] = '\0';
    return body;
}

/* --------------------------------------------------------------- parameters */

typedef enum { P_FRACTION, P_INT, P_BOOL } ParamKind;

typedef struct {
    const char *name;
    ParamKind kind;
    double min, max;
} ParamSpec;

/* Only these keys can be written remotely, each within its range. */
static const ParamSpec PARAM_SPECS[] = {
    {"audioVolumeStartup", P_FRACTION, 0, 1},
    {"audioVolumeMax", P_FRACTION, 0, 1},
    {"screenBrightnessStartup", P_FRACTION, 0, 1},
    {"screenBrightnessMax", P_FRACTION, 0, 1},
    {"screenOnInactivityTime", P_INT, 10, 86400},
    {"screenOffInactivityTime", P_INT, 10, 86400},
    {"musicInactivityTime", P_INT, 10, 86400},
    {"sleepTimerMinutes", P_INT, 0, 720},
    {"speakerProfile", P_INT, 0, 2},
    {"quietHoursStart", P_INT, 0, 1439},
    {"quietHoursEnd", P_INT, 0, 1439},
    {"quietHoursVolumeMax", P_FRACTION, 0, 1},
    {"remoteLock", P_BOOL, 0, 1},
    {"lockHoursStart", P_INT, 0, 1439},
    {"lockHoursEnd", P_INT, 0, 1439},
    {"storyDisplayTiles", P_BOOL, 0, 1},
    {"storyDisableNightMode", P_BOOL, 0, 1},
    {"storyDisableTimeline", P_BOOL, 0, 1},
    {"musicDisableRepeatModes", P_BOOL, 0, 1},
};

#define PARAM_SPECS_COUNT (sizeof(PARAM_SPECS) / sizeof(PARAM_SPECS[0]))

static cJSON *loadParameters(void) {
    cJSON *root = loadJsonFile(PARAMETERS_PATH);
    if (root == NULL || !cJSON_IsObject(root)) {
        cJSON_Delete(root);
        root = cJSON_CreateObject();
    }
    return root;
}

static bool isDebugEnabled(void) {
    struct stat st;
    return stat(LOGGING_FLAG, &st) == 0;
}

/* "debugLogs" is not stored in .parameters: it is the presence of the logging flag file. */
static bool setDebugEnabled(bool enabled) {
    if (!enabled) {
        return unlink(LOGGING_FLAG) == 0 || errno == ENOENT;
    }
    FILE *fp = fopen(LOGGING_FLAG, "w");
    if (fp == NULL) {
        return false;
    }
    fclose(fp);
    return true;
}

/*
 * Settings stored as files, editable like the others (SD card or Wi-Fi):
 * debugLogs (logging flag), wifiSsid + wifiPassword (Saves/wifi.conf), remoteName, remoteToken,
 * bootSplashscreen ("telmi" / "original" written to Saves/.flashLogo, applied at next boot).
 */
#define WIFI_CONF_PATH SD_ROOT "/Saves/wifi.conf"
#define FLASH_LOGO_PATH SD_ROOT "/Saves/.flashLogo"

typedef struct {
    cJSON *debug, *ssid, *psk, *name, *token, *splash;
} DeviceSettings;

static void freeDeviceSettings(DeviceSettings *d) {
    cJSON_Delete(d->debug);
    cJSON_Delete(d->ssid);
    cJSON_Delete(d->psk);
    cJSON_Delete(d->name);
    cJSON_Delete(d->token);
    cJSON_Delete(d->splash);
    memset(d, 0, sizeof(*d));
}

/* wpa_supplicant quoted strings: no double quote, no control character */
static bool isWpaString(const char *v, size_t minLen, size_t maxLen) {
    size_t len = strlen(v);
    if (len < minLen || len > maxLen) return false;
    for (const char *c = v; *c; c++) {
        if (*c == '"' || (unsigned char) *c < 32) return false;
    }
    return true;
}

static bool detachDeviceSettings(cJSON *changes, DeviceSettings *d) {
    memset(d, 0, sizeof(*d));
    d->debug = cJSON_DetachItemFromObject(changes, "debugLogs");
    d->ssid = cJSON_DetachItemFromObject(changes, "wifiSsid");
    d->psk = cJSON_DetachItemFromObject(changes, "wifiPassword");
    d->name = cJSON_DetachItemFromObject(changes, "remoteName");
    d->token = cJSON_DetachItemFromObject(changes, "remoteToken");
    d->splash = cJSON_DetachItemFromObject(changes, "bootSplashscreen");

    if (d->debug && !cJSON_IsBool(d->debug)) return false;
    if (d->ssid && !(cJSON_IsString(d->ssid) && (d->ssid->valuestring[0] == '\0' || isWpaString(d->ssid->valuestring, 1, 32)))) return false;
    if (d->psk && !(cJSON_IsString(d->psk) && (d->psk->valuestring[0] == '\0' || isWpaString(d->psk->valuestring, 8, 63)))) return false;
    if (d->psk && !d->ssid) return false; /* the password is only written with its network */
    if (d->name && !(cJSON_IsString(d->name) && isWpaString(d->name->valuestring, 0, NAME_MAX_LEN))) return false;
    if (d->token && !(cJSON_IsString(d->token) && (d->token->valuestring[0] == '\0' ||
                      (strlen(d->token->valuestring) == TOKEN_LEN && strspn(d->token->valuestring, "0123456789") == TOKEN_LEN)))) return false;
    if (d->splash && !(cJSON_IsString(d->splash) && (d->splash->valuestring[0] == '\0' ||
                       strcmp(d->splash->valuestring, "telmi") == 0 || strcmp(d->splash->valuestring, "original") == 0))) return false;
    return true;
}

static bool applyDeviceSettings(DeviceSettings *d) {
    bool ok = true;
    if (d->debug) {
        ok = setDebugEnabled(cJSON_IsTrue(d->debug)) && ok;
    }
    if (d->ssid) {
        if (d->ssid->valuestring[0] == '\0') {
            ok = (unlink(WIFI_CONF_PATH) == 0 || errno == ENOENT) && ok; /* Wi-Fi off at next boot */
        } else {
            const char *psk = d->psk ? d->psk->valuestring : "";
            char conf[512];
            int n = psk[0] == '\0'
                ? snprintf(conf, sizeof(conf), "ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\nnetwork={\n    ssid=\"%s\"\n    key_mgmt=NONE\n}\n", d->ssid->valuestring)
                : snprintf(conf, sizeof(conf), "ctrl_interface=/var/run/wpa_supplicant\nupdate_config=1\nnetwork={\n    ssid=\"%s\"\n    psk=\"%s\"\n}\n", d->ssid->valuestring, psk);
            ok = writeFileAtomic(WIFI_CONF_PATH, conf, (size_t) n) && ok;
        }
    }
    if (d->name) {
        const char *name = d->name->valuestring[0] ? d->name->valuestring : "Telmi";
        char line[NAME_MAX_LEN + 8];
        int n = snprintf(line, sizeof(line), "%s\n", name);
        ok = writeFileAtomic(NAME_PATH, line, (size_t) n) && ok;
    }
    if (d->token && d->token->valuestring[0] != '\0') {
        char line[16];
        int n = snprintf(line, sizeof(line), "%s\n", d->token->valuestring);
        if (writeFileAtomic(TOKEN_PATH, line, (size_t) n)) {
            memcpy(accessToken, d->token->valuestring, TOKEN_LEN + 1); /* new code valid immediately */
        } else {
            ok = false;
        }
    }
    if (d->splash && d->splash->valuestring[0] != '\0') {
        ok = writeFileAtomic(FLASH_LOGO_PATH, d->splash->valuestring, strlen(d->splash->valuestring)) && ok;
    }
    sync();
    return ok;
}

static void addDeviceSettings(cJSON *root) {
    char name[NAME_MAX_LEN + 8];
    readName(name, sizeof(name));
    cJSON_AddStringToObject(root, "remoteName", name);
    cJSON_AddStringToObject(root, "remoteToken", accessToken);

    char ssid[64] = "", psk[80] = "";
    FILE *fp = fopen(WIFI_CONF_PATH, "r");
    if (fp != NULL) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            char *p = line;
            while (*p == ' ' || *p == '\t') p++;
            if (strncmp(p, "ssid=\"", 6) == 0) sscanf(p + 6, "%63[^\"]", ssid);
            if (strncmp(p, "psk=\"", 5) == 0) sscanf(p + 5, "%79[^\"]", psk);
        }
        fclose(fp);
    }
    cJSON_AddStringToObject(root, "wifiSsid", ssid);
    cJSON_AddStringToObject(root, "wifiPassword", psk);

    char splash[16] = "";
    fp = fopen(FLASH_LOGO_PATH, "r");
    if (fp != NULL) {
        if (fgets(splash, sizeof(splash), fp)) splash[strcspn(splash, "\r\n")] = '\0';
        fclose(fp);
    }
    cJSON_AddStringToObject(root, "bootSplashscreen", splash);
}

static void handleGetParameters(int fd) {
    cJSON *root = loadParameters();
    const char *deviceKeys[] = {"debugLogs", "wifiSsid", "wifiPassword", "remoteName", "remoteToken", "bootSplashscreen"};
    for (size_t i = 0; i < sizeof(deviceKeys) / sizeof(deviceKeys[0]); i++) {
        cJSON_DeleteItemFromObject(root, deviceKeys[i]);
    }
    cJSON_AddBoolToObject(root, "debugLogs", isDebugEnabled());
    addDeviceSettings(root);
    sendJson(fd, 200, "OK", root);
    cJSON_Delete(root);
}

static void handlePutParameters(int fd, Request *req) {
    char *body = readBody(fd, req);
    if (body == NULL) {
        sendJsonError(fd, 400, "Bad Request", "invalid body");
        return;
    }
    cJSON *changes = cJSON_Parse(body);
    free(body);
    if (changes == NULL || !cJSON_IsObject(changes)) {
        cJSON_Delete(changes);
        sendJsonError(fd, 400, "Bad Request", "body must be a JSON object");
        return;
    }

    /* settings that are files, not .parameters keys: validated now, applied after the others */
    DeviceSettings device;
    if (!detachDeviceSettings(changes, &device)) {
        freeDeviceSettings(&device);
        cJSON_Delete(changes);
        sendJsonError(fd, 400, "Bad Request", "invalid device setting");
        return;
    }

    /* validate everything first: all or nothing */
    for (cJSON *item = changes->child; item != NULL; item = item->next) {
        const ParamSpec *spec = NULL;
        for (size_t i = 0; i < PARAM_SPECS_COUNT; i++) {
            if (strcmp(PARAM_SPECS[i].name, item->string) == 0) spec = &PARAM_SPECS[i];
        }
        bool valid = spec != NULL &&
                     (spec->kind == P_BOOL ? cJSON_IsBool(item)
                                           : (cJSON_IsNumber(item) && item->valuedouble >= spec->min && item->valuedouble <= spec->max));
        if (!valid) {
            char msg[128];
            snprintf(msg, sizeof(msg), "invalid parameter: %s", item->string ? item->string : "?");
            freeDeviceSettings(&device);
            cJSON_Delete(changes);
            sendJsonError(fd, 400, "Bad Request", msg);
            return;
        }
    }

    if (!applyDeviceSettings(&device)) {
        freeDeviceSettings(&device);
        cJSON_Delete(changes);
        sendJsonError(fd, 500, "Internal Server Error", "cannot save device settings");
        return;
    }
    freeDeviceSettings(&device);

    cJSON *root = loadParameters();
    for (cJSON *item = changes->child; item != NULL; item = item->next) {
        const ParamSpec *spec = NULL;
        for (size_t i = 0; i < PARAM_SPECS_COUNT; i++) {
            if (strcmp(PARAM_SPECS[i].name, item->string) == 0) spec = &PARAM_SPECS[i];
        }
        cJSON *value = spec->kind == P_BOOL ? cJSON_CreateBool(cJSON_IsTrue(item))
                                            : cJSON_CreateNumber(spec->kind == P_INT ? (double) (int) item->valuedouble : item->valuedouble);
        if (cJSON_HasObjectItem(root, item->string)) {
            cJSON_ReplaceItemInObject(root, item->string, value);
        } else {
            cJSON_AddItemToObject(root, item->string, value);
        }
    }
    cJSON_Delete(changes);

    char *out = cJSON_Print(root);
    bool ok = out != NULL && writeFileAtomic(PARAMETERS_PATH, out, strlen(out));
    cJSON_free(out);
    cJSON_Delete(root);
    if (ok) {
        sync();
        sendOk(fd);
    } else {
        sendJsonError(fd, 500, "Internal Server Error", "cannot save parameters");
    }
}

/* -------------------------------------------------------------------- items */

static void handleInfo(int fd) {
    char name[NAME_MAX_LEN + 8];
    readName(name, sizeof(name));
    char version[32] = "";
    FILE *vf = fopen(VERSION_PATH, "r");
    if (vf != NULL) {
        if (fgets(version, sizeof(version), vf)) {
            version[strcspn(version, "\r\n ")] = '\0';
        }
        fclose(vf);
    }
    struct stat st;
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddNumberToObject(obj, "telmiRemote", 2);
    cJSON_AddStringToObject(obj, "name", name);
    cJSON_AddStringToObject(obj, "version", version[0] == 'v' ? version + 1 : version);
    cJSON_AddBoolToObject(obj, "updatePending", stat(UPDATE_READY, &st) == 0);

    int battery = -1; /* written every 30 s by storyTeller */
    FILE *bf = fopen(BATTERY_INFO_PATH, "r");
    if (bf != NULL) {
        if (fscanf(bf, "%d", &battery) != 1) battery = -1;
        fclose(bf);
    }
    cJSON_AddNumberToObject(obj, "battery", battery);
    struct statvfs vfs;
    if (statvfs(SD_ROOT, &vfs) == 0) {
        cJSON_AddNumberToObject(obj, "freeSpace", (double) vfs.f_bavail * (double) vfs.f_frsize);
        cJSON_AddNumberToObject(obj, "totalSpace", (double) vfs.f_blocks * (double) vfs.f_frsize);
    }
    sendJson(fd, 200, "OK", obj);
    cJSON_Delete(obj);
}

static void handlePutName(int fd, Request *req) {
    char name[128];
    if (!queryGet(req->query, "name", name, sizeof(name)) || name[0] == '\0' || strlen(name) > NAME_MAX_LEN) {
        sendJsonError(fd, 400, "Bad Request", "invalid name");
        return;
    }
    for (char *c = name; *c; c++) {
        if ((unsigned char) *c < 32) {
            sendJsonError(fd, 400, "Bad Request", "invalid name");
            return;
        }
    }
    char line[NAME_MAX_LEN + 8];
    int n = snprintf(line, sizeof(line), "%s\n", name);
    if (writeFileAtomic(NAME_PATH, line, (size_t) n)) {
        sendOk(fd);
    } else {
        sendJsonError(fd, 500, "Internal Server Error", "cannot save name");
    }
}

static void handleList(int fd, Request *req) {
    char type[16];
    if (!queryGet(req->query, "type", type, sizeof(type)) || (strcmp(type, "stories") != 0 && strcmp(type, "music") != 0)) {
        sendJsonError(fd, 400, "Bad Request", "type must be stories or music");
        return;
    }
    bool stories = strcmp(type, "stories") == 0;
    cJSON *array = cJSON_CreateArray();
    DIR *dir = opendir(stories ? SD_ROOT "/Stories" : SD_ROOT "/Music");
    if (dir != NULL) {
        struct dirent *e;
        while ((e = readdir(dir)) != NULL) {
            if (e->d_name[0] == '.') continue;
            if (!stories && !hasAllowedExtension(e->d_name)) continue;
            cJSON_AddItemToArray(array, cJSON_CreateString(e->d_name));
        }
        closedir(dir);
    }
    sendJson(fd, 200, "OK", array);
    cJSON_Delete(array);
}

/* Stories with uuid and version from their metadata.json, so the client knows what is outdated. */
static void handleStories(int fd) {
    cJSON *array = cJSON_CreateArray();
    DIR *dir = opendir(SD_ROOT "/Stories");
    if (dir != NULL) {
        struct dirent *e;
        while ((e = readdir(dir)) != NULL) {
            if (e->d_name[0] == '.') continue;
            char mdPath[PATH_MAX_LEN];
            snprintf(mdPath, sizeof(mdPath), "%s/Stories/%s/metadata.json", SD_ROOT, e->d_name);
            cJSON *md = loadJsonFile(mdPath);
            cJSON *item = cJSON_CreateObject();
            cJSON_AddStringToObject(item, "dir", e->d_name);
            if (md != NULL && cJSON_IsObject(md)) {
                cJSON *uuid = cJSON_GetObjectItem(md, "uuid");
                cJSON *title = cJSON_GetObjectItem(md, "title");
                cJSON *version = cJSON_GetObjectItem(md, "version");
                if (cJSON_IsString(uuid)) cJSON_AddStringToObject(item, "uuid", uuid->valuestring);
                if (cJSON_IsString(title)) cJSON_AddStringToObject(item, "title", title->valuestring);
                cJSON_AddNumberToObject(item, "version", cJSON_IsNumber(version) ? version->valuedouble : 0);
            }
            cJSON_Delete(md);
            cJSON_AddItemToArray(array, item);
        }
        closedir(dir);
    }
    sendJson(fd, 200, "OK", array);
    cJSON_Delete(array);
}

/*
 * Sets the clock from Telmi Sync: epoch (UTC seconds) + offset (minutes east of UTC).
 * The console has no time zone, so the clock is set to local wall time; the flag file
 * tells storyTeller that the time can be trusted (quiet hours).
 */
static void handlePutTime(int fd, Request *req) {
    char epochStr[24], offsetStr[16];
    if (!queryGet(req->query, "epoch", epochStr, sizeof(epochStr)) || !queryGet(req->query, "offset", offsetStr, sizeof(offsetStr))) {
        sendJsonError(fd, 400, "Bad Request", "epoch and offset required");
        return;
    }
    char *end1 = NULL, *end2 = NULL;
    long long epoch = strtoll(epochStr, &end1, 10);
    long offset = strtol(offsetStr, &end2, 10);
    if (*end1 != '\0' || *end2 != '\0' || epoch < 1600000000LL || epoch > 4102444800LL || offset < -840 || offset > 840) {
        sendJsonError(fd, 400, "Bad Request", "invalid time");
        return;
    }
    struct timeval tv = {(time_t) (epoch + offset * 60), 0};
    if (settimeofday(&tv, NULL) != 0) {
        sendJsonError(fd, 500, "Internal Server Error", "cannot set time");
        return;
    }
    FILE *fp = fopen(TIME_SYNCED_PATH, "w");
    if (fp != NULL) {
        fclose(fp);
    }
    sendOk(fd);
}

/* Streams the body to <file>.part then renames it: an interrupted upload never replaces a file. */
static void handleUpload(int fd, Request *req) {
    char rel[PATH_MAX_LEN];
    char full[PATH_MAX_LEN], part[PATH_MAX_LEN + 8], dirPath[PATH_MAX_LEN];
    bool isMusic = false;
    if (!queryGet(req->query, "path", rel, sizeof(rel))) {
        sendJsonError(fd, 400, "Bad Request", "invalid path");
        return;
    }
    if (strncmp(rel, UPDATE_PREFIX, strlen(UPDATE_PREFIX)) == 0) {
        /* Update/<path inside the update zip>: any file type, staged until the next boot */
        const char *inner = rel + strlen(UPDATE_PREFIX);
        int segments = countSafeSegments(inner);
        if (segments < 1 || segments > 12) {
            sendJsonError(fd, 400, "Bad Request", "invalid path");
            return;
        }
        unlink(UPDATE_READY); /* a staging being modified is not ready any more */
        snprintf(full, sizeof(full), "%s/%s", UPDATE_STAGING, inner);
    } else if (hasAllowedExtension(rel) && isSafeRelPath(rel, 2, &isMusic) && (isMusic || isSafeRelPath(rel, 3, &isMusic))) {
        /* Music/<file>.mp3|png or Stories/<story>/<file>[...] */
        snprintf(full, sizeof(full), "%s/%s", SD_ROOT, rel);
    } else {
        sendJsonError(fd, 400, "Bad Request", "invalid path");
        return;
    }
    if (req->contentLength < 0 || req->contentLength > UPLOAD_MAX) {
        sendJsonError(fd, 413, "Payload Too Large", "invalid size");
        return;
    }

    snprintf(part, sizeof(part), "%s.part", full);
    snprintf(dirPath, sizeof(dirPath), "%s", full);
    char *slash = strrchr(dirPath, '/');
    if (slash != NULL) *slash = '\0';
    if (!mkdirs(dirPath)) {
        sendJsonError(fd, 500, "Internal Server Error", "cannot create folder");
        return;
    }

    FILE *fp = fopen(part, "wb");
    if (fp == NULL) {
        sendJsonError(fd, 500, "Internal Server Error", "cannot write file");
        return;
    }
    long remaining = req->contentLength;
    bool ok = true;
    size_t first = req->bodyStartLen < (size_t) remaining ? req->bodyStartLen : (size_t) remaining;
    if (first > 0) {
        ok = fwrite(req->bodyStart, 1, first, fp) == first;
        remaining -= (long) first;
    }
    char buf[16384];
    while (ok && remaining > 0) {
        ssize_t n = recv(fd, buf, remaining < (long) sizeof(buf) ? (size_t) remaining : sizeof(buf), 0);
        if (n <= 0) {
            ok = false;
            break;
        }
        ok = fwrite(buf, 1, (size_t) n, fp) == (size_t) n;
        remaining -= n;
    }
    ok = (fflush(fp) == 0) && ok;
    fsync(fileno(fp));
    fclose(fp);
    if (!ok || rename(part, full) != 0) {
        unlink(part);
        sendJsonError(fd, 500, "Internal Server Error", "upload interrupted");
        return;
    }
    if (strncmp(rel, UPDATE_PREFIX, strlen(UPDATE_PREFIX)) != 0) {
        markContentChanged();
    }
    sendOk(fd);
}

static void handleDelete(int fd, Request *req) {
    char rel[PATH_MAX_LEN];
    bool isMusic = false;
    if (!queryGet(req->query, "path", rel, sizeof(rel)) || !isSafeRelPath(rel, 2, &isMusic)) {
        sendJsonError(fd, 400, "Bad Request", "invalid path");
        return;
    }
    char full[PATH_MAX_LEN];
    snprintf(full, sizeof(full), "%s/%s", SD_ROOT, rel);
    struct stat st;
    if (lstat(full, &st) != 0) {
        sendJsonError(fd, 404, "Not Found", "not found");
        return;
    }
    if (!removeRecursive(full)) {
        sendJsonError(fd, 500, "Internal Server Error", "cannot delete");
        return;
    }
    markContentChanged();
    sync();
    sendOk(fd);
}

/* -------------------------------------------------------------------- power */

/* PUT /api/power?action=shutdown|reboot : storyTeller saves its state then shuts down / restarts. */
static void handlePower(int fd, Request *req) {
    char action[16];
    if (!queryGet(req->query, "action", action, sizeof(action)) ||
        (strcmp(action, "shutdown") != 0 && strcmp(action, "reboot") != 0)) {
        sendJsonError(fd, 400, "Bad Request", "action must be shutdown or reboot");
        return;
    }
    if (!writeFileAtomic(POWER_ORDER_FLAG, action, strlen(action))) {
        sendJsonError(fd, 500, "Internal Server Error", "cannot send the order");
        return;
    }
    sendOk(fd);
}

/* --------------------------------------------------------------------- logs */

/* {"debugLogs":bool,"files":{"wifi.log":"<last 32 KB>", ...}} */
static void handleLogs(int fd) {
    cJSON *obj = cJSON_CreateObject();
    cJSON_AddBoolToObject(obj, "debugLogs", isDebugEnabled());
    cJSON *files = cJSON_AddObjectToObject(obj, "files");
    DIR *dir = opendir(LOGS_DIR);
    if (dir != NULL) {
        struct dirent *e;
        while ((e = readdir(dir)) != NULL) {
            size_t len = strlen(e->d_name);
            if (e->d_name[0] == '.' || len < 5 || strcmp(e->d_name + len - 4, ".log") != 0) continue;
            char path[PATH_MAX_LEN];
            snprintf(path, sizeof(path), "%s/%s", LOGS_DIR, e->d_name);
            FILE *fp = fopen(path, "r");
            if (fp == NULL) continue;
            fseek(fp, 0, SEEK_END);
            long size = ftell(fp);
            long start = size > LOG_TAIL_MAX ? size - LOG_TAIL_MAX : 0;
            fseek(fp, start, SEEK_SET);
            char *data = malloc((size_t) (size - start) + 1);
            if (data != NULL) {
                size_t n = fread(data, 1, (size_t) (size - start), fp);
                data[n] = '\0';
                for (size_t i = 0; i < n; i++) {
                    if (data[i] == '\0') data[i] = ' ';
                }
                cJSON_AddStringToObject(files, e->d_name, data);
                free(data);
            }
            fclose(fp);
        }
        closedir(dir);
    }
    sendJson(fd, 200, "OK", obj);
    cJSON_Delete(obj);
}

/* ------------------------------------------------------------------- update */

/* Clears the staging folder before a new update is sent. */
static void handleUpdateClear(int fd) {
    struct stat st;
    if (lstat(UPDATE_STAGING, &st) == 0 && !removeRecursive(UPDATE_STAGING)) {
        sendJsonError(fd, 500, "Internal Server Error", "cannot clear staging");
        return;
    }
    sendOk(fd);
}

/*
 * Body: {"files":[{"path":".tmp_update/bin/storyTeller","size":123}, ...]}
 * Every listed file must be in the staging folder with that exact size, then the
 * staging is marked ready: .tmp_update/updater installs it at the next boot.
 */
static void handleUpdateCommit(int fd, Request *req) {
    if (req->contentLength <= 0 || req->contentLength > UPDATE_COMMIT_MAX) {
        sendJsonError(fd, 400, "Bad Request", "invalid body");
        return;
    }
    size_t len = (size_t) req->contentLength;
    char *body = malloc(len + 1);
    if (body == NULL) {
        sendJsonError(fd, 500, "Internal Server Error", "out of memory");
        return;
    }
    size_t have = req->bodyStartLen < len ? req->bodyStartLen : len;
    memcpy(body, req->bodyStart, have);
    while (have < len) {
        ssize_t n = recv(fd, body + have, len - have, 0);
        if (n <= 0) {
            free(body);
            sendJsonError(fd, 400, "Bad Request", "body interrupted");
            return;
        }
        have += (size_t) n;
    }
    body[len] = '\0';
    cJSON *root = cJSON_Parse(body);
    free(body);
    cJSON *files = root ? cJSON_GetObjectItem(root, "files") : NULL;
    if (!cJSON_IsArray(files) || cJSON_GetArraySize(files) == 0) {
        cJSON_Delete(root);
        sendJsonError(fd, 400, "Bad Request", "files list required");
        return;
    }
    bool hasRuntime = false;
    int count = 0;
    cJSON *f;
    cJSON_ArrayForEach(f, files) {
        cJSON *path = cJSON_GetObjectItem(f, "path");
        cJSON *size = cJSON_GetObjectItem(f, "size");
        if (!cJSON_IsString(path) || !cJSON_IsNumber(size) || countSafeSegments(path->valuestring) < 1) {
            cJSON_Delete(root);
            sendJsonError(fd, 400, "Bad Request", "invalid file entry");
            return;
        }
        char full[PATH_MAX_LEN];
        snprintf(full, sizeof(full), "%s/%s", UPDATE_STAGING, path->valuestring);
        struct stat st;
        if (stat(full, &st) != 0 || !S_ISREG(st.st_mode) || (double) st.st_size != size->valuedouble) {
            char msg[PATH_MAX_LEN + 32];
            snprintf(msg, sizeof(msg), "missing or incomplete: %s", path->valuestring);
            cJSON_Delete(root);
            sendJsonError(fd, 409, "Conflict", msg);
            return;
        }
        if (strcmp(path->valuestring, ".tmp_update/runtime.sh") == 0) hasRuntime = true;
        count++;
    }
    cJSON_Delete(root);
    if (!hasRuntime) {
        sendJsonError(fd, 400, "Bad Request", "not a Telmi OS update");
        return;
    }
    char line[32];
    int n = snprintf(line, sizeof(line), "%d\n", count);
    if (!writeFileAtomic(UPDATE_READY, line, (size_t) n)) {
        sendJsonError(fd, 500, "Internal Server Error", "cannot mark update ready");
        return;
    }
    sync();
    sendOk(fd);
}

/* ------------------------------------------------------------------ request */

/* Reads the headers; keeps any body bytes already received in req->bodyStart. */
static bool readRequest(int fd, Request *req, char *buf, size_t bufSize) {
    size_t len = 0;
    char *end = NULL;
    while (len + 1 < bufSize) {
        ssize_t n = recv(fd, buf + len, bufSize - 1 - len, 0);
        if (n <= 0) return false;
        len += (size_t) n;
        buf[len] = '\0';
        if ((end = strstr(buf, "\r\n\r\n")) != NULL) break;
    }
    if (end == NULL) return false;

    memset(req, 0, sizeof(*req));
    req->contentLength = 0;
    req->bodyStart = end + 4;
    req->bodyStartLen = len - (size_t) (req->bodyStart - buf);
    *end = '\0';

    char target[1300];
    if (sscanf(buf, "%7s %1299s", req->method, target) != 2) return false;
    char *q = strchr(target, '?');
    if (q != NULL) {
        *q = '\0';
        snprintf(req->query, sizeof(req->query), "%s", q + 1);
    }
    if (strlen(target) >= sizeof(req->path)) return false;
    snprintf(req->path, sizeof(req->path), "%s", target);

    for (char *line = strstr(buf, "\r\n"); line != NULL; line = strstr(line, "\r\n")) {
        line += 2;
        if (strncasecmp(line, "Content-Length:", 15) == 0) {
            req->contentLength = strtol(line + 15, NULL, 10);
        } else if (strncasecmp(line, "X-Telmi-Token:", 14) == 0) {
            const char *v = line + 14;
            while (*v == ' ' || *v == '\t') v++;
            size_t l = strcspn(v, "\r\n");
            if (l >= sizeof(req->token)) l = sizeof(req->token) - 1;
            memcpy(req->token, v, l);
            req->token[l] = '\0';
        }
    }
    return true;
}

static void handleClient(int fd) {
    char buf[HEADER_MAX];
    Request req;
    if (!readRequest(fd, &req, buf, sizeof(buf))) {
        sendJsonError(fd, 400, "Bad Request", "malformed request");
        return;
    }

    if (strcmp(req.method, "GET") == 0 && strcmp(req.path, "/api/info") == 0) {
        handleInfo(fd);
        return;
    }
    if (strncmp(req.path, "/api/", 5) != 0) {
        sendJsonError(fd, 404, "Not Found", "not found");
        return;
    }
    if (!tokenEquals(req.token)) {
        sleep(1); /* slows down guessing the access code */
        sendJsonError(fd, 401, "Unauthorized", "bad access code");
        return;
    }

    if (strcmp(req.path, "/api/parameters") == 0 && strcmp(req.method, "GET") == 0) {
        handleGetParameters(fd);
    } else if (strcmp(req.path, "/api/parameters") == 0 && strcmp(req.method, "PUT") == 0) {
        handlePutParameters(fd, &req);
    } else if (strcmp(req.path, "/api/list") == 0 && strcmp(req.method, "GET") == 0) {
        handleList(fd, &req);
    } else if (strcmp(req.path, "/api/stories") == 0 && strcmp(req.method, "GET") == 0) {
        handleStories(fd);
    } else if (strcmp(req.path, "/api/name") == 0 && strcmp(req.method, "PUT") == 0) {
        handlePutName(fd, &req);
    } else if (strcmp(req.path, "/api/power") == 0 && strcmp(req.method, "PUT") == 0) {
        handlePower(fd, &req);
    } else if (strcmp(req.path, "/api/logs") == 0 && strcmp(req.method, "GET") == 0) {
        handleLogs(fd);
    } else if (strcmp(req.path, "/api/update") == 0 && strcmp(req.method, "DELETE") == 0) {
        handleUpdateClear(fd);
    } else if (strcmp(req.path, "/api/update/commit") == 0 && strcmp(req.method, "PUT") == 0) {
        handleUpdateCommit(fd, &req);
    } else if (strcmp(req.path, "/api/time") == 0 && strcmp(req.method, "PUT") == 0) {
        handlePutTime(fd, &req);
    } else if (strcmp(req.path, "/api/upload") == 0 && strcmp(req.method, "PUT") == 0) {
        handleUpload(fd, &req);
    } else if (strcmp(req.path, "/api/item") == 0 && strcmp(req.method, "DELETE") == 0) {
        handleDelete(fd, &req);
    } else {
        sendJsonError(fd, 404, "Not Found", "not found");
    }
}

int main(int argc, char *argv[]) {
    int port = argc > 1 ? atoi(argv[1]) : DEFAULT_PORT;
    if (port <= 0 || port > 65535) port = DEFAULT_PORT;

    signal(SIGPIPE, SIG_IGN);
    mkdirs(SD_ROOT "/Saves");
    loadOrCreateToken();

    int server = socket(AF_INET, SOCK_STREAM, 0);
    if (server < 0) {
        perror("socket");
        return EXIT_FAILURE;
    }
    int yes = 1;
    setsockopt(server, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof(yes));

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons((unsigned short) port);
    if (bind(server, (struct sockaddr *) &addr, sizeof(addr)) != 0 || listen(server, 4) != 0) {
        perror("bind/listen");
        close(server);
        return EXIT_FAILURE;
    }

    while (1) {
        int client = accept(server, NULL, NULL);
        if (client < 0) {
            if (errno == EINTR) continue;
            sleep(1);
            continue;
        }
        struct timeval tv = {SOCKET_TIMEOUT_S, 0};
        setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
        handleClient(client);
        shutdown(client, SHUT_WR);
        close(client);
    }
    return EXIT_SUCCESS;
}
