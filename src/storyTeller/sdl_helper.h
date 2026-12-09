#ifndef STORYTELLER_SDL_HELPER__
#define STORYTELLER_SDL_HELPER__

#include <ifaddrs.h>
#include <math.h>
#include <net/if.h>
#include <stdint.h>
#include <sys/socket.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

#include "SDL2/SDL.h"
#include "SDL2/SDL_image.h"
#include "SDL2/SDL_ttf.h"
#include "SDL2/SDL_gfx.h"

#include "system/device_model.h"
#include "system/display.h"
#include "utils/console_name.h"
#include "utils/str.h"

#include "./mp3_reader.h"
#include "./crypt_helpers.h"
#include "./logs_helper.h"
#include "./app_battery.h"
#include "./app_lock.h"
#include "./app_parameters.h"
#include "./app_volume.h"
#include "./app_brightness.h"

#define SYSTEM_RESOURCES "/mnt/SDCARD/.tmp_update/res/"

#define FALLBACK_FONT_REGULAR "/mnt/SDCARD/.tmp_update/res/Exo2-Regular.ttf"
#define FALLBACK_FONT_BOLD "/mnt/SDCARD/.tmp_update/res/Exo2-Bold.ttf"

#define SDL_ALIGN_LEFT 0
#define SDL_ALIGN_RIGHT 1
#define SDL_ALIGN_CENTER 2

static SDL_Window *window = NULL;
static SDL_Surface *screen = NULL;
static SDL_Surface *appSurface = NULL;
static SDL_Texture *texture = NULL;
static SDL_Renderer *renderer = NULL;

#define SURFACE_CACHE_SIZE 32

typedef struct {
    uint64_t hash;
    SDL_Surface *surface;
} surfaceCacheEntry;

static surfaceCacheEntry surfaceCache[SURFACE_CACHE_SIZE];

static TTF_Font *fontBold24;
static TTF_Font *fontBold20;
static TTF_Font *fontBold18;
static TTF_Font *fontRegular20;
static TTF_Font *fontRegular18;
static TTF_Font *fontRegular16;

static SDL_Color colorWhite = {255, 255, 255};
static SDL_Color colorWhite60 = {189, 186, 193};
static SDL_Color colorPurple = {37, 16, 58};
static SDL_Color colorOrange = {255, 181, 0};
static SDL_Color colorRed = {238, 45, 0};


static uint64_t video_surfaceCacheHash(const char *path, int width) {
    uint64_t hash = string_hash(path);
    uint32_t w = (uint32_t) width;
    for (int i = 0; i < 4; ++i) {
        hash ^= (uint8_t) ((w >> (8 * i)) & 0xff);
        hash *= 0x100000001b3ULL;
    }
    return hash;
}

SDL_Surface *video_findCacheSurface(uint64_t hash, const char *path) {
    int i = 0;
    while (i < SURFACE_CACHE_SIZE && surfaceCache[i].hash != hash) {
        ++i;
    }
    SDL_Surface *surface = NULL;
    if (i < SURFACE_CACHE_SIZE) {
        surfaceCacheEntry entry = surfaceCache[i];
        memmove(&surfaceCache[1], &surfaceCache[0], i * sizeof(surfaceCache[0]));
        surfaceCache[0] = entry;
        surface = entry.surface;
    }
    return surface;
}

void video_saveCacheSurface(uint64_t hash, const char *path, SDL_Surface *surface) {
    if (surfaceCache[SURFACE_CACHE_SIZE - 1].surface != NULL) {
        SDL_FreeSurface(surfaceCache[SURFACE_CACHE_SIZE - 1].surface);
    }
    memmove(&surfaceCache[1], &surfaceCache[0], (SURFACE_CACHE_SIZE - 1) * sizeof(surfaceCache[0]));
    surfaceCache[0].hash = hash;
    surfaceCache[0].surface = surface;
}

// Pictures sent over Wi-Fi replace files with the same names (an updated pack): the cache, keyed by path, would keep
// showing the previous pictures (episodes with the picture of another one) until the console restarts.
void video_clearCacheSurfaces(void) {
    for (int i = 0; i < SURFACE_CACHE_SIZE; i++) {
        if (surfaceCache[i].surface != NULL) {
            SDL_FreeSurface(surfaceCache[i].surface);
        }
        surfaceCache[i].surface = NULL;
        surfaceCache[i].hash = 0;
    }
}

SDL_Surface *video_loadAndCacheImage(char *imagePath) {
    uint64_t hash = string_hash(imagePath);
    SDL_Surface *image = video_findCacheSurface(hash, imagePath);
    if (image == NULL) {
        image = IMG_Load(imagePath);
        if (image != NULL) {
            video_saveCacheSurface(hash, imagePath, image);
        }
    }
    return image;
}

void video_screenBlack(void) {
    SDL_FillRect(appSurface, NULL, 0);
}

void video_drawRectangle(int x, int y, int width, int height, Uint8 r, Uint8 g, Uint8 b) {
    SDL_FillRect(appSurface, &(SDL_Rect) {x, y, width, height}, SDL_MapRGB(appSurface->format, r, g, b));
}

void video_screenAddImage(const char *dir, char *name, int x, int y, int width) {
    char imagePath[STR_MAX * 2];
    sprintf(imagePath, "%s%s", dir, name);
    uint64_t hash = video_surfaceCacheHash(imagePath, width);

    SDL_Surface *image = video_findCacheSurface(hash, imagePath);

    if (image != NULL) {
        SDL_BlitSurface(image, NULL, appSurface, &(SDL_Rect) {x, y});
        return;
    }

    image = IMG_Load(imagePath);

    if (image == NULL) {
        return;
    }

    if (width != image->w) {
        SDL_Surface *imageScaled = rotozoomSurface(image, 0.0, (double) width / (double) image->w, 1);
        if (imageScaled != NULL) {
            SDL_BlitSurface(imageScaled, NULL, appSurface, &(SDL_Rect) {x, y});
            video_saveCacheSurface(hash, imagePath, imageScaled);
        }
        SDL_FreeSurface(image);
    } else {
        SDL_BlitSurface(image, NULL, appSurface, &(SDL_Rect) {x, y});
        video_saveCacheSurface(hash, imagePath, image);
    }
}

void video_screenWriteFont(const char *text, TTF_Font *font, SDL_Color color, int x, int y, int align) {
    SDL_Surface *sdlText = TTF_RenderUTF8_Blended(font, text, color);
    if (sdlText != NULL) {
        // SDL_ALIGN_LEFT is 0: no division by it
        int dx = align == SDL_ALIGN_LEFT ? 0 : sdlText->w / align;
        SDL_BlitSurface(sdlText, NULL, appSurface, &(SDL_Rect) {x - dx, y});
        SDL_FreeSurface(sdlText);
    }
}

int video_textWidth(const char *text, TTF_Font *font) {
    int w = 0, h = 0;
    if (text == NULL || TTF_SizeUTF8(font, text, &w, &h) != 0) {
        return 0;
    }
    return w;
}

// text shortened with "…" to fit maxWidth, cut between UTF-8 characters
void video_fitText(const char *text, TTF_Font *font, int maxWidth, char *out, size_t outSize) {
    snprintf(out, outSize, "%s", text != NULL ? text : "");
    if (video_textWidth(out, font) <= maxWidth) {
        return;
    }
    char candidate[STR_MAX * 2];
    size_t len = strlen(out);
    while (len > 0) {
        len--;
        while (len > 0 && ((unsigned char) out[len] & 0xC0) == 0x80) {
            len--;
        }
        out[len] = '\0';
        snprintf(candidate, sizeof(candidate), "%s\xE2\x80\xA6", out);
        if (video_textWidth(candidate, font) <= maxWidth) {
            snprintf(out, outSize, "%s", candidate);
            return;
        }
    }
}

// short label in an orange pill with a purple border (season of a pack: "S01", "2026 E")
void video_drawPill(const char *text, TTF_Font *font, int x, int y) {
    if (text == NULL || text[0] == '\0') {
        return;
    }
    int padX = 8, padY = 2, w = video_textWidth(text, font) + 2 * padX, h = TTF_FontHeight(font) + 2 * padY;
    video_drawRectangle(x, y, w, h, 37, 16, 58);
    video_drawRectangle(x + 2, y + 2, w - 4, h - 4, 255, 181, 0);
    video_screenWriteFont(text, font, colorPurple, x + padX, y + padY, SDL_ALIGN_LEFT);
}

// height of the pill drawn by video_drawPill
int video_pillHeight(TTF_Font *font) {
    return TTF_FontHeight(font) + 4;
}

// ---- Status bar, left of the battery. Drawn on `screen` after the app's picture, so it is always fresh.
// Items by usefulness; when they don't all fit, the least useful ones are left out:
//   charging > receiving from Telmi Sync > sleep timer > time left today > volume (or headphones)
//   > console's name (shortened first) > Wi-Fi > clock
// Shown from right to left: charging, volume, Wi-Fi, receiving, sleep timer, time left, name, clock.

#define STATUS_CHARGING_FLAG "/tmp/.charging"          // written by batmon
#define STATUS_RECEIVING_FLAG "/tmp/.telmiRemoteReceiving" // touched by telmiRemote for each file received
#define STATUS_RECEIVING_SECONDS 60
#define STATUS_WIFI_NONE (-1)                 // no Wi-Fi on this console, or no network set up
#define STATUS_WIFI_OFF 0
#define STATUS_WIFI_SEARCH 1                  // switched on, not connected yet
#define STATUS_WIFI_ON 2                      // connected (has an address)
#define STATUS_RIGHT 529                      // the battery and its percentage start at 531
#define STATUS_LEFT 330                       // room left of it for the podcast folder title

// Set by the main program (the modules come after this file): -1 = nothing to show.
static int (*video_statusSleepSeconds)(void) = NULL;  // sleep timer
static int (*video_statusLimitSeconds)(void) = NULL;  // listening time left today
static bool (*video_statusHeadphones)(void) = NULL;   // headphones plugged in

typedef struct {
    int battery;
    bool charging;
    bool receiving;
    int sleepMinutes;
    int limitMinutes;
    int volume;      // 0 = muted, 1 to 3 waves
    bool headphones;
    int wifi;
    char name[CONSOLE_NAME_MAX + 8];
    char clock[8];
} VideoStatus;

static VideoStatus video_statusShown;
static bool video_statusShownValid = false;

// Name given in Telmi Sync, read again every 10 s so a rename over Wi-Fi shows up without a restart.
static const char *video_getConsoleName(void) {
    static char name[CONSOLE_NAME_MAX + 8] = "Telmi";
    static long int lastRead = -100;
    long int now = get_time();
    if (now - lastRead >= 10 || now < lastRead) {
        lastRead = now;
        consoleName_read(name, sizeof(name));
    }
    return name;
}

static bool video_fileNotEmpty(const char *path) {
    struct stat st;
    return stat(path, &st) == 0 && st.st_size > 0;
}

static int video_wifiState(void) {
    static long int lastRead = -100;
    static int state = STATUS_WIFI_NONE;
    long int now = get_time();
    if (now - lastRead < 5 && now >= lastRead) {
        return state;
    }
    lastRead = now;
    if (DEVICE_ID == MIYOO283 || (!video_fileNotEmpty("/mnt/SDCARD/Saves/wifi.conf") && !video_fileNotEmpty("/appconfigs/wpa_supplicant.conf"))) {
        state = STATUS_WIFI_NONE;
        return state;
    }
    state = STATUS_WIFI_OFF;
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list) == 0) {
        for (struct ifaddrs *a = list; a != NULL; a = a->ifa_next) {
            if (a->ifa_name == NULL || strcmp(a->ifa_name, "wlan0") != 0) {
                continue;
            }
            if (a->ifa_addr != NULL && a->ifa_addr->sa_family == AF_INET) {
                state = STATUS_WIFI_ON;
            } else if ((a->ifa_flags & IFF_UP) && state == STATUS_WIFI_OFF) {
                state = STATUS_WIFI_SEARCH;
            }
        }
        freeifaddrs(list);
    }
    return state;
}

// 0 = muted, 1 to 3 = waves, compared with the highest volume allowed.
static int video_volumeLevel(void) {
    int volume = app_volume_getCurrent(), max = parameters_getAudioVolumeMax();
    if (volume <= 0) {
        return 0;
    }
    if (max <= 0) {
        max = 20;
    }
    int level = (volume * 3 + max - 1) / max;
    return level < 1 ? 1 : (level > 3 ? 3 : level);
}

static int video_secondsToMinutes(int seconds) {
    return seconds < 0 ? -1 : (seconds + 59) / 60;
}

static void video_statusRead(VideoStatus *st) {
    memset(st, 0, sizeof(*st));
    struct stat fs;
    st->battery = app_battery_getPercentage();
    st->charging = stat(STATUS_CHARGING_FLAG, &fs) == 0;
    st->receiving = stat(STATUS_RECEIVING_FLAG, &fs) == 0 && time(NULL) - fs.st_mtime < STATUS_RECEIVING_SECONDS && time(NULL) >= fs.st_mtime;
    st->sleepMinutes = video_secondsToMinutes(video_statusSleepSeconds != NULL ? video_statusSleepSeconds() : -1);
    st->limitMinutes = video_secondsToMinutes(video_statusLimitSeconds != NULL ? video_statusLimitSeconds() : -1);
    st->volume = video_volumeLevel();
    st->headphones = video_statusHeadphones != NULL && video_statusHeadphones();
    st->wifi = video_wifiState();
    snprintf(st->name, sizeof(st->name), "%s", video_getConsoleName());
    if (parameters_clockTrusted()) {
        time_t now = time(NULL);
        struct tm local;
        localtime_r(&now, &local);
        strftime(st->clock, sizeof(st->clock), "%H:%M", &local);
    }
}

// True when the status shown is out of date (a minute passed, Wi-Fi connected...): the main loop redraws then.
bool video_statusChanged(void) {
    if (!video_statusShownValid) {
        return false;
    }
    VideoStatus now;
    video_statusRead(&now);
    return memcmp(&now, &video_statusShown, sizeof(now)) != 0;
}

static void video_statusImage(const char *name, int x) {
    char path[STR_MAX];
    snprintf(path, sizeof(path), "%s%s", SYSTEM_RESOURCES, name);
    SDL_Surface *image = video_loadAndCacheImage(path);
    if (image != NULL) {
        SDL_BlitSurface(image, NULL, screen, &(SDL_Rect) {x, 2});
    }
}

static void video_statusText(const char *text, SDL_Color color, int x, int y) {
    SDL_Surface *surface = TTF_RenderUTF8_Blended(fontRegular16, text, color);
    if (surface != NULL) {
        SDL_BlitSurface(surface, NULL, screen, &(SDL_Rect) {x, y});
        SDL_FreeSurface(surface);
    }
}

static void video_formatMinutes(int minutes, char *out, size_t size) {
    if (minutes >= 60) {
        snprintf(out, size, "%dh%02d", minutes / 60, minutes % 60);
    } else {
        snprintf(out, size, "%d min", minutes);
    }
}

#define STATUS_ITEM_CHARGING 0
#define STATUS_ITEM_RECEIVING 1
#define STATUS_ITEM_SLEEP 2
#define STATUS_ITEM_LIMIT 3
#define STATUS_ITEM_VOLUME 4
#define STATUS_ITEM_NAME 5
#define STATUS_ITEM_WIFI 6
#define STATUS_ITEM_CLOCK 7
#define STATUS_ITEMS 8

void video_showStatus(void) {
    VideoStatus st;
    video_statusRead(&st);
    video_statusShown = st;
    video_statusShownValid = true;

    // battery, as before
    const char *battery = "storytellerBatteryFull.png";
    SDL_Color colorBattery = colorWhite60;
    if (st.battery < 6) {
        battery = "storytellerBatteryEmpty.png";
        colorBattery = colorRed;
    } else if (st.battery < 20) {
        battery = "storytellerBatteryLow.png";
        colorBattery = colorOrange;
    } else if (st.battery < 60) {
        battery = "storytellerBatteryMedium.png";
    }
    video_statusImage(battery, 531);
    char percent[8];
    snprintf(percent, sizeof(percent), "%i%%", st.battery);
    video_statusText(percent, colorBattery, 555 - video_textWidth(percent, fontRegular16) / 2, 2);

    // what each item needs (0 = nothing to show), by priority
    char sleepText[16] = "", limitText[16] = "";
    if (st.sleepMinutes > 0) {
        video_formatMinutes(st.sleepMinutes, sleepText, sizeof(sleepText));
    }
    if (st.limitMinutes > 0) {
        video_formatMinutes(st.limitMinutes, limitText, sizeof(limitText));
    }
    int nameFull = video_textWidth(st.name, fontRegular16);
    int need[STATUS_ITEMS] = {0};
    need[STATUS_ITEM_CHARGING] = st.charging ? 13 + 4 : 0;
    need[STATUS_ITEM_RECEIVING] = st.receiving ? 22 + 8 : 0;
    need[STATUS_ITEM_SLEEP] = sleepText[0] ? 18 + 3 + video_textWidth(sleepText, fontRegular16) + 10 : 0;
    need[STATUS_ITEM_LIMIT] = limitText[0] ? 16 + 3 + video_textWidth(limitText, fontRegular16) + 10 : 0;
    need[STATUS_ITEM_VOLUME] = 22 + 8;
    need[STATUS_ITEM_NAME] = nameFull > 0 ? 14 + 4 + (nameFull < 40 ? nameFull : 40) + 10 : 0;
    need[STATUS_ITEM_WIFI] = st.wifi != STATUS_WIFI_NONE ? 22 + 10 : 0;
    need[STATUS_ITEM_CLOCK] = st.clock[0] ? video_textWidth(st.clock, fontRegular16) + 12 : 0;

    bool shown[STATUS_ITEMS] = {false};
    int room = STATUS_RIGHT - STATUS_LEFT;
    for (int i = 0; i < STATUS_ITEMS; i++) {
        if (need[i] > 0 && need[i] <= room) {
            shown[i] = true;
            room -= need[i];
        }
    }
    // the name takes what is left, up to its full width
    int nameWidth = 0;
    char name[64] = "";
    if (shown[STATUS_ITEM_NAME]) {
        nameWidth = nameFull < 40 ? nameFull : 40;
        int extra = room < 0 ? 0 : room;
        nameWidth += extra;
        if (nameWidth > 100) {
            nameWidth = 100;
        }
        if (nameWidth > nameFull) {
            nameWidth = nameFull;
        }
        video_fitText(st.name, fontRegular16, nameWidth, name, sizeof(name));
        nameWidth = video_textWidth(name, fontRegular16);
    }

    // draw from right to left
    int x = STATUS_RIGHT;
    if (shown[STATUS_ITEM_CHARGING]) {
        x -= 13;
        video_statusImage("statusCharging.png", x);
        x -= 4;
    }
    if (shown[STATUS_ITEM_VOLUME]) {
        char icon[32];
        if (st.headphones) {
            snprintf(icon, sizeof(icon), "statusHeadphones%d.png", st.volume > 0 ? 1 : 0);
        } else {
            snprintf(icon, sizeof(icon), "statusVolume%d.png", st.volume);
        }
        x -= 22;
        video_statusImage(icon, x);
        x -= 8;
    }
    if (shown[STATUS_ITEM_WIFI]) {
        x -= 22;
        video_statusImage(st.wifi == STATUS_WIFI_ON ? "statusWifiOn.png" : (st.wifi == STATUS_WIFI_SEARCH ? "statusWifiSearch.png" : "statusWifiOff.png"), x);
        x -= 10;
    }
    if (shown[STATUS_ITEM_RECEIVING]) {
        x -= 22;
        video_statusImage("statusReceiving.png", x);
        x -= 8;
    }
    if (shown[STATUS_ITEM_SLEEP]) {
        x -= video_textWidth(sleepText, fontRegular16);
        video_statusText(sleepText, colorWhite60, x, 2);
        x -= 3 + 18;
        video_statusImage("statusSleep.png", x);
        x -= 10;
    }
    if (shown[STATUS_ITEM_LIMIT]) {
        x -= video_textWidth(limitText, fontRegular16);
        video_statusText(limitText, st.limitMinutes <= 5 ? colorOrange : colorWhite60, x, 2);
        x -= 3 + 16;
        video_statusImage("statusLimit.png", x);
        x -= 10;
    }
    if (shown[STATUS_ITEM_NAME] && nameWidth > 0) {
        x -= nameWidth;
        video_statusText(name, colorWhite60, x, 2);
        x -= 4 + 14;
        video_statusImage("statusConsole.png", x);
        x -= 10;
    }
    if (shown[STATUS_ITEM_CLOCK]) {
        x -= video_textWidth(st.clock, fontRegular16);
        video_statusText(st.clock, colorWhite, x, 2);
    }
}

void video_showRam(void) {
    long totalKb = 0;
    long availableKb = 0;
    FILE *file = fopen("/proc/meminfo", "r");
    if (file != NULL) {
        char line[128];
        while (fgets(line, sizeof(line), file) != NULL) {
            if (strncmp(line, "MemTotal:", 9) == 0) {
                sscanf(line, "MemTotal: %ld kB", &totalKb);
            } else if (strncmp(line, "MemAvailable:", 13) == 0) {
                sscanf(line, "MemAvailable: %ld kB", &availableKb);
            }
        }
        fclose(file);
    }
    long usedKb = totalKb - availableKb;

    char ramText[64];
    sprintf(ramText, "RAM : %ld Ko utilisés, %ld Ko total", usedKb, totalKb);
    video_screenWriteFont(ramText, fontRegular16, colorWhite60, 380, 2, SDL_ALIGN_RIGHT);
}

void video_showBar(void) {
    int height, heightMax;
    char imageName[32];
    if(app_brightness_isShowed()) {
        height = app_brightness_getCurrent() * 350 / parameters_getSystemScreenBrightnessMax();
        heightMax = parameters_getScreenBrightnessMax() * 350 / parameters_getSystemScreenBrightnessMax();
        sprintf(imageName, "%s", "storytellerBrightnessBar.png");
    } else if (app_volume_isShowed()) {
        height = app_volume_getCurrent() * 350 / parameters_getSystemAudioVolumeMax();
        heightMax = parameters_getAudioVolumeMax() * 350 / parameters_getSystemAudioVolumeMax();
        sprintf(imageName, "%s", "storytellerVolumeBar.png");
    } else {
        return;
    }

    SDL_FillRect(screen, &(SDL_Rect) {19, 47, 26, 350}, SDL_MapRGB(screen->format, 0, 0, 0));
    SDL_FillRect(screen, &(SDL_Rect) {19, 397 - height, 26, height}, SDL_MapRGB(screen->format, 255, 186, 0));
    if(heightMax < 350) {
        SDL_FillRect(screen, &(SDL_Rect) {19, 397 - heightMax, 26, 2}, SDL_MapRGB(screen->format, 238, 45, 0));
    }

    char imagePath[STR_MAX * 2];
    sprintf(imagePath, "%s%s", SYSTEM_RESOURCES, imageName);
    SDL_Surface *image = video_loadAndCacheImage(imagePath);
    SDL_BlitSurface(image, NULL, screen, NULL);
}

void video_showAppLock(void) {
    if (!applock_isLocked() && !applock_isRecentlyUnlocked()) {
        return;
    }
    char imagePath[STR_MAX * 2];
    sprintf(imagePath, "%s%s", SYSTEM_RESOURCES, applock_isLocked() ? "storytellerLock.png" : "storytellerUnlock.png");
    SDL_Surface *image = video_loadAndCacheImage(imagePath);
    SDL_BlitSurface(image, NULL, screen, NULL);
}

// Set by the main loop: why the console is locked (0 = not locked)
#define LOCK_REASON_REMOTE 1 // parents, from Telmi Sync
#define LOCK_REASON_HOURS 2  // lock hours (bedtime)
#define LOCK_REASON_LIMIT 3  // daily listening limit reached
static bool video_remoteLocked = false;
static int video_lockReason = 0;
static char video_lockUntil[16] = {'\0'}; // "7:30", end of the lock hours

// Short message at the bottom of the screen (battery, time left...), until video_messageEnd (get_time()).
static char video_message[96] = {'\0'};
static long int video_messageEnd = 0;

void video_setMessage(const char *message, int seconds) {
    snprintf(video_message, sizeof(video_message), "%s", message);
    video_messageEnd = get_time() + seconds;
}

// True when the message just appeared or disappeared (screen to refresh).
bool video_messageChanged(void) {
    static bool shown = false;
    bool show = video_message[0] != '\0' && get_time() < video_messageEnd;
    bool changed = show != shown;
    shown = show;
    return changed;
}

static void video_showMessage(void) {
    if (video_message[0] == '\0' || get_time() >= video_messageEnd) {
        return;
    }
    SDL_FillRect(screen, &(SDL_Rect) {40, 410, 560, 48}, SDL_MapRGB(screen->format, 37, 16, 58));
    SDL_FillRect(screen, &(SDL_Rect) {40, 410, 560, 3}, SDL_MapRGB(screen->format, 255, 181, 0));
    SDL_Surface *text = TTF_RenderUTF8_Blended(fontBold20, video_message, colorWhite);
    if (text != NULL) {
        SDL_BlitSurface(text, NULL, screen, &(SDL_Rect) {320 - text->w / 2, 422});
        SDL_FreeSurface(text);
    }
}

static void video_screenText(const char *text, TTF_Font *font, SDL_Color color, int y) {
    SDL_Surface *surface = TTF_RenderUTF8_Blended(font, text, color);
    if (surface != NULL) {
        SDL_BlitSurface(surface, NULL, screen, &(SDL_Rect) {320 - surface->w / 2, y});
        SDL_FreeSurface(surface);
    }
}

void video_showRemoteLock(void) {
    if (!video_remoteLocked) {
        return;
    }
    SDL_Color amber = {201, 138, 0}, dim = {167, 150, 196};
    if (video_lockReason == LOCK_REASON_HOURS || video_lockReason == LOCK_REASON_LIMIT) {
        // calm night screen: a moon, no red padlock
        SDL_FillRect(screen, NULL, SDL_MapRGB(screen->format, 18, 8, 33));
        char imagePath[STR_MAX * 2];
        sprintf(imagePath, "%s%s", SYSTEM_RESOURCES, "storytellerMoon.png");
        SDL_Surface *moon = video_loadAndCacheImage(imagePath);
        if (moon != NULL) {
            SDL_BlitScaled(moon, NULL, screen, &(SDL_Rect) {245, 70, 150, 150});
        }
        if (video_lockReason == LOCK_REASON_HOURS) {
            video_screenText("C'est l'heure de dormir", fontBold24, (SDL_Color) {224, 214, 238}, 250);
            if (video_lockUntil[0] != '\0') {
                char line[64];
                snprintf(line, sizeof(line), "Le dragon se réveille à %s", video_lockUntil);
                video_screenText(line, fontRegular20, amber, 292);
            }
            video_screenText("Bonne nuit", fontRegular18, dim, 340);
            video_screenText("A : la veilleuse", fontRegular16, dim, 440);
        } else {
            video_screenText("Le dragon se repose", fontBold24, (SDL_Color) {224, 214, 238}, 250);
            video_screenText("Fini pour aujourd'hui, à demain !", fontRegular20, amber, 292);
            video_screenText("A : la veilleuse", fontRegular16, dim, 440);
        }
        return;
    }
    SDL_FillRect(screen, NULL, SDL_MapRGB(screen->format, 37, 16, 58));
    video_screenText("Console en pause", fontBold24, colorOrange, 190);
    video_screenText("Tes parents l'ont mise en pause", fontRegular20, colorWhite, 240);
}

// Drawn over everything (quick menu), NULL when nothing to draw.
static void (*video_overlayHook)(void) = NULL;

void video_applyToVideo(void) {
    // video_showRam();
    SDL_BlitSurface(appSurface, NULL, screen, NULL);
    video_showStatus(); // battery and status, on top of the app's picture
    video_showAppLock();
    video_showBar();
    video_showRemoteLock();
    if (video_remoteLocked) {
        consoleName_drawPill(screen, fontBold20, true); // the lock screens cover the status bar
    }
    if (video_overlayHook != NULL) {
        video_overlayHook();
    }
    video_showMessage();

    SDL_RenderClear(renderer);
    SDL_UpdateTexture(texture, NULL, screen->pixels, screen->pitch);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);
}

void video_displayImage(const char *dir, char *name) {
    char imagePath[STR_MAX * 2];
    sprintf(imagePath, "%s%s", dir, name);

    SDL_Surface *image = video_loadAndCacheImage(imagePath);

    SDL_FillRect(appSurface, NULL, 0);
    if (image != NULL) {
        SDL_BlitSurface(
                image,
                NULL,
                appSurface,
                &(SDL_Rect) {(appSurface->w - image->w) / 2, (appSurface->h - image->h) / 2}
        );
    }
    video_applyToVideo();
}

void video_displayBlackScreen(void) {
    video_screenBlack();
    video_applyToVideo();
}

void video_audio_init(void) {
    SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_ES);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 2);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 0);
    IMG_Init(IMG_INIT_PNG);
    TTF_Init();
    mp3_reader_init();

    window = SDL_CreateWindow("main", 0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT, SDL_WINDOW_SHOWN);
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    screen = SDL_CreateRGBSurface(0, 640, 480, 32, 0, 0, 0, 0);
    appSurface = SDL_CreateRGBSurface(0, screen->w, screen->h, 32, 0, 0, 0, 0);
    texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, screen->w, screen->h);

    fontBold24 = TTF_OpenFont(FALLBACK_FONT_BOLD, 24);
    fontBold20 = TTF_OpenFont(FALLBACK_FONT_BOLD, 20);
    fontBold18 = TTF_OpenFont(FALLBACK_FONT_BOLD, 18);
    fontRegular20 = TTF_OpenFont(FALLBACK_FONT_REGULAR, 20);
    fontRegular18 = TTF_OpenFont(FALLBACK_FONT_REGULAR, 18);
    fontRegular16 = TTF_OpenFont(FALLBACK_FONT_REGULAR, 16);
}


void video_audio_quit(void) {
    TTF_Quit();

    mp3_reader_quit();

    SDL_FreeSurface(appSurface);
    SDL_FreeSurface(screen);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
}

#endif // STORYTELLER_SDL_HELPER__