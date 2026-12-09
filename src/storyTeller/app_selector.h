#ifndef STORYTELLER_APP_SELECTOR__
#define STORYTELLER_APP_SELECTOR__

#include "system/display.h"
#include <stdio.h>

#define APP_COUNT 5
#define APP_STORIES 0
#define APP_MUSIC 1
#define APP_NIGHTMODE 2
#define APP_RESUME 3     // last story and favorites
#define APP_NIGHTLIGHT 4 // night light: dim moon and soft sounds

#define SYSTEM_RESOURCES "/mnt/SDCARD/.tmp_update/res/"
#define APP_SAVEFILE "/mnt/SDCARD/Saves/.storytellerState"

#include "./sdl_helper.h"
#include "./music_player.h"
#include "./stories_reader.h"
#include "./night_light.h"
#include "./app_stats.h"

// cards of the start menu (4:3, a pictogram in the top left corner of each) and their names
static char appImages[APP_COUNT][32] = {"menuStories.png", "menuMusic.png", "menuNightMode.png", "menuResume.png", "menuNightLight.png"};
static const char *appNames[APP_COUNT] = {"Histoires", "Musique", "Mode nuit", "Reprendre", "Veilleuse"};
// order of the menus with left / right
static const int appOrder[APP_COUNT] = {APP_RESUME, APP_STORIES, APP_MUSIC, APP_NIGHTMODE, APP_NIGHTLIGHT};

static int appIndex = 0;
static bool appOpened = false;

int app_validAppIndex(int currentAppIndex, int direction) {
    int position = 0;
    for (int i = 0; i < APP_COUNT; i++) {
        if (appOrder[i] == currentAppIndex) {
            position = i;
        }
    }
    for (int step = 0; step < APP_COUNT; step++) {
        position = ((position + direction) % APP_COUNT + APP_COUNT) % APP_COUNT;
        if (!(appOrder[position] == APP_NIGHTMODE && parameters_getStoryDisableNightMode())) {
            return appOrder[position];
        }
    }
    return APP_STORIES;
}

// numbers shown under the menus, counted once (again after content arrives over Wi-Fi)
static int appStoriesCount = -1, appTracksCount = -1;

static void app_countContent(void) {
    if (appStoriesCount < 0) {
        appStoriesCount = 0;
        DIR *d = opendir(STORIES_RESOURCES);
        if (d != NULL) {
            struct dirent *e;
            while ((e = readdir(d)) != NULL) {
                if (stories_isStoryDir(e)) {
                    appStoriesCount++;
                }
            }
            closedir(d);
        }
    }
    if (appTracksCount < 0) {
        appTracksCount = 0;
        DIR *d = opendir(MUSICPLAYER_RESOURCES);
        if (d != NULL) {
            struct dirent *e;
            while ((e = readdir(d)) != NULL) {
                if (musicplayer_isTrackFile(e)) {
                    appTracksCount++;
                }
            }
            closedir(d);
        }
    }
}

// the story "Reprendre" starts with (Saves/.lastStory), "" when none or no longer on the card
static void app_lastStory(char *dir, size_t size, char *title, size_t titleSize) {
    dir[0] = '\0';
    title[0] = '\0';
    FILE *fp = fopen(LIBRARY_LAST_STORY_PATH, "r");
    if (fp == NULL) {
        return;
    }
    if (fgets(dir, (int) size, fp) != NULL) {
        dir[strcspn(dir, "\r\n")] = '\0';
    }
    fclose(fp);
    char path[STR_MAX * 2];
    snprintf(path, sizeof(path), "%s%s/metadata.json", STORIES_RESOURCES, dir);
    cJSON *metadata = json_load(path);
    if (metadata == NULL) {
        dir[0] = '\0';
        return;
    }
    cJSON *t = cJSON_GetObjectItem(metadata, "title"), *label = cJSON_GetObjectItem(metadata, "seasonLabel");
    snprintf(title, titleSize, "%s%s%s", cJSON_IsString(t) ? t->valuestring : "",
             cJSON_IsString(label) && label->valuestring[0] ? " · " : "", cJSON_IsString(label) ? label->valuestring : "");
    cJSON_Delete(metadata);
}

// one card of the menu carousel (app: index of the app), drawn width w at (x, y)
static void app_drawCard(int app, int x, int y, int w, bool current, const char *lastStoryDir) {
    int h = w * 3 / 4;
    if (current) {
        video_drawRectangle(x - 6, y - 6, w + 12, h + 12, 255, 181, 0);
    }
    video_drawRectangle(x, y, w, h, 37, 16, 58);
    if (app == APP_RESUME && lastStoryDir[0] != '\0') {
        // the story itself rather than a drawing, with the "resume" sign
        char storyPath[STR_MAX * 2];
        snprintf(storyPath, sizeof(storyPath), "%s%s/", STORIES_RESOURCES, lastStoryDir);
        video_screenAddImage(storyPath, "title.png", x, y, w);
        int size = w >= 300 ? 56 : 32;
        video_screenAddImage(SYSTEM_RESOURCES, "storytellerResumeStory.png", x + 8, y + 8, size);
    } else {
        video_screenAddImage(SYSTEM_RESOURCES, appImages[app], x, y, w);
    }
}

// Start menu: a carousel like the stories (the menu chosen big in the middle, the others on the sides), its name
// and what it holds under it, dots for the position, and the listening time left today when there is a limit.
void app_refreshScreen(void) {
    app_countContent();
    char lastDir[STR_MAX], lastTitle[STR_MAX];
    app_lastStory(lastDir, sizeof(lastDir), lastTitle, sizeof(lastTitle));

    video_drawRectangle(0, 0, 640, 480, 37, 16, 58);
    int w = 360, h = w * 3 / 4, x = (640 - w) / 2, y = 44;
    int sw = 180, sh = sw * 3 / 4, sy = y + (h - sh) / 2;
    app_drawCard(app_validAppIndex(appIndex, -1), x - 14 - sw, sy, sw, false, lastDir);
    app_drawCard(app_validAppIndex(appIndex, 1), x + w + 14, sy, sw, false, lastDir);
    app_drawCard(appIndex, x, y, w, true, lastDir);

    video_screenWriteFont(appNames[appIndex], fontBold24, colorWhite, 320, y + h + 16, SDL_ALIGN_CENTER);
    char info[STR_MAX], line[STR_MAX];
    switch (appIndex) {
        case APP_RESUME:
            snprintf(info, sizeof(info), "%s", lastTitle[0] ? lastTitle : "Dernière histoire et favoris");
            break;
        case APP_STORIES:
            snprintf(info, sizeof(info), "%i histoire%s", appStoriesCount, appStoriesCount > 1 ? "s" : "");
            break;
        case APP_MUSIC:
            snprintf(info, sizeof(info), "%i morceau%s", appTracksCount, appTracksCount > 1 ? "x" : "");
            break;
        case APP_NIGHTMODE:
            snprintf(info, sizeof(info), "Des histoires pour s'endormir, écran éteint");
            break;
        default:
            snprintf(info, sizeof(info), "Lumière douce et sons calmes");
            break;
    }
    video_fitText(info, fontRegular18, 600, line, sizeof(line));
    video_screenWriteFont(line, fontRegular18, colorWhite60, 320, y + h + 50, SDL_ALIGN_CENTER);

    // position: one dot per menu shown (the night mode can be hidden)
    int shown = 0, position = 0;
    for (int i = 0; i < APP_COUNT; i++) {
        if (appOrder[i] == APP_NIGHTMODE && parameters_getStoryDisableNightMode()) {
            continue;
        }
        if (appOrder[i] == appIndex) {
            position = shown;
        }
        shown++;
    }
    int dx = 320 - (shown * 22) / 2;
    for (int i = 0; i < shown; i++) {
        if (i == position) {
            video_drawRectangle(dx + i * 22, 448, 12, 12, 255, 181, 0);
        } else {
            video_drawRectangle(dx + i * 22 + 2, 450, 8, 8, 110, 90, 130);
        }
    }

    int left = stats_dailyLimitRemaining();
    if (left > 0) {
        char limit[64];
        sprintf(limit, "Encore %i min aujourd'hui", (left + 59) / 60);
        video_screenWriteFont(limit, fontRegular16, colorWhite60, 16, 10, SDL_ALIGN_LEFT);
    }

    video_applyToVideo();
    display_setScreen(true);
    autosleep_unlock(parameters_getScreenOnInactivityTime(), parameters_getScreenOffInactivityTime());
}

void app_update(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_update();
                break;
            case APP_MUSIC:
                musicplayer_update();
                break;
            case APP_NIGHTLIGHT:
                nightlight_update();
                break;
            default:
                break;
        }
    }
}

void app_forceRefreshScreen(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_forceRefreshScreen();
                break;
            case APP_MUSIC:
                musicplayer_forceRefreshScreen();
                break;
            case APP_NIGHTLIGHT:
                nightlight_forceRefreshScreen();
                break;
            default:
                break;
        }
    } else {
        app_refreshScreen();
    }
}

void app_menu(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_menu();
                break;
            case APP_MUSIC:
                musicplayer_menu();
                break;
            default:
                break;
        }
    }
}

void app_previous(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_previous();
                break;
            case APP_MUSIC:
                musicplayer_previous();
                break;
            case APP_NIGHTLIGHT:
                nightlight_previous();
                break;
            default:
                break;
        }
    } else {
        appIndex = app_validAppIndex(appIndex, -1);
        app_refreshScreen();
    }
}

void app_next(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_next();
                break;
            case APP_MUSIC:
                musicplayer_next();
                break;
            case APP_NIGHTLIGHT:
                nightlight_next();
                break;
            default:
                break;
        }
    } else {
        appIndex = app_validAppIndex(appIndex, 1);
        app_refreshScreen();
    }
}

void app_up(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_up();
                break;
            case APP_MUSIC:
                musicplayer_up();
                break;
            case APP_NIGHTLIGHT:
                nightlight_up();
                break;
            default:
                break;
        }
    }
}

void app_down(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_down();
                break;
            case APP_MUSIC:
                musicplayer_down();
                break;
            case APP_NIGHTLIGHT:
                nightlight_down();
                break;
            default:
                break;
        }
    }
}

void app_pause(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_pause();
                break;
            case APP_MUSIC:
                musicplayer_pause();
                break;
            case APP_NIGHTLIGHT:
                nightlight_ok();
                break;
            default:
                break;
        }
    }
}

// SELECT: favorites in the stories lists, play / pause elsewhere
void app_select(void) {
    if (appOpened && (appIndex == APP_STORIES || appIndex == APP_RESUME)) {
        stories_select();
    } else {
        app_pause();
    }
}

void app_ok(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_ok();
                break;
            case APP_MUSIC:
                musicplayer_ok();
                break;
            case APP_NIGHTLIGHT:
                nightlight_ok();
                break;
            default:
                break;
        }
    } else {
        appOpened = true;
        switch (appIndex) {
            case APP_STORIES:
                stories_initAll();
                break;
            case APP_RESUME:
                stories_initResume();
                break;
            case APP_NIGHTLIGHT:
                nightlight_init();
                break;
            case APP_MUSIC:
                musicplayer_init();
                break;
            case APP_NIGHTMODE:
                stories_initNightMode();
                break;
            default:
                break;
        }
    }
}

void app_home(void) {
    if (appOpened) {
        bool appHome = true;
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                appHome = stories_home();
                break;
            case APP_MUSIC:
                appHome = musicplayer_home();
                break;
            case APP_NIGHTLIGHT:
                appHome = nightlight_home();
                break;
            default:
                break;
        }
        if (appHome) {
            appOpened = false;
            app_refreshScreen();
        }
    }
}

void app_save(void) {
    if (appOpened) {
        switch (appIndex) {
            case APP_STORIES:
            case APP_NIGHTMODE:
            case APP_RESUME:
                stories_save();
                break;
            case APP_MUSIC:
                musicplayer_save();
                break;
            default:
                break;
        }
    }
}

// The night light is open: the bedtime lock and the daily limit don't apply to it.
bool app_isNightLight(void) {
    return appOpened && appIndex == APP_NIGHTLIGHT;
}

// From the bedtime / daily limit lock screen (button A): straight to the night light.
void app_openNightLight(void) {
    if (app_isNightLight()) {
        return;
    }
    app_save();
    appIndex = APP_NIGHTLIGHT;
    appOpened = true;
    nightlight_init();
}

// What is being listened to, for the statistics: the story folder, or "" for music / nothing.
void app_getListeningStory(char *out, size_t size) {
    out[0] = '\0';
    if (appOpened && (appIndex == APP_STORIES || appIndex == APP_NIGHTMODE || appIndex == APP_RESUME)) {
        if (!stories_getCurrentStoryDir(out, size)) {
            out[0] = '\0';
        }
    }
}

// Set by telmiRemote after stories or music were sent / deleted over Wi-Fi.
#define APP_CONTENT_CHANGED_FLAG "/tmp/.telmiContentChanged"

// Reloads the stories and music lists when content changed, as soon as the app selector is shown
// (never while a story or a track is open). Returns true if the lists were reset.
bool app_reloadContentIfIdle(void) {
    if (appOpened || access(APP_CONTENT_CHANGED_FLAG, F_OK) != 0) {
        return false;
    }
    unlink(APP_CONTENT_CHANGED_FLAG);
    video_clearCacheSurfaces();
    appStoriesCount = -1; // counted again for the start menu
    appTracksCount = -1;
    stories_invalidateList();
    musicplayer_invalidateList();
    return true;
}

void app_init(void) {
    cJSON *savedState = json_load(APP_SAVEFILE);
    if (json_getInt(savedState, "app", &appIndex)) {
        app_ok();
    } else {
        app_refreshScreen();
    }
}

#endif // STORYTELLER_APP_SELECTOR__