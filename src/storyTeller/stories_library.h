#ifndef STORYTELLER_STORIES_LIBRARY__
#define STORYTELLER_STORIES_LIBRARY__

#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "utils/json.h"
#include "utils/str.h"

//
// How the stories list is shown to the child, on top of the sorted list of story folders:
//  - VIEW_ALL: every story, the packs of a same series (metadata.json "series", written by Telmi Sync for podcast
//    packs) gathered in one folder tile;
//  - VIEW_SERIES: the stories of one folder;
//  - VIEW_RESUME: the last story listened to, then the favorites (menu "Reprendre").
// Also keeps the favorites (Saves/.favorites) and the episodes already listened to (Saves/.listened).
//

#define LIBRARY_VIEW_ALL 0
#define LIBRARY_VIEW_SERIES 1
#define LIBRARY_VIEW_RESUME 2

#define LIBRARY_FAVORITES_PATH "/mnt/SDCARD/Saves/.favorites"
#define LIBRARY_LAST_STORY_PATH "/mnt/SDCARD/Saves/.lastStory"
#define LIBRARY_LISTENED_PATH "/mnt/SDCARD/Saves/.listened"
#define LIBRARY_SERIES_MAX 96
#define LIBRARY_LABEL_MAX 16
#define LIBRARY_TITLE_MAX 128

static char **librarySeries = NULL;   // per story, "" when it has no series
static char **libraryLabels = NULL;   // per story, metadata.json "seasonLabel" ("S01", "2026 E"), "" when none
static char **libraryTitles = NULL;   // per story, metadata.json "title"
static bool *libraryFavorites = NULL; // per story
static int *libraryView = NULL;       // story indexes shown
static bool *libraryViewFolder = NULL;
static int libraryViewCount = 0;
static int libraryViewPos = 0;
static int libraryViewMode = LIBRARY_VIEW_ALL;
static char libraryViewSeries[LIBRARY_SERIES_MAX] = {'\0'};
static cJSON *libraryListened = NULL;

static void library_freeStrings(char ***strings) {
    if (*strings != NULL) {
        for (int i = 0; (*strings)[i] != NULL; i++) {
            free((*strings)[i]);
        }
        free(*strings);
        *strings = NULL;
    }
}

static void library_free(void) {
    library_freeStrings(&librarySeries);
    library_freeStrings(&libraryLabels);
    library_freeStrings(&libraryTitles);
    free(libraryFavorites);
    libraryFavorites = NULL;
    free(libraryView);
    libraryView = NULL;
    free(libraryViewFolder);
    libraryViewFolder = NULL;
    libraryViewCount = 0;
    libraryViewPos = 0;
}

static int library_indexOf(char **list, int count, const char *name) {
    for (int i = 0; i < count; i++) {
        if (strcmp(list[i], name) == 0) {
            return i;
        }
    }
    return -1;
}

// Reads the series of every story and the favorites. list: sorted story folders.
static void library_load(const char *storiesRoot, char **list, int count) {
    library_free();
    librarySeries = (char **) calloc((size_t) count + 1, sizeof(char *));
    libraryLabels = (char **) calloc((size_t) count + 1, sizeof(char *));
    libraryTitles = (char **) calloc((size_t) count + 1, sizeof(char *));
    libraryFavorites = (bool *) calloc((size_t) count + 1, sizeof(bool));
    libraryView = (int *) calloc((size_t) count + 1, sizeof(int));
    libraryViewFolder = (bool *) calloc((size_t) count + 1, sizeof(bool));
    for (int i = 0; i < count; i++) {
        char path[STR_MAX * 2];
        snprintf(path, sizeof(path), "%s%s/metadata.json", storiesRoot, list[i]);
        librarySeries[i] = (char *) calloc(LIBRARY_SERIES_MAX, 1);
        libraryLabels[i] = (char *) calloc(LIBRARY_LABEL_MAX, 1);
        libraryTitles[i] = (char *) calloc(LIBRARY_TITLE_MAX, 1);
        cJSON *metadata = json_load(path);
        cJSON *series = cJSON_GetObjectItem(metadata, "series");
        if (cJSON_IsString(series)) {
            snprintf(librarySeries[i], LIBRARY_SERIES_MAX, "%s", series->valuestring);
        }
        cJSON *label = cJSON_GetObjectItem(metadata, "seasonLabel");
        if (cJSON_IsString(label)) {
            snprintf(libraryLabels[i], LIBRARY_LABEL_MAX, "%s", label->valuestring);
        }
        cJSON *title = cJSON_GetObjectItem(metadata, "title");
        if (cJSON_IsString(title)) {
            snprintf(libraryTitles[i], LIBRARY_TITLE_MAX, "%s", title->valuestring);
        }
        cJSON_Delete(metadata);
    }
    cJSON *favorites = json_load(LIBRARY_FAVORITES_PATH);
    cJSON *f;
    cJSON_ArrayForEach(f, favorites) {
        int i = cJSON_IsString(f) ? library_indexOf(list, count, f->valuestring) : -1;
        if (i >= 0) {
            libraryFavorites[i] = true;
        }
    }
    cJSON_Delete(favorites);
}

static int library_seriesCount(int count, const char *series) {
    int n = 0;
    for (int i = 0; i < count; i++) {
        if (strcmp(librarySeries[i], series) == 0) {
            n++;
        }
    }
    return n;
}

static void library_viewAdd(int index, bool folder) {
    libraryView[libraryViewCount] = index;
    libraryViewFolder[libraryViewCount] = folder;
    libraryViewCount++;
}

static void library_buildView(char **list, int count) {
    libraryViewCount = 0;
    if (librarySeries == NULL) {
        return;
    }
    if (libraryViewMode == LIBRARY_VIEW_RESUME) {
        char last[STR_MAX] = {'\0'};
        FILE *fp = fopen(LIBRARY_LAST_STORY_PATH, "r");
        if (fp != NULL) {
            if (fgets(last, sizeof(last), fp) != NULL) {
                last[strcspn(last, "\r\n")] = '\0';
            }
            fclose(fp);
        }
        int lastIndex = last[0] ? library_indexOf(list, count, last) : -1;
        if (lastIndex >= 0) {
            library_viewAdd(lastIndex, false);
        }
        for (int i = 0; i < count; i++) {
            if (libraryFavorites[i] && i != lastIndex) {
                library_viewAdd(i, false);
            }
        }
    } else if (libraryViewMode == LIBRARY_VIEW_SERIES) {
        for (int i = 0; i < count; i++) {
            if (strcmp(librarySeries[i], libraryViewSeries) == 0) {
                library_viewAdd(i, false);
            }
        }
    } else {
        for (int i = 0; i < count; i++) {
            if (librarySeries[i][0] == '\0' || library_seriesCount(count, librarySeries[i]) < 2) {
                library_viewAdd(i, false);
                continue;
            }
            bool first = true;
            for (int j = 0; j < i; j++) {
                if (strcmp(librarySeries[j], librarySeries[i]) == 0) {
                    first = false;
                    break;
                }
            }
            if (first) {
                library_viewAdd(i, true);
            }
        }
    }
    if (libraryViewPos >= libraryViewCount) {
        libraryViewPos = libraryViewCount > 0 ? libraryViewCount - 1 : 0;
    }
}

// Places the view on a story: opens its folder when it is hidden inside one (VIEW_ALL only).
static void library_showStory(char **list, int count, int index) {
    for (int v = 0; v < libraryViewCount; v++) {
        if (libraryView[v] == index && !libraryViewFolder[v]) {
            libraryViewPos = v;
            return;
        }
    }
    if (libraryViewMode == LIBRARY_VIEW_ALL && librarySeries != NULL && index >= 0 && index < count && librarySeries[index][0]) {
        libraryViewMode = LIBRARY_VIEW_SERIES;
        snprintf(libraryViewSeries, sizeof(libraryViewSeries), "%s", librarySeries[index]);
        library_buildView(list, count);
        for (int v = 0; v < libraryViewCount; v++) {
            if (libraryView[v] == index) {
                libraryViewPos = v;
                return;
            }
        }
    }
}

static const char *library_label(int index) {
    return libraryLabels != NULL && index >= 0 && libraryLabels[index] != NULL ? libraryLabels[index] : "";
}

static const char *library_title(int index) {
    return libraryTitles != NULL && index >= 0 && libraryTitles[index] != NULL ? libraryTitles[index] : "";
}

static const char *library_series(int index) {
    return librarySeries != NULL && index >= 0 && librarySeries[index] != NULL ? librarySeries[index] : "";
}

// inside the folder of a podcast (its name in libraryViewSeries)
static bool library_inFolder(void) {
    return libraryViewMode == LIBRARY_VIEW_SERIES;
}

static bool library_currentIsFolder(void) {
    return libraryViewPos >= 0 && libraryViewPos < libraryViewCount && libraryViewFolder[libraryViewPos];
}

static int library_folderSize(int count, int viewPos) {
    if (viewPos < 0 || viewPos >= libraryViewCount || !libraryViewFolder[viewPos]) {
        return 0;
    }
    return library_seriesCount(count, librarySeries[libraryView[viewPos]]);
}

static void library_openFolder(char **list, int count) {
    if (!library_currentIsFolder()) {
        return;
    }
    snprintf(libraryViewSeries, sizeof(libraryViewSeries), "%s", librarySeries[libraryView[libraryViewPos]]);
    libraryViewMode = LIBRARY_VIEW_SERIES;
    libraryViewPos = 0;
    library_buildView(list, count);
}

// Back from a folder to the whole list, on the folder tile. False if not in a folder.
static bool library_closeFolder(char **list, int count) {
    if (libraryViewMode != LIBRARY_VIEW_SERIES) {
        return false;
    }
    int index = libraryViewPos < libraryViewCount ? libraryView[libraryViewPos] : -1;
    libraryViewMode = LIBRARY_VIEW_ALL;
    library_buildView(list, count);
    for (int v = 0; v < libraryViewCount; v++) {
        if (libraryViewFolder[v] && index >= 0 && strcmp(librarySeries[libraryView[v]], librarySeries[index]) == 0) {
            libraryViewPos = v;
            break;
        }
    }
    return true;
}

static void library_saveFavorites(char **list, int count) {
    cJSON *array = cJSON_CreateArray();
    for (int i = 0; i < count; i++) {
        if (libraryFavorites[i]) {
            cJSON_AddItemToArray(array, cJSON_CreateString(list[i]));
        }
    }
    char *out = cJSON_PrintUnformatted(array);
    if (out != NULL) {
        FILE *fp = fopen(LIBRARY_FAVORITES_PATH ".tmp", "w");
        if (fp != NULL) {
            bool ok = fputs(out, fp) >= 0;
            if (fclose(fp) == 0 && ok) {
                rename(LIBRARY_FAVORITES_PATH ".tmp", LIBRARY_FAVORITES_PATH);
            }
        }
        cJSON_free(out);
    }
    cJSON_Delete(array);
}

// Adds or removes a story from the favorites. Returns the new state.
static bool library_toggleFavorite(char **list, int count, int index) {
    if (libraryFavorites == NULL || index < 0 || index >= count) {
        return false;
    }
    libraryFavorites[index] = !libraryFavorites[index];
    library_saveFavorites(list, count);
    return libraryFavorites[index];
}

static bool library_isFavorite(int index) {
    return libraryFavorites != NULL && index >= 0 && libraryFavorites[index];
}

static void library_setLastStory(const char *dir) {
    FILE *fp = fopen(LIBRARY_LAST_STORY_PATH, "w");
    if (fp != NULL) {
        fprintf(fp, "%s\n", dir);
        fclose(fp);
    }
}

// ---------------------------------------------------------------- episodes already listened to

static cJSON *library_listened(void) {
    if (libraryListened == NULL) {
        libraryListened = json_load(LIBRARY_LISTENED_PATH);
        if (!cJSON_IsObject(libraryListened)) {
            cJSON_Delete(libraryListened);
            libraryListened = cJSON_CreateObject();
        }
    }
    return libraryListened;
}

static bool library_isListened(const char *dir, const char *stageKey) {
    cJSON *stages = cJSON_GetObjectItem(library_listened(), dir);
    cJSON *s;
    cJSON_ArrayForEach(s, stages) {
        if (cJSON_IsString(s) && strcmp(s->valuestring, stageKey) == 0) {
            return true;
        }
    }
    return false;
}

// An audio stage was heard to its end.
static void library_markListened(const char *dir, const char *stageKey) {
    if (dir == NULL || dir[0] == '\0' || stageKey == NULL || stageKey[0] == '\0' || library_isListened(dir, stageKey)) {
        return;
    }
    cJSON *root = library_listened();
    cJSON *stages = cJSON_GetObjectItem(root, dir);
    if (!cJSON_IsArray(stages)) {
        cJSON_DeleteItemFromObject(root, dir);
        stages = cJSON_AddArrayToObject(root, dir);
    }
    cJSON_AddItemToArray(stages, cJSON_CreateString(stageKey));
    char *out = cJSON_PrintUnformatted(root);
    if (out != NULL) {
        FILE *fp = fopen(LIBRARY_LISTENED_PATH ".tmp", "w");
        if (fp != NULL) {
            bool ok = fputs(out, fp) >= 0;
            if (fclose(fp) == 0 && ok) {
                rename(LIBRARY_LISTENED_PATH ".tmp", LIBRARY_LISTENED_PATH);
            }
        }
        cJSON_free(out);
    }
}

/**
 * A menu option leads, with OK, to an episode: true when that episode was already heard.
 * The option stage's "ok" transition points to an action whose option is the episode stage.
 */
static bool library_isOptionListened(const char *dir, cJSON *story, cJSON *optionStage) {
    cJSON *ok = cJSON_GetObjectItem(optionStage, "ok");
    cJSON *actionKey = cJSON_GetObjectItem(ok, "action");
    if (!cJSON_IsString(actionKey)) {
        return false;
    }
    cJSON *action = cJSON_GetObjectItem(cJSON_GetObjectItem(story, "actions"), actionKey->valuestring);
    cJSON *index = cJSON_GetObjectItem(ok, "index");
    cJSON *target = cJSON_GetArrayItem(action, cJSON_IsNumber(index) ? index->valueint : 0);
    cJSON *stageKey = cJSON_GetObjectItem(target, "stage");
    if (!cJSON_IsString(stageKey)) {
        return false;
    }
    cJSON *stage = cJSON_GetObjectItem(cJSON_GetObjectItem(story, "stages"), stageKey->valuestring);
    // the episode itself, not another menu
    return cJSON_IsString(cJSON_GetObjectItem(stage, "audio")) &&
           cJSON_IsTrue(cJSON_GetObjectItem(cJSON_GetObjectItem(stage, "control"), "autoplay")) &&
           library_isListened(dir, stageKey->valuestring);
}

#endif // STORYTELLER_STORIES_LIBRARY__
