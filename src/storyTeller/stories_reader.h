#ifndef STORYTELLER_STORIES_HELPER__
#define STORYTELLER_STORIES_HELPER__

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <dirent.h>
#include "system/display.h"
#include "utils/str.h"
#include "utils/json.h"
#include "utils/file.h"

#include "./app_file.h"
#include "./app_autosleep.h"
#include "./app_lock.h"
#include "./app_parameters.h"
#include "./app_sleeptimer.h"
#include "./sdl_helper.h"
#include "./array_helper.h"
#include "./time_helper.h"
#include "./logs_helper.h"
#include "./stories_library.h"

#define SYSTEM_RESOURCES "/mnt/SDCARD/.tmp_update/res/"
#define STORIES_RESOURCES "/mnt/SDCARD/Stories/"
#define STORIES_SAVES "/mnt/SDCARD/Saves/Stories/"

#define STORIES_DISPLAY_MODE_SINGLE 0
#define STORIES_DISPLAY_MODE_TILES 1

#define STR_DIRNAME 128

#define MAX_STORIES_NIGHT_MODE 16

static int storiesDiplayMode = STORIES_DISPLAY_MODE_SINGLE;
static bool storiesNightModeEnabled = false;
static bool storiesNightModePlaying = false;
static int storiesNightModeIndex = 0;
static char storiesNightModePlaylist[MAX_STORIES_NIGHT_MODE][STR_MAX * 2] = {{'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'},
                                                                             {'\0'}};
static char storiesNightModeCurrentAudio[STR_MAX * 2] = {'\0'};

static char **storiesList = NULL;
static bool *storiesHasSaveList = NULL;
static int storiesCount = 0;
static int storyIndex = 0;

static cJSON *storyJson = NULL;
// Episode titles of a pack made by Telmi Sync (podcasts, audio lists): notes.json {"s0.3": {"title": "s0.3", "notes":
// "<episode title>"}}. Shown in a pill at the bottom of the episode's picture, like the season of a pack.
// NULL for other stories (Studio notes are the author's own notes) and when the pictures already carry the title.
static cJSON *storyEpisodeTitles = NULL;
static bool hasInventory = false;
static int storyInventoryCountLength = -1;
static int *storyInventoryCount = NULL;
static char storyStageKey[STR_MAX] = {'\0'};
static char storyActionKey[STR_MAX] = {'\0'};
static int storyActionOptionIndex = 0;
static int storyActionOptionsCount = 0;
static double storyTime = 0;
static bool storyScreenEnabled = true;
static bool storyScreenOffPending = false;
static bool storyAutoplay = false;
static bool storyOkAction = true;

static bool storyShowTimeline = false;
static long int storyScreenUpdateTime = 0;
static int storyDrawTimelineTime = 0;
static long int storyScreenEnableEndTime = 0;

static long storyLastPlayingTime = 0;
static int storyPlayingTime = 0;

static void (*callback_stories_autoplay)(void);

static void (*callback_stories_nightMode)(void);

static void (*callback_stories_reset)(void);

static void (*callback_stories_audio_hook)(void);

void stories_episodeTitles_free(void) {
    if (storyEpisodeTitles != NULL) {
        cJSON_Delete(storyEpisodeTitles);
        storyEpisodeTitles = NULL;
    }
}

void stories_episodeTitles_load(void) {
    stories_episodeTitles_free();
    char path[STR_MAX];
    sprintf(path, "%s%s/metadata.json", STORIES_RESOURCES, storiesList[storyIndex]);
    cJSON *metadata = json_load(path);
    // title already drawn on the pictures by Telmi Sync (option "titre sur les images"): not twice
    bool onImages = metadata != NULL && cJSON_IsTrue(cJSON_GetObjectItem(metadata, "episodeTitlesOnImages"));
    if (metadata != NULL) {
        cJSON_Delete(metadata);
    }
    if (onImages) {
        return;
    }
    sprintf(path, "%s%s/notes.json", STORIES_RESOURCES, storiesList[storyIndex]);
    storyEpisodeTitles = json_load(path);
}

// title of the current stage when it is an episode of a Telmi Sync pack ("" otherwise)
const char *stories_episodeTitle(void) {
    if (storyEpisodeTitles == NULL || storyStageKey[0] == '\0') {
        return "";
    }
    cJSON *note = cJSON_GetObjectItem(storyEpisodeTitles, storyStageKey);
    const char *key = cJSON_GetStringValue(cJSON_GetObjectItem(note, "title"));
    const char *title = cJSON_GetStringValue(cJSON_GetObjectItem(note, "notes"));
    // a Telmi Sync note is named after its stage; a Studio note has a name of its own and is not a title
    if (key == NULL || title == NULL || strcmp(key, storyStageKey) != 0) {
        return "";
    }
    return title;
}

void stories_episodeTitle_draw(void) {
    const char *title = stories_episodeTitle();
    if (title[0] == '\0') {
        return;
    }
    char text[STR_MAX];
    // one line, shortened with "…" (the pill's 8 px margins on each side included)
    video_fitText(title, fontBold24, 640 - 2 * 15 - 16, text, sizeof(text));
    video_drawPill(text, fontBold24, 15, 480 - 15 - video_pillHeight(fontBold24));
}

// Name read aloud for the picture shown. Packs of a podcast made by Telmi Sync carry short names: the podcast
// folder reads the podcast ("series.mp3"), a pack inside it its season only ("season.mp3": "Saison 2" rather than
// "Les Odyssées, Saison 2"). title.mp3 elsewhere (favorites, resume, a pack alone) and for older packs.
const char *stories_titleSound(const char *storyPath) {
    char path[STR_MAX];
    const char *file = library_currentIsFolder() ? "series.mp3" : (library_inFolder() ? "season.mp3" : NULL);
    if (file != NULL) {
        snprintf(path, sizeof(path), "%s%s", storyPath, file);
        if (access(path, F_OK) == 0) {
            return file;
        }
    }
    return "title.mp3";
}

// Nothing to show: no story at all, or an empty view ("Reprendre" without last story nor favorites)

static bool stories_isEmpty(void) {
    return storiesCount == 0 || (storyActionKey[0] == '\0' && !storyAutoplay && !storiesNightModePlaying && libraryViewCount == 0);
}

int stories_getStoryIndex(char* name) {
    int min = 0, max = storiesCount;
    while (true) {
        int diff = max - min, j = diff / 2 + min, cmp = string_compareNatural(name, storiesList[j]); // same order as sort()
        if (cmp == 0) {
            return j;
        } else if (diff <= 1) {
            return -1;
        } else if (cmp < 0) {
            max = j;
        } else {
            min = j;
        }
    }
}


void stories_autosleep_unlock(void) {
    autosleep_unlock(parameters_getScreenOnInactivityTime(), parameters_getScreenOffInactivityTime());
}

void stories_initPlayingTime(void) {
    storyPlayingTime = 0;
    storyLastPlayingTime = get_time();
}

int stories_getPlayingTime(void) {
    long time = get_time();
    storyPlayingTime += time - storyLastPlayingTime;
    storyLastPlayingTime = time;
    return storyPlayingTime;
}

void stories_saveSession(char *jsonPath) {
    if (storiesNightModeEnabled) {
        if (storiesNightModePlaying) {
            file_save(
                    jsonPath,
                    "{\"app\":%d, \"nightMode\":true, \"playlist\":[\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\",\"%s\"], \"storyIndex\":%d, \"storyTime\":%lf}",
                    APP_STORIES,
                    storiesNightModePlaylist[0],
                    storiesNightModePlaylist[1],
                    storiesNightModePlaylist[2],
                    storiesNightModePlaylist[3],
                    storiesNightModePlaylist[4],
                    storiesNightModePlaylist[5],
                    storiesNightModePlaylist[6],
                    storiesNightModePlaylist[7],
                    storiesNightModePlaylist[8],
                    storiesNightModePlaylist[9],
                    storiesNightModePlaylist[10],
                    storiesNightModePlaylist[11],
                    storiesNightModePlaylist[12],
                    storiesNightModePlaylist[13],
                    storiesNightModePlaylist[14],
                    storiesNightModePlaylist[15],
                    storiesNightModeIndex,
                    storyTime
            );
        }
    } else {
        char jsonInventory[STR_MAX * 2] = "";
        if (hasInventory) {
            for (int i = 0; i < storyInventoryCountLength; ++i) {
                if (i == 0) {
                    sprintf(jsonInventory, "%d", storyInventoryCount[i]);
                } else {
                    char tmpJsonInventory[8];
                    sprintf(tmpJsonInventory, ",%d", storyInventoryCount[i]);
                    strcat(jsonInventory, tmpJsonInventory);
                }
            }
        }
        file_save(
                jsonPath,
                "{\"app\":%d, \"storyPath\":\"%s\", \"storyActionKey\":\"%s\", \"storyActionOptionIndex\":%d, \"storyTime\":%lf, \"storyPlayingTime\":%d, \"inventory\":[%s]}",
                APP_STORIES,
                storiesList[storyIndex],
                storyActionKey,
                storyActionOptionIndex,
                storyAutoplay ? audio_getPosition() : 0,
                stories_getPlayingTime(),
                jsonInventory
        );
    }
}

bool stories_loadJsonSession(char *pathJson) {
    storyIndex = 0;
    storyStageKey[0] = '\0';
    storyActionKey[0] = '\0';
    storyActionOptionIndex = 0;
    storyTime = 0;
    stories_initPlayingTime();

    cJSON *savedState = json_load(pathJson);

    if(savedState == NULL) {
        return false;
    }

    int a;
    bool b;
    if (json_getInt(savedState, "app", &a) && a == APP_STORIES) {
        if (json_getBool(savedState, "nightMode", &b) && b) {
            storiesNightModeEnabled = true;
            cJSON *playlistArray = cJSON_GetObjectItem(savedState, "playlist");
            strcpy(storiesNightModePlaylist[0], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 0)));
            strcpy(storiesNightModePlaylist[1], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 1)));
            strcpy(storiesNightModePlaylist[2], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 2)));
            strcpy(storiesNightModePlaylist[3], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 3)));
            strcpy(storiesNightModePlaylist[4], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 4)));
            strcpy(storiesNightModePlaylist[5], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 5)));
            strcpy(storiesNightModePlaylist[6], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 6)));
            strcpy(storiesNightModePlaylist[7], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 7)));
            strcpy(storiesNightModePlaylist[8], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 8)));
            strcpy(storiesNightModePlaylist[9], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 9)));
            strcpy(storiesNightModePlaylist[10], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 10)));
            strcpy(storiesNightModePlaylist[11], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 11)));
            strcpy(storiesNightModePlaylist[12], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 12)));
            strcpy(storiesNightModePlaylist[13], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 13)));
            strcpy(storiesNightModePlaylist[14], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 14)));
            strcpy(storiesNightModePlaylist[15], cJSON_GetStringValue(cJSON_GetArrayItem(playlistArray, 15)));
            json_getInt(savedState, "storyIndex", &storiesNightModeIndex);
        } else {
            char storyPath[STR_MAX];

            if(!json_getString(savedState, "storyPath", storyPath)) {
                return false;
            }

            storyIndex = stories_getStoryIndex(storyPath);

            if (storyIndex == -1) {
                storyIndex = 0;
                return false;
            }

            json_getString(savedState, "storyActionKey", storyActionKey);
            json_getInt(savedState, "storyActionOptionIndex", &storyActionOptionIndex);
            json_getInt(savedState, "storyPlayingTime", &storyPlayingTime);

            cJSON *inventoryState = cJSON_GetObjectItem(savedState, "inventory");
            if (inventoryState != NULL && cJSON_IsArray(inventoryState) && cJSON_GetArraySize(inventoryState) > 0) {
                storyInventoryCountLength = cJSON_GetArraySize(inventoryState);
                storyInventoryCount = malloc(storyInventoryCountLength * sizeof(int));
                for (int i = 0; i < storyInventoryCountLength; ++i) {
                    storyInventoryCount[i] = cJSON_GetNumberValue(cJSON_GetArrayItem(inventoryState, i));
                }
            } else {
                storyInventoryCount = NULL;
                storyInventoryCountLength = -1;
            }
        }
        json_getDouble(savedState, "storyTime", &storyTime);
        return true;
    }
    return false;
}
bool stories_loadSession(char *pathJson) {
    bool result = stories_loadJsonSession(pathJson);
    remove(pathJson);
    return result;
}

void stories_saveCurrentSession(void) {
    if(storiesNightModeEnabled) {
        return;
    }
    char jsonPath[STR_MAX];
    sprintf(jsonPath, "%s%s", STORIES_SAVES, storiesList[storyIndex]);
    storiesHasSaveList[storyIndex] = true;
    stories_saveSession(jsonPath);
}

void stories_loadCurrentSession() {
    if(storiesNightModeEnabled || !storiesHasSaveList[storyIndex]) {
        return;
    }
    char jsonPath[STR_MAX];
    sprintf(jsonPath, "%s%s", STORIES_SAVES, storiesList[storyIndex]);
    stories_loadSession(jsonPath);
    storiesHasSaveList[storyIndex] = false;
}


void stories_nightMode_reset(void) {
    storiesNightModeEnabled = false;
    sleeptimer_setNightMode(false);
    storiesNightModePlaying = false;
    storyShowTimeline = false;
    storiesNightModeIndex = 0;
    for (int i = 0; i < MAX_STORIES_NIGHT_MODE; ++i) {
        storiesNightModePlaylist[i][0] = '\0';
    }
}

int stories_nightMode_count(void) {
    for (int i = 0; i < MAX_STORIES_NIGHT_MODE; ++i) {
        if (storiesNightModePlaylist[i][0] == '\0') {
            return i;
        }
    }
    return MAX_STORIES_NIGHT_MODE;
}

void stories_nightMode_screenDisplayCount(void) {
    char writePlaylist[STR_MAX];
    if (parameters_getNightModeEpisodes() < MAX_STORIES_NIGHT_MODE) {
        sprintf(writePlaylist, "%i/%i", stories_nightMode_count(), parameters_getNightModeEpisodes());
    } else {
        sprintf(writePlaylist, "%i", stories_nightMode_count());
    }
    video_screenAddImage(SYSTEM_RESOURCES, "storytellerNightModeCounter.png", 33, 2, 64);
    video_screenWriteFont(writePlaylist, fontBold20, colorPurple, 74, 1, SDL_ALIGN_CENTER);
}

bool stories_nightMode_isFull(void) {
    // as many episodes as the parents allow (nightModeEpisodes, 16 at most)
    return stories_nightMode_count() >= parameters_getNightModeEpisodes();
}

bool stories_nightMode_isPlaylistableAudio(void) {
    return storiesNightModeCurrentAudio[0] != '\0';
}

bool stories_nightMode_addToPlaylist(void) {
    if (stories_nightMode_isFull()) {
        return true;
    }
    strcpy(storiesNightModePlaylist[stories_nightMode_count()], storiesNightModeCurrentAudio);
    return stories_nightMode_isFull();
}

void stories_nightMode_play(void) {
    callback_stories_audio_hook = callback_stories_nightMode;
    audio_play_path(storiesNightModePlaylist[storiesNightModeIndex], storyTime, true);
}

void stories_nightMode_resume(void) {
    autosleep_lock();

    video_displayBlackScreen();
    display_setScreen(false);
    storyScreenEnabled = false;
    storiesNightModePlaying = true;
    storyShowTimeline = !parameters_getStoryDisableTimeline();
    storiesNightModeCurrentAudio[0] = '\0';
    sleeptimer_setNightMode(true); // nightModeMinutes counts from here
    stories_nightMode_play();
}

void stories_nightMode_start(void) {
    storyAutoplay = false;
    storiesNightModeIndex = 0;
    storyTime = 0;
    stories_nightMode_resume();
}

void stories_nightMode_next(void) {
    ++storiesNightModeIndex;
    if (stories_nightMode_count() > storiesNightModeIndex) {
        storyTime = 0;
        stories_nightMode_play();
    } else {
        storiesNightModePlaying = false;
        storyShowTimeline = false;
        callback_stories_audio_hook = NULL;
        sleeptimer_setNightMode(false);
        autosleep_unlock(5, 5);
    }
}

void stories_inventory_screenDraw(void) {
    int itemsDisplayCount = 0;

    cJSON *inventory = cJSON_GetObjectItem(storyJson, "inventory");

    for (int i = 0; i < storyInventoryCountLength; ++i) {
        if (storyInventoryCount[i] > 0 &&
            ((int) cJSON_GetNumberValue(cJSON_GetObjectItem(cJSON_GetArrayItem(inventory, i), "display"))) < 2) {
            ++itemsDisplayCount;
        }
    }

    if (itemsDisplayCount == 0) {
        return;
    }

    video_screenAddImage(SYSTEM_RESOURCES, "storytellerInventoryBg.png", 0, 384, 640);

    if (itemsDisplayCount > 8) {
        itemsDisplayCount = 8;
    }

    int itemWidth = 80;
    int width = itemsDisplayCount * itemWidth;
    int x = 320 + width / 2;
    int y = 400;
    char storyPath[STR_MAX];
    sprintf(storyPath, "%s%s/images/", STORIES_RESOURCES, storiesList[storyIndex]);

    for (int i = 0; i < storyInventoryCountLength; ++i) {
        if (storyInventoryCount[i] <= 0) {
            continue;
        }

        cJSON *item = cJSON_GetArrayItem(inventory, i);
        int display = (int) cJSON_GetNumberValue(cJSON_GetObjectItem(item, "display"));
        if (display == 2) {
            continue;
        }

        int maxNumber = (int) cJSON_GetNumberValue(cJSON_GetObjectItem(item, "maxNumber"));
        int xItem = x - itemsDisplayCount * itemWidth;
        video_screenAddImage(storyPath, cJSON_GetStringValue(cJSON_GetObjectItem(item, "image")), xItem, y, itemWidth);

        switch (display) {
            case 0: {
                if (maxNumber > 1) {
                    char strCountItem[STR_MAX];
                    sprintf(strCountItem, "%d", storyInventoryCount[i]);
                    video_screenWriteFont(strCountItem,
                                          fontBold24,
                                          colorWhite,
                                          xItem + itemWidth - 2,
                                          y + itemWidth - 27,
                                          SDL_ALIGN_RIGHT);
                }
                break;
            }
            case 1: {
                video_drawRectangle(xItem + 4, y + 73, 72, 3, 75, 75, 75);
                video_drawRectangle(xItem + 4,
                                    y + 73,
                                    storyInventoryCount[i] * 72 / maxNumber,
                                    3,
                                    230,
                                    230,
                                    230);
                video_screenAddImage(
                        SYSTEM_RESOURCES,
                        "storytellerInventoryBar.png",
                        xItem + 2,
                        y + 71,
                        76);
                break;
            }
        }

        --itemsDisplayCount;
        if (itemsDisplayCount == 0) {
            break;
        }
    }
}

void stories_inventory_defaultValue(void) {
    cJSON *inventory = cJSON_GetObjectItem(storyJson, "inventory");
    for (int i = 0; i < storyInventoryCountLength; ++i) {
        storyInventoryCount[i] = cJSON_GetNumberValue(
                cJSON_GetObjectItem(cJSON_GetArrayItem(inventory, i), "initialNumber")
        );
    }
}

int stories_inventory_updateGetValue(int type, int number, int itemNumber, int maxNumber) {
    switch (type) {
        case 0: {
            itemNumber += number;
            break;
        }
        case 1: {
            itemNumber -= number;
            break;
        }
        case 2: {
            itemNumber = number;
            break;
        }
        case 3: {
            itemNumber *= number;
            break;
        }
        case 4: {
            itemNumber /= number;
            break;
        }
        case 5: {
            itemNumber %= number;
            break;
        }
    }
    if (itemNumber > maxNumber) {
        return maxNumber;
    }
    if (itemNumber < 0) {
        return 0;
    }
    return itemNumber;
}

int stories_inventory_update_getNumber(cJSON *updateItem) {
    int number = 0;
    if (json_getInt(updateItem, "number", &number)) {
        return number;
    }
    int item = 0;
    if (json_getInt(updateItem, "assignItem", &item)) {
        return storyInventoryCount[item];
    }
    bool playingTime = false;
    if (json_getBool(updateItem, "playingTime", &playingTime) && playingTime) {
        return stories_getPlayingTime();
    }
    return 0;
}

void stories_inventory_update(cJSON *node) {
    cJSON *inventoryReset = cJSON_GetObjectItem(node, "inventoryReset");
    if (inventoryReset != NULL && cJSON_IsTrue(inventoryReset)) {
        stories_inventory_defaultValue();
    }

    cJSON *inventory = cJSON_GetObjectItem(storyJson, "inventory");
    cJSON *updateItems = cJSON_GetObjectItem(node, "items");
    if (updateItems != NULL && cJSON_IsArray(updateItems) && cJSON_GetArraySize(updateItems) > 0) {
        int updateItemsSize = cJSON_GetArraySize(updateItems);
        for (int i = 0; i < updateItemsSize; ++i) {
            cJSON *updateItem = cJSON_GetArrayItem(updateItems, i);
            int index = 0;
            int type = 0;
            json_getInt(updateItem, "item", &index);
            json_getInt(updateItem, "type", &type);
            storyInventoryCount[index] = stories_inventory_updateGetValue(
                    type,
                    stories_inventory_update_getNumber(updateItem),
                    storyInventoryCount[index],
                    (int) cJSON_GetNumberValue(cJSON_GetObjectItem(cJSON_GetArrayItem(inventory, index), "maxNumber"))
            );
        }
    }
}

bool stories_inventory_test(int comparator, int conditionNumber, int itemNumber) {
    switch (comparator) {
        case 0: {
            return itemNumber < conditionNumber;
        }
        case 1: {
            return itemNumber <= conditionNumber;
        }
        case 2: {
            return itemNumber == conditionNumber;
        }
        case 3: {
            return itemNumber > conditionNumber;
        }
        case 4: {
            return itemNumber >= conditionNumber;
        }
        case 5: {
            return itemNumber != conditionNumber;
        }
    }
    return false;
}


int stories_inventory_testNode_getNumber(cJSON *condition) {
    int number = 0;
    if (json_getInt(condition, "number", &number)) {
        return number;
    }
    int item = 0;
    if (json_getInt(condition, "compareItem", &item)) {
        return storyInventoryCount[item];
    }
    return 0;
}

bool stories_inventory_testNode(cJSON *node) {
    cJSON *conditions = cJSON_GetObjectItem(node, "conditions");

    if (conditions == NULL || !cJSON_IsArray(conditions) || cJSON_GetArraySize(conditions) == 0) {
        return true;
    }

    int conditionsSize = cJSON_GetArraySize(conditions);
    for (int i = 0; i < conditionsSize; ++i) {
        cJSON *condition = cJSON_GetArrayItem(conditions, i);
        int index = 0;
        int comparator = 0;
        json_getInt(condition, "item", &index);
        json_getInt(condition, "comparator", &comparator);
        if (!stories_inventory_test(
                comparator,
                stories_inventory_testNode_getNumber(condition),
                storyInventoryCount[index]
        )) {
            return false;
        }
    }
    return true;
}

// What the player shows above the progress bar for the stage playing: the picture of the episode (a stage that
// only plays audio, "ss0.3", takes the picture of its title stage "s0.3") and "Épisode 4 sur 12" in the packs built
// by Telmi Sync. Computed once per stage.
static char timelineStageKey[STR_MAX] = {'\0'};
static char timelineImage[STR_MAX] = {'\0'};
static int timelineEpisode = 0, timelineEpisodes = 0, timelineStoryIndex = -1;

void stories_timelineInfo(void) {
    if (timelineStoryIndex == storyIndex && strcmp(timelineStageKey, storyStageKey) == 0) {
        return;
    }
    timelineStoryIndex = storyIndex;
    snprintf(timelineStageKey, sizeof(timelineStageKey), "%s", storyStageKey);
    timelineImage[0] = '\0';
    timelineEpisode = 0;
    timelineEpisodes = 0;
    cJSON *stages = cJSON_GetObjectItem(storyJson, "stages");
    if (stages == NULL || storyStageKey[0] == '\0') {
        return;
    }
    cJSON *image = cJSON_GetObjectItem(cJSON_GetObjectItem(stages, storyStageKey), "image");
    if (!cJSON_IsString(image) && storyStageKey[0] == 's' && storyStageKey[1] == 's') {
        image = cJSON_GetObjectItem(cJSON_GetObjectItem(stages, storyStageKey + 1), "image");
    }
    if (cJSON_IsString(image)) {
        snprintf(timelineImage, sizeof(timelineImage), "%s", image->valuestring);
    }
    // "ss<prefix>.<n>": episode n + 1 among the stages "ss<prefix>.*"
    const char *dot = strrchr(storyStageKey, '.');
    if (storyStageKey[0] == 's' && storyStageKey[1] == 's' && dot != NULL && dot[1] >= '0' && dot[1] <= '9') {
        size_t prefixLength = (size_t) (dot - storyStageKey) + 1;
        cJSON *stage;
        cJSON_ArrayForEach(stage, stages) {
            if (stage->string != NULL && strncmp(stage->string, storyStageKey, prefixLength) == 0 &&
                stage->string[prefixLength] >= '0' && stage->string[prefixLength] <= '9' &&
                strchr(stage->string + prefixLength, '.') == NULL) {
                timelineEpisodes++;
            }
        }
        timelineEpisode = atoi(dot + 1) + 1;
    }
}

void stories_drawTimeline(bool forceDraw) {
    int storyPosition = audio_getPosition();
    if (!forceDraw && storyDrawTimelineTime == storyPosition) {
        return;
    }
    storyDrawTimelineTime = storyPosition;
    int storyDuration = audio_getDuration();

    char strCurrentStoryTime[16], strTotalStoryTime[16];
    sprintf(strCurrentStoryTime, "%i:%02i", storyPosition / 60, storyPosition % 60);
    if(storyDuration > 0) {
        sprintf(strTotalStoryTime, "%i:%02i", storyDuration / 60, storyDuration % 60);
    } else {
        sprintf(strTotalStoryTime, "-:--");
    }
    video_screenBlack();
    stories_timelineInfo();
    if (timelineImage[0] != '\0') {
        char imagesPath[STR_MAX];
        snprintf(imagesPath, sizeof(imagesPath), "%s%s/images/", STORIES_RESOURCES, storiesList[storyIndex]);
        video_screenAddImage(imagesPath, timelineImage, 240, 12, 160);
    }
    {
        char title[STR_MAX];
        video_fitText(library_title(storyIndex), fontBold20, 600, title, sizeof(title));
        video_screenWriteFont(title, fontBold20, colorWhite, 320, 140, SDL_ALIGN_CENTER);
        if (timelineEpisodes > 1 && timelineEpisode > 0 && timelineEpisode <= timelineEpisodes) {
            char episode[64];
            sprintf(episode, "Épisode %i sur %i", timelineEpisode, timelineEpisodes);
            video_screenWriteFont(episode, fontRegular18, colorOrange, 320, 170, SDL_ALIGN_CENTER);
        }
    }
    if(storyDuration > 0) {
        video_drawRectangle(80, 217, (int) (((double) storyPosition / (double) storyDuration) * 479.0), 19, 255, 186, 0);
    }
    video_screenAddImage(SYSTEM_RESOURCES, "storytellerStoryPlayer.png", 61, 203, 518);
    if (audio_isPaused()) {
        video_screenAddImage(SYSTEM_RESOURCES, "storytellerPause.png", 308, 245, 24);
    } else {
        video_screenAddImage(SYSTEM_RESOURCES, "storytellerPlay.png", 308, 245, 24);
    }
    if (storyOkAction) {
        video_screenAddImage(SYSTEM_RESOURCES, "storytellerSkip.png", 270, 300, 101);
    }
    video_screenWriteFont(strCurrentStoryTime, fontRegular20, colorWhite, 85, 244, SDL_ALIGN_LEFT);
    video_screenWriteFont(strTotalStoryTime, fontRegular20, colorWhite, 554, 244, SDL_ALIGN_RIGHT);
    if (storiesNightModePlaying) {
        char strNightModeCount[16];
        sprintf(strNightModeCount, "%i / %i", storiesNightModeIndex + 1, stories_nightMode_count());
        video_screenWriteFont(strNightModeCount, fontRegular20, colorWhite, 298, 244, SDL_ALIGN_RIGHT);
    }
    stories_inventory_screenDraw();
    video_applyToVideo();
}

void stories_screenUpdate(void) {
    if (!display_enabled || !storyShowTimeline) {
        return;
    }

    long int cTime = get_time();
    if (cTime != storyScreenUpdateTime) {
        storyScreenUpdateTime = cTime;
        bool isBlackScreen = !applock_isLockRecentlyChanged() && !applock_isUnlocking() && !app_volume_isShowed() && !app_brightness_isShowed();
        if (isBlackScreen && cTime > storyScreenEnableEndTime) {
            video_screenBlack();
            video_applyToVideo();
            display_setScreen(false);
            return;
        }
    }

    stories_drawTimeline(false);
}

void stories_showTimeline(void) {
    if (storyShowTimeline) {
        storyScreenEnableEndTime = get_time() + 5;
        display_setScreen(true);
        stories_drawTimeline(true);
    }
}

cJSON *stories_getStage(void) {
    cJSON *stageNodes = cJSON_GetObjectItem(storyJson, "stages");

    if (stageNodes == NULL) {
        return NULL;
    }

    return cJSON_GetObjectItem(stageNodes, storyStageKey);
}

cJSON *stories_getAction(void) {
    if (storyActionKey[0] == '\0') {
        return NULL;
    }

    cJSON *actionNodes = cJSON_GetObjectItem(storyJson, "actions");

    if (actionNodes == NULL) {
        return NULL;
    }

    return cJSON_GetObjectItem(actionNodes, storyActionKey);
}

void stories_readStage(void) {
    cJSON *stageNode = stories_getStage();
    if (stageNode == NULL) {
        return;
    }

    if (hasInventory) {
        stories_inventory_update(stageNode);
    }

    cJSON *controlJson = cJSON_GetObjectItem(stageNode, "control");
    storyAutoplay = cJSON_IsTrue(cJSON_GetObjectItem(controlJson, "autoplay"));
    storyOkAction = true;
    storyShowTimeline = false;
    callback_stories_audio_hook = NULL;

    cJSON *audioJson = cJSON_GetObjectItem(stageNode, "audio");
    bool isAudioDefined = audioJson != NULL && cJSON_IsString(audioJson);

    if (!isAudioDefined && storyAutoplay) {
        audio_free_music();
        storyOkAction = false;
        storyScreenEnabled = false;

        if (storiesNightModeEnabled) {
            storiesNightModeCurrentAudio[0] = '\0';
        }

        callback_stories_autoplay();
        return;
    }

    cJSON *imageJson = cJSON_GetObjectItem(stageNode, "image");
    bool isImageDefined = imageJson != NULL && cJSON_IsString(imageJson);

    char story_audio_path[STR_MAX], story_image_path[STR_MAX];
    sprintf(story_audio_path, "%s%s/audios/", STORIES_RESOURCES, storiesList[storyIndex]);
    sprintf(story_image_path, "%s%s/images/", STORIES_RESOURCES, storiesList[storyIndex]);

    if (isAudioDefined) {
        audio_play(story_audio_path, cJSON_GetStringValue(audioJson), storyTime, !isImageDefined);
        if (storyAutoplay) {
            callback_stories_audio_hook = callback_stories_autoplay;
            storyOkAction = cJSON_IsTrue(cJSON_GetObjectItem(controlJson, "ok"));
            autosleep_lock();
        } else {
            stories_autosleep_unlock();
        }
    } else {
        audio_free_music();
        stories_autosleep_unlock();
    }

    if (isImageDefined) {
        display_setScreen(true);
        storyScreenEnabled = true;
        video_screenBlack();
        video_screenAddImage(story_image_path, cJSON_GetStringValue(imageJson), 0, 0, 640);
        if (!hasInventory) {
            stories_episodeTitle_draw();
        }
        if (!storiesNightModeEnabled && library_isOptionListened(storiesList[storyIndex], storyJson, stageNode)) {
            video_screenAddImage(SYSTEM_RESOURCES, "storytellerListened.png", 569, 15, 56);
        }
        if (hasInventory) {
            stories_inventory_screenDraw();
        }
        if (storiesNightModeEnabled) {
            storiesNightModeCurrentAudio[0] = '\0';
            stories_nightMode_screenDisplayCount();
        }
        video_applyToVideo();
    } else {
        storyScreenEnabled = false;
        if (storiesNightModeEnabled && storyAutoplay && !storyOkAction) {
            sprintf(storiesNightModeCurrentAudio, "%s%s", story_audio_path, cJSON_GetStringValue(audioJson));
            display_setScreen(true);
            video_screenBlack();
            video_screenAddImage(SYSTEM_RESOURCES, "storytellerNightMode.png", 0, 0, 640);
            stories_nightMode_screenDisplayCount();
            video_applyToVideo();
        } else {
            storyShowTimeline = !parameters_getStoryDisableTimeline();
            video_displayBlackScreen();
            if (!applock_isLockRecentlyChanged() && !applock_isUnlocking() && !app_volume_isShowed() && !app_brightness_isShowed()) {
                if (screenhold_active()) {
                    storyScreenOffPending = true; // switched off once nobody has touched a button for a while
                } else {
                    display_setScreen(false);
                }
            }
            if (storiesNightModeEnabled) {
                storiesNightModeCurrentAudio[0] = '\0';
            }
        }
    }
}

void stories_readAction(int direction) {
    if (storiesCount == 0) {
        return;
    }

    storyActionOptionIndex += direction;

    if (direction == 0) {
        direction = 1;
    }

    cJSON *nodeAction = stories_getAction();
    if (nodeAction == NULL) {
        return;
    }

    int initialOptionIndex = -1;

    while (true) {
        if (storyActionOptionIndex < 0) {
            storyActionOptionIndex = storyActionOptionsCount - 1;
        } else if (storyActionOptionIndex >= storyActionOptionsCount) {
            storyActionOptionIndex = 0;
        }

        if (initialOptionIndex == storyActionOptionIndex) {
            return callback_stories_reset();
        }

        if (initialOptionIndex == -1) {
            initialOptionIndex = storyActionOptionIndex;
        }

        cJSON *option = cJSON_GetArrayItem(nodeAction, storyActionOptionIndex);

        if (option == NULL || (hasInventory && !stories_inventory_testNode(option))) {
            storyActionOptionIndex += direction;
            continue;
        }

        json_getString(option, "stage", storyStageKey);
        stories_readStage();
        break;
    }
}

void stories_loadAction(void) {
    cJSON *nodeAction = stories_getAction();

    if (nodeAction == NULL || !cJSON_IsArray(nodeAction)) {
        return callback_stories_reset();
    }

    storyActionOptionsCount = cJSON_GetArraySize(nodeAction);

    if (storyActionOptionsCount == 0) {
        return callback_stories_reset();
    }

    if (storyActionOptionIndex < 0) {
        if (!hasInventory) {
            storyActionOptionIndex = rand() % storyActionOptionsCount;
        } else {
            int countOptions = 0;
            int indexesOptions[storyActionOptionsCount];
            for (int i = 0; i < storyActionOptionsCount; ++i) {
                cJSON *option = cJSON_GetArrayItem(nodeAction, i);
                if (stories_inventory_testNode(option)) {
                    indexesOptions[countOptions] = i;
                    ++countOptions;
                }
            }
            if (countOptions == 0) {
                return callback_stories_reset();
            }
            storyActionOptionIndex = indexesOptions[rand() % countOptions];
        }
    }

    if (storyActionOptionIndex >= storyActionOptionsCount) {
        storyActionOptionIndex = storyActionOptionsCount - 1;
    }

    stories_readAction(0);
}

void stories_loadAction_keyIndex(cJSON *transition) {
    storyTime = 0;
    json_getString(transition, "action", storyActionKey);
    if (json_getInt(transition, "index", &storyActionOptionIndex)) {
        return;
    }
    int item = 0;
    if (json_getInt(transition, "indexItem", &item)) {
        storyActionOptionIndex = storyInventoryCount[item];
        return;
    }
    storyActionOptionIndex = 0;
}

void stories_load(void) {
    if (storiesCount == 0 || storiesCount <= storyIndex) {
        return;
    }

    stories_loadCurrentSession();
    if (!storiesNightModeEnabled) {
        library_setLastStory(storiesList[storyIndex]);
    }

    char story_path[STR_MAX];
    sprintf(story_path, "%s%s/nodes.json", STORIES_RESOURCES, storiesList[storyIndex]);
    storyJson = json_load(story_path);
    if (storyJson == NULL) {
        return;
    }
    stories_episodeTitles_load();

    cJSON *inventory = cJSON_GetObjectItem(storyJson, "inventory");
    hasInventory = inventory != NULL && cJSON_IsArray(inventory) && cJSON_GetArraySize(inventory) > 0;
    if (hasInventory) {
        int inventorySize = cJSON_GetArraySize(inventory);
        if (storyInventoryCount != NULL && storyInventoryCountLength != inventorySize) {
            free(storyInventoryCount);
            storyInventoryCount = NULL;
            storyInventoryCountLength = -1;
        }
        if (storyInventoryCount == NULL) {
            storyInventoryCountLength = inventorySize;
            storyInventoryCount = malloc(storyInventoryCountLength * sizeof(int));
            stories_inventory_defaultValue();
        }
    }

    if (storyActionKey[0] == '\0') {
        stories_initPlayingTime();

        cJSON *startTransition = cJSON_GetObjectItem(storyJson, "startAction");

        if (startTransition == NULL) {
            return callback_stories_reset();
        }

        stories_loadAction_keyIndex(startTransition);
    }

    stories_loadAction();
}

// Favorite star and folder count drawn on a cover (x, y, width of the cover)
// Badges on the picture of a story (width: size it is drawn at, 640 / 384 / 200):
//  - a podcast folder: "+" in the top left corner (opens the folder with A/B);
//  - a pack inside a folder: its season / year in a pill at the bottom left ("S01", "2026 E");
//  - a favorite: star in the top right corner.
// top: first line free under a header (folder name), 0 without header.
void stories_title_badges(int viewPos, int width, int x, int y, int top) {
    if (viewPos < 0 || viewPos >= libraryViewCount) {
        return;
    }
    int index = libraryView[viewPos];
    int big = width >= 640, medium = width >= 300 && !big;
    int margin = big ? 15 : 6;
    if (libraryViewFolder[viewPos]) {
        int fs = big ? 84 : (medium ? 64 : 40);
        video_screenAddImage(SYSTEM_RESOURCES, "storytellerFolderPlus.png", x + margin, y + margin + top, fs);
        return;
    }
    if (library_isFavorite(index)) {
        int size = big ? 56 : (medium ? 44 : 28);
        video_screenAddImage(SYSTEM_RESOURCES, "storytellerFavorite.png", x + width - size - margin, y + margin + top, size);
    }
    const char *label = library_label(index);
    if (label[0] != '\0') {
        TTF_Font *font = big ? fontBold24 : (medium ? fontBold20 : fontBold18);
        int h = width * 3 / 4;
        video_drawPill(label, font, x + margin, y + h - margin - video_pillHeight(font));
    }
}

// Inside a podcast folder: its name at the top, and how to go back (Y or X).
// Returns the height taken (0 outside a folder).
int stories_title_folderHeader(void) {
    if (!library_inFolder()) {
        return 0;
    }
    int x = storiesNightModeEnabled ? 110 : 16;
    char name[STR_MAX];
    video_drawRectangle(0, 0, 640, 40, 37, 16, 58);
    // the right of the bar holds the status (console's name, Wi-Fi, volume, battery: video_applyToVideo)
    video_fitText(libraryViewSeries, fontBold20, 300 - x, name, sizeof(name));
    video_screenWriteFont("<", fontBold20, colorOrange, x, 7, SDL_ALIGN_LEFT);
    video_screenWriteFont(name, fontBold20, colorWhite, x + 20, 7, SDL_ALIGN_LEFT);
    video_screenWriteFont("Y : retour", fontRegular16, colorWhite60, 16, 456, SDL_ALIGN_LEFT);
    return 40;
}

void stories_title_single(void) {
    char story_path[STR_MAX];
    sprintf(story_path, "%s%s/", STORIES_RESOURCES, storiesList[storyIndex]);
    video_drawRectangle(0, 0, 640, 480, 0, 0, 0);
    video_screenAddImage(story_path, "title.png", 0, 0, 640);
    int top = stories_title_folderHeader();
    if (!storiesNightModeEnabled && storiesHasSaveList[storyIndex] && !library_currentIsFolder()) {
        video_screenAddImage(SYSTEM_RESOURCES, "storytellerResumeStory.png", 15, 15 + top, 48);
    }
    stories_title_badges(libraryViewPos, 640, 0, 0, top);
    if (libraryViewCount > 1) {
        char position[32];
        sprintf(position, "%i / %i", libraryViewPos + 1, libraryViewCount);
        video_screenWriteFont(position, fontRegular18, colorWhite, 606, 450, SDL_ALIGN_RIGHT);
    }
    if (storiesNightModeEnabled) {
        stories_nightMode_screenDisplayCount();
    }
    video_applyToVideo();
}

// one picture of the carousel: viewPos (any value, wraps around), drawn width w at (x, y)
void stories_title_carouselItem(int viewPos, int x, int y, int w, bool current) {
    if (libraryViewCount <= 0) {
        return;
    }
    viewPos = ((viewPos % libraryViewCount) + libraryViewCount) % libraryViewCount;
    int sIndex = libraryView[viewPos], h = w * 3 / 4;
    char story_path[STR_MAX];
    sprintf(story_path, "%s%s/", STORIES_RESOURCES, storiesList[sIndex]);
    if (current) {
        video_drawRectangle(x - 6, y - 6, w + 12, h + 12, 255, 181, 0);
    }
    video_drawRectangle(x, y, w, h, 0, 0, 0);
    video_screenAddImage(story_path, "title.png", x, y, w);
    if (current && !storiesNightModeEnabled && storiesHasSaveList[sIndex] && !libraryViewFolder[viewPos]) {
        video_screenAddImage(SYSTEM_RESOURCES, "storytellerResumeStory.png", x + 6, y + 6, 40);
    }
    stories_title_badges(viewPos, w, x, y, 0);
}

// Carousel: the story chosen big in the middle with its name, the previous and next ones on the sides
// (left / right to move, up / down to jump 5 stories). Replaces the grid of 9 small pictures.
void stories_title_tiles(void) {
    video_drawRectangle(0, 0, 640, 480, 37, 16, 58);
    int top = stories_title_folderHeader();
    int w = 384, h = w * 3 / 4, x = (640 - w) / 2, y = top + 28;
    if (libraryViewCount > 1) {
        int sw = 200, sh = sw * 3 / 4, sy = y + (h - sh) / 2;
        stories_title_carouselItem(libraryViewPos - 1, x - 12 - sw, sy, sw, false);
        stories_title_carouselItem(libraryViewPos + 1, x + w + 12, sy, sw, false);
    }
    stories_title_carouselItem(libraryViewPos, x, y, w, true);

    // name: the podcast for a folder, the pack otherwise ("Saison 2" rather than the whole title inside a folder)
    int index = libraryView[libraryViewPos];
    const char *name = libraryViewFolder[libraryViewPos] ? library_series(index) : library_title(index);
    if (library_inFolder() && !libraryViewFolder[libraryViewPos]) {
        const char *series = library_series(index);
        size_t sl = strlen(series);
        if (sl > 0 && strncmp(name, series, sl) == 0 && strncmp(name + sl, " - ", 3) == 0) {
            name += sl + 3;
        }
    }
    char text[STR_MAX];
    video_fitText(name, fontBold24, 600, text, sizeof(text));
    video_screenWriteFont(text, fontBold24, colorWhite, 320, y + h + 18, SDL_ALIGN_CENTER);
    if (libraryViewFolder[libraryViewPos]) {
        char count[64];
        sprintf(count, "%i histoires", library_folderSize(storiesCount, libraryViewPos));
        video_screenWriteFont(count, fontRegular18, colorWhite60, 320, y + h + 52, SDL_ALIGN_CENTER);
    }

    if (storiesNightModeEnabled) {
        stories_nightMode_screenDisplayCount();
    }
    char position[32];
    sprintf(position, "%i / %i", libraryViewPos + 1, libraryViewCount);
    video_screenWriteFont(position, fontRegular16, colorWhite60, 626, 456, SDL_ALIGN_RIGHT);
    video_applyToVideo();
}

void stories_title(void) {
    if (storiesCount == 0) {
        video_displayImage(SYSTEM_RESOURCES, "noStory.png");
        return;
    }
    if (libraryViewCount > 0 && (libraryViewPos >= libraryViewCount || libraryView[libraryViewPos] != storyIndex)) {
        library_showStory(storiesList, storiesCount, storyIndex); // back from a story, or state restored at boot
    }
    if (libraryViewCount == 0) {
        audio_free_music();
        callback_stories_audio_hook = NULL;
        storyScreenEnabled = true;
        display_setScreen(true);
        video_screenBlack();
        video_screenWriteFont("Rien à reprendre pour l'instant", fontBold24, colorOrange, 320, 180, SDL_ALIGN_CENTER);
        video_screenWriteFont("Sur une histoire, appuie sur SELECT", fontRegular20, colorWhite, 320, 240, SDL_ALIGN_CENTER);
        video_screenWriteFont("pour l'ajouter à tes favoris", fontRegular20, colorWhite, 320, 270, SDL_ALIGN_CENTER);
        video_applyToVideo();
        return;
    }
    storyIndex = libraryView[libraryViewPos];

    stories_autosleep_unlock();
    storyAutoplay = false;
    storyTime = 0;

    char story_path[STR_MAX];
    sprintf(story_path, "%s%s/", STORIES_RESOURCES, storiesList[storyIndex]);
    audio_play(story_path, stories_titleSound(story_path), storyTime, false);
    callback_stories_audio_hook = NULL;

    storyScreenEnabled = true;
    display_setScreen(storyScreenEnabled);
    if (storiesDiplayMode == STORIES_DISPLAY_MODE_SINGLE) {
        stories_title_single();
    } else {
        stories_title_tiles();
    }
}

void stories_transition(char *transition) {
    if (storiesCount == 0) {
        return;
    }

    cJSON *stageNode = stories_getStage();
    if (stageNode == NULL) {
        return callback_stories_reset();
    }

    cJSON *transitionNode = cJSON_GetObjectItem(stageNode, transition);
    if (transitionNode == NULL || cJSON_IsNull(transitionNode)) {
        return callback_stories_reset();
    }

    callback_stories_audio_hook = NULL;
    stories_loadAction_keyIndex(transitionNode);
    stories_loadAction();
}


void stories_setMode(int dm) {
    storiesDiplayMode = dm;
    if (storiesDiplayMode == STORIES_DISPLAY_MODE_SINGLE) {
        stories_title_single();
    } else {
        stories_title_tiles();
    }
}

void stories_changeTitle(int direction) {
    if (!storyAutoplay && storyActionKey[0] == '\0') {
        if (libraryViewCount > 0) {
            libraryViewPos = ((libraryViewPos + direction) % libraryViewCount + libraryViewCount) % libraryViewCount;
            storyIndex = libraryView[libraryViewPos];
        }
        stories_title();
    }
}

void stories_up(void) {
    if (stories_isEmpty()) {
        return;
    }

    if (storyAutoplay || storiesNightModePlaying) {
        stories_showTimeline();
    } else {
        if (storyActionKey[0] == '\0' && storiesDiplayMode == STORIES_DISPLAY_MODE_TILES) {
            stories_changeTitle(-5); // carousel: 5 stories at once
        }
    }
}

void stories_down(void) {
    if (stories_isEmpty()) {
        return;
    }

    if (storyAutoplay || storiesNightModePlaying) {
        stories_showTimeline();
    } else {
        if (storyActionKey[0] == '\0' && storiesDiplayMode == STORIES_DISPLAY_MODE_TILES) {
            stories_changeTitle(5);
        }
    }
}

void stories_rewind(double time) {
    storyTime = audio_getPosition() + time;
    double audioDuration = audio_getDuration();
    if (audioDuration > 0 && storyTime >= audioDuration) {
        if (callback_stories_audio_hook != NULL) {
            callback_stories_audio_hook();
            return;
        }
        storyTime = audioDuration - 1.0;
    } else if (storyTime < 0) {
        storyTime = 0;
    }
    audio_setPosition(storyTime);
}

void stories_next(void) {
    if (stories_isEmpty()) {
        return;
    }

    if (storyAutoplay || storiesNightModePlaying) {
        stories_rewind(10);
        stories_showTimeline();
    } else {
        if (storyActionKey[0] == '\0') {
            stories_changeTitle(1);
        } else {
            stories_readAction(1);
        }
    }
}

void stories_previous(void) {
    if (stories_isEmpty()) {
        return;
    }

    if (storyAutoplay || storiesNightModePlaying) {
        stories_rewind(-10);
        stories_showTimeline();
    } else {
        if (storyActionKey[0] == '\0') {
            stories_changeTitle(-1);
        } else {
            stories_readAction(-1);
        }
    }
}

void stories_forceRefreshScreen(void) {
    if (applock_isLockRecentlyChanged() || applock_isUnlocking() || app_volume_isShowed() || app_brightness_isShowed()) {
        display_setScreen(true);
    } else {
        display_setScreen(storyScreenEnabled);
    }
    video_applyToVideo();
}

void stories_menu(void) {
    if (stories_isEmpty() || storiesNightModePlaying) {
        return;
    }

    if (storyActionKey[0] == '\0') {
        if (storiesDiplayMode == STORIES_DISPLAY_MODE_SINGLE) {
            stories_setMode(STORIES_DISPLAY_MODE_TILES);
        } else {
            stories_setMode(STORIES_DISPLAY_MODE_SINGLE);
        }
    } else {
        stories_saveCurrentSession();
        callback_stories_reset();
    }
}

void stories_ok() {
    if (stories_isEmpty()) {
        return;
    }

    if (storiesNightModePlaying) {
        stories_showTimeline();
        return;
    }

    if (storyActionKey[0] == '\0') {
        if (library_currentIsFolder()) {
            library_openFolder(storiesList, storiesCount);
            storyIndex = libraryView[libraryViewPos];
            stories_title();
            return;
        }
        stories_load();
    } else {
        if (stories_nightMode_isPlaylistableAudio()) {
            if (stories_nightMode_addToPlaylist()) {
                stories_nightMode_start();
            } else {
                stories_transition("home");
            }
        } else {
            if (storyOkAction) {
                stories_transition("ok");
            } else {
                stories_showTimeline();
            }
        }
    }
}


void stories_autoplay(void) {
    if (!storiesNightModeEnabled && storyJson != NULL && storiesList != NULL) {
        cJSON *stage = stories_getStage();
        if (cJSON_IsString(cJSON_GetObjectItem(stage, "audio"))) {
            library_markListened(storiesList[storyIndex], storyStageKey); // heard to its end
        }
    }
    storyOkAction = true;
    stories_ok();
}


void stories_pause(void) {
    if (stories_isEmpty()) {
        return;
    }
    if (stories_nightMode_isPlaylistableAudio()) {
        stories_nightMode_addToPlaylist();
        stories_nightMode_start();
    } else {
        if (audio_isPlaying()) {
            if (audio_isPaused()) {
                autosleep_lock();
                audio_resume();
            } else {
                stories_autosleep_unlock();
                audio_pause();
            }
            stories_showTimeline();
        }
    }
}

// SELECT: on a cover, adds it to / removes it from the favorites; otherwise play / pause.
void stories_select(void) {
    if (!stories_isEmpty() && !storiesNightModeEnabled && storyActionKey[0] == '\0' && !storyAutoplay && !library_currentIsFolder()) {
        bool favorite = library_toggleFavorite(storiesList, storiesCount, storyIndex);
        if (!audio_playOverlay(favorite ? "/mnt/SDCARD/Saves/.voice/favorite_added.mp3" : "/mnt/SDCARD/Saves/.voice/favorite_removed.mp3")) {
            // no voice installed: the star on the cover says it
        }
        if (storiesDiplayMode == STORIES_DISPLAY_MODE_SINGLE) {
            stories_title_single();
        } else {
            stories_title_tiles();
        }
        return;
    }
    stories_pause();
}

bool stories_home(void) {
    if (stories_isEmpty()) {
        stories_nightMode_reset();
        return true;
    }

    if (storyActionKey[0] == '\0' && !storiesNightModePlaying && library_closeFolder(storiesList, storiesCount)) {
        storyIndex = libraryView[libraryViewPos];
        stories_title();
        return false;
    }

    if (storyActionKey[0] == '\0' || storiesNightModePlaying) {
        callback_stories_audio_hook = NULL;
        audio_free_music();
        stories_nightMode_reset();
        return true;
    } else {
        stories_transition("home");
        return false;
    }
}

void stories_save(void) {
    if (storiesCount == 0) {
        return;
    }

    if (audio_isPlaying()) {
        if (!audio_isPaused()) {
            stories_pause();
        }
    }
    stories_saveSession(APP_SAVEFILE);
}

void stories_reset(void) {
    callback_stories_audio_hook = NULL;
    storyAutoplay = false;
    storyOkAction = true;
    storyStageKey[0] = '\0';
    storyActionKey[0] = '\0';
    storyActionOptionIndex = 0;
    storyTime = 0;
    storyShowTimeline = false;
    storyScreenUpdateTime = 0;
    storyScreenEnableEndTime = 0;
    storyLastPlayingTime = 0;
    storyPlayingTime = 0;
    if (hasInventory) {
        hasInventory = false;
        free(storyInventoryCount);
        storyInventoryCount = NULL;
        storyInventoryCountLength = -1;
    }
    if (storyJson != NULL) {
        cJSON_free(storyJson);
        storyJson = NULL;
    }
    stories_episodeTitles_free();
    stories_title();
}

bool stories_callCallback(void) {
    if (callback_stories_audio_hook != NULL && audio_isFinished()) {
        callback_stories_audio_hook();
        return true;
    }
    return false;
}

void stories_update(void) {
    // story without picture started just after a button: the screen goes off once the buttons are left alone
    if (storyScreenOffPending && !screenhold_active()) {
        storyScreenOffPending = false;
        if (!storyScreenEnabled && display_enabled) {
            display_setScreen(false);
        }
    }
    if (!stories_callCallback()) {
        stories_screenUpdate();
    }
}

// A story is a folder whose name fits the buffers (STR_DIRNAME) and does not start with "." (".Trashes", files of
// macOS, a transfer from Telmi Sync not finished yet ".<name>.partial").
bool stories_isStoryDir(struct dirent *dir) {
    return dir->d_type == DT_DIR && dir->d_name[0] != '.' && strlen(dir->d_name) < STR_DIRNAME;
}

void stories_init(void) {
    if (storiesList != NULL) {
        library_buildView(storiesList, storiesCount);
        return stories_title();
    }
    video_displayImage(SYSTEM_RESOURCES, "loadingStories.png");

    callback_stories_autoplay = &stories_autoplay;
    callback_stories_reset = &stories_reset;
    callback_stories_nightMode = &stories_nightMode_next;

    if (parameters_getStoryDisplayNine()) {
        storiesDiplayMode = STORIES_DISPLAY_MODE_TILES;
    } else {
        storiesDiplayMode = STORIES_DISPLAY_MODE_SINGLE;
    }

    mkdirs(STORIES_SAVES);

    int i = 0;
    DIR *d;
    struct dirent *dir;
    d = opendir(STORIES_RESOURCES);
    if (d == NULL) {
        // no Stories folder on the SD card: created, and the list is empty (readdir(NULL) crashed)
        mkdirs(STORIES_RESOURCES);
        d = opendir(STORIES_RESOURCES);
    }
    if (d == NULL) {
        storiesCount = 0;
        storiesList = NULL;
        storiesHasSaveList = NULL;
        return stories_title();
    }

    while ((dir = readdir(d)) != NULL) {
        if (stories_isStoryDir(dir)) {
            i++;
        }
    }

    storiesCount = i;
    storiesList = (char **) malloc(storiesCount * sizeof(char *));
    storiesHasSaveList = (bool *) malloc(storiesCount * sizeof(bool));

    if(storiesCount == 0) {
        closedir(d);
        return stories_title();
    }

    rewinddir(d);
    i = 0;
    while ((dir = readdir(d)) != NULL && i < storiesCount) {
        if (stories_isStoryDir(dir)) {
            storiesList[i] = (char *) malloc(STR_DIRNAME);
            strcpy(storiesList[i], dir->d_name);
            i++;
        }
    }
    closedir(d);

    sort(storiesList, storiesCount);

    for (int j = 0; j < storiesCount; ++j) {
        storiesHasSaveList[j] = false;
    }

    d = opendir(STORIES_SAVES);
    if (d != NULL) {
        while ((dir = readdir(d)) != NULL) {
            if (dir->d_type == DT_REG) {
                int sIndex = stories_getStoryIndex(dir->d_name);
                if(sIndex != -1) {
                    storiesHasSaveList[sIndex] = true;
                }
            }
        }
        closedir(d);
    }

    library_load(STORIES_RESOURCES, storiesList, storiesCount);
    library_buildView(storiesList, storiesCount);

    if (stories_loadSession(APP_SAVEFILE)) {
        if (storiesNightModeEnabled) {
            return stories_nightMode_resume();
        } else if (storyActionKey[0] != '\0') {
            return stories_load();
        }
    }
    stories_title();
}

// Forgets the stories list: it is read again from the SD card the next time the app opens
// (stories sent or deleted over Wi-Fi). Call only from the app selector, no story open.
void stories_invalidateList(void) {
    if (storiesList != NULL) {
        for (int i = 0; i < storiesCount; i++) {
            free(storiesList[i]);
        }
        free(storiesList);
        storiesList = NULL;
    }
    free(storiesHasSaveList);
    storiesHasSaveList = NULL;
    storiesCount = 0;
    library_free();
}

// Folder name of the story being listened to (listening statistics). False if none.
bool stories_getCurrentStoryDir(char *out, size_t size) {
    const char *path = NULL;
    if (storiesNightModeEnabled && storiesNightModePlaying &&
        storiesNightModeIndex >= 0 && storiesNightModeIndex < MAX_STORIES_NIGHT_MODE) {
        path = storiesNightModePlaylist[storiesNightModeIndex];
    }
    if (path != NULL && strncmp(path, STORIES_RESOURCES, strlen(STORIES_RESOURCES)) == 0) {
        const char *dir = path + strlen(STORIES_RESOURCES);
        size_t len = strcspn(dir, "/");
        if (len == 0 || len >= size) {
            return false;
        }
        memcpy(out, dir, len);
        out[len] = '\0';
        return true;
    }
    if (!storiesNightModeEnabled && storyJson != NULL && storiesList != NULL && storyIndex >= 0 && storyIndex < storiesCount) {
        snprintf(out, size, "%s", storiesList[storyIndex]);
        return true;
    }
    return false;
}

void stories_initNightMode(void) {
    storiesNightModeEnabled = true;
    libraryViewMode = LIBRARY_VIEW_ALL;
    stories_init();
}

void stories_initAll(void) {
    storiesNightModeEnabled = false;
    if (libraryViewMode == LIBRARY_VIEW_RESUME) {
        libraryViewMode = LIBRARY_VIEW_ALL;
        libraryViewPos = 0;
    }
    stories_init();
}

// Menu "Reprendre": the last story listened to, then the favorites.
void stories_initResume(void) {
    storiesNightModeEnabled = false;
    libraryViewMode = LIBRARY_VIEW_RESUME;
    libraryViewPos = 0;
    stories_init();
}

#endif // STORYTELLER_STORIES_HELPER__