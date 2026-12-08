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

static char appImages[APP_COUNT][32] = {"selectStories.png", "selectMusic.png", "selectNightMode.png", "selectResume.png", "selectNightLight.png"};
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

void app_refreshScreen(void) {
    video_displayImage(SYSTEM_RESOURCES, appImages[appIndex]);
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