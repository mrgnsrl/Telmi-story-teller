#ifndef STORYTELLER_APP_QUICKMENU__
#define STORYTELLER_APP_QUICKMENU__

#include <arpa/inet.h>
#include <math.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "./app_care.h"
#include "./app_autosleep.h"
#include "./app_parameters.h"
#include "./app_volume.h"
#include "./sdl_helper.h"

//
// Quick menu, opened by holding START + SELECT together for 3 seconds: switch the Wi-Fi on or off
// (until the automatic Wi-Fi mode changes by itself), see what Telmi Sync needs to connect, and change
// the console settings without a computer.
// UP / DOWN choose, A validates, B / X / Y / START + SELECT close. Playback goes on underneath.
// Settings page: UP / DOWN choose, LEFT / RIGHT (or A) change the value, saved at once; B goes back.
// The settings page asks first for a 4-digit code (parameter settingsCode, 6927 by default, set in Telmi Sync;
// -1 = no code): UP / DOWN change a digit, LEFT / RIGHT move, A checks it. Asked again each time the menu opens.
//

#define QUICKMENU_WIFI 0
#define QUICKMENU_SETTINGS 1
#define QUICKMENU_CLOSE 2
#define QUICKMENU_COUNT 3
#define QUICKMENU_TOKEN_PATH "/mnt/SDCARD/Saves/.remoteToken"

static bool quickmenuOpen = false;
static int quickmenuIndex = 0;
static char quickmenuAddress[32] = {'\0'};
static char quickmenuCode[8] = {'\0'};
static long int quickmenuRefreshed = 0;
// the screen stays on while the menu is open; closed by itself after 10 minutes without a button
#define QUICKMENU_IDLE_CLOSE 600
static long int quickmenuLastAction = 0;
static bool quickmenuSettings = false;
static bool quickmenuCodePage = false;
static bool quickmenuUnlocked = false;
static bool quickmenuCodeWrong = false;
static int quickmenuDigits[4] = {0, 0, 0, 0};
static int quickmenuDigit = 0;
static int quickmenuSettingIndex = 0;
static int quickmenuSettingFirst = 0;

//
// Settings that can be changed on the console. Each one is a list of allowed values (as stored in
// Saves/.parameters) shown with a label; the current value snaps to the nearest one.
//
#define QM_FRACTION 0  // 0.1 .. 1.0 shown as a percentage
#define QM_MINUTES 1   // 0 = off
#define QM_SECONDS 2
#define QM_CHOICE 3    // index in the labels
#define QM_BOOL 4      // stored true / false
#define QM_BOOL_NOT 5  // stored as "disable..." : shown the other way round
#define QM_COUNT 6      // a number of episodes
#define QM_MAX_VALUES 10

typedef struct {
    const char *label;
    const char *key;
    int kind;
    int count;
    double values[QM_MAX_VALUES];
    const char *names[QM_MAX_VALUES];
} QuickSetting;

static const QuickSetting quickSettings[] = {
    {"Volume maximum", "audioVolumeMax", QM_FRACTION, 9, {0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0}},
    {"Volume au démarrage", "audioVolumeStartup", QM_FRACTION, 10, {0.1, 0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0}},
    {"Luminosité maximum", "screenBrightnessMax", QM_FRACTION, 9, {0.2, 0.3, 0.4, 0.5, 0.6, 0.7, 0.8, 0.9, 1.0}},
    {"Minuterie de sommeil", "sleepTimerMinutes", QM_MINUTES, 8, {0, 10, 15, 20, 30, 45, 60, 90}},
    {"Durée de la veilleuse", "nightLightMinutes", QM_MINUTES, 8, {10, 15, 20, 30, 45, 60, 90, 120}},
    {"Extinction de l'écran", "screenOnInactivityTime", QM_SECONDS, 6, {30, 60, 120, 180, 300, 600}},
    {"Son du haut-parleur", "speakerProfile", QM_CHOICE, 5, {0, 1, 2, 3, 4}, {"original", "adouci", "très adouci", "grand HP", "grand HP + basses"}},
    {"Wi-Fi automatique", "wifiMode", QM_CHOICE, 3, {3, 1, 0}, {"à la demande", "en charge", "toujours"}},
    {"Affichage des histoires", "storyDisplayTiles", QM_CHOICE, 2, {0, 1}, {"grille", "carrousel"}},
    {"Mode nuit", "storyDisableNightMode", QM_BOOL_NOT, 2, {0, 1}},
    {"Mode nuit : épisodes", "nightModeEpisodes", QM_COUNT, 8, {1, 2, 3, 4, 5, 6, 8, 16}},
    {"Mode nuit : durée", "nightModeMinutes", QM_MINUTES, 9, {0, 15, 20, 30, 45, 60, 90, 120, 180}},
    {"Barre de progression", "storyDisableTimeline", QM_BOOL_NOT, 2, {0, 1}},
    {"Répétition (musique)", "musicDisableRepeatModes", QM_BOOL_NOT, 2, {0, 1}},
};
#define QUICKSETTINGS_COUNT ((int) (sizeof(quickSettings) / sizeof(quickSettings[0])))
#define QUICKSETTINGS_ROWS 6

// Current value of a setting, as stored.
static double quicksetting_current(int i) {
    const char *key = quickSettings[i].key;
    if (strcmp(key, "audioVolumeMax") == 0) return app_parameters_audioVolumeMax;
    if (strcmp(key, "audioVolumeStartup") == 0) return app_parameters_audioVolumeStartup;
    if (strcmp(key, "screenBrightnessMax") == 0) return app_parameters_screenBrightnessMax;
    if (strcmp(key, "sleepTimerMinutes") == 0) return app_parameters_sleepTimerMinutes;
    if (strcmp(key, "nightLightMinutes") == 0) return app_parameters_nightLightMinutes;
    if (strcmp(key, "screenOnInactivityTime") == 0) return app_parameters_screenOnInactivityTime;
    if (strcmp(key, "speakerProfile") == 0) return app_parameters_speakerProfile;
    if (strcmp(key, "wifiMode") == 0) return app_parameters_wifiMode;
    if (strcmp(key, "storyDisplayTiles") == 0) return app_parameters_storyDisplayTiles ? 1 : 0;
    if (strcmp(key, "storyDisableNightMode") == 0) return app_parameters_storyDisableNightMode ? 1 : 0;
    if (strcmp(key, "nightModeEpisodes") == 0) return app_parameters_nightModeEpisodes;
    if (strcmp(key, "nightModeMinutes") == 0) return app_parameters_nightModeMinutes;
    if (strcmp(key, "storyDisableTimeline") == 0) return app_parameters_storyDisableTimeline ? 1 : 0;
    if (strcmp(key, "musicDisableRepeatModes") == 0) return app_parameters_musicDisableRepeatModes ? 1 : 0;
    return 0;
}

// Position of the current value in the allowed list (nearest one).
static int quicksetting_position(int i) {
    const QuickSetting *q = &quickSettings[i];
    double v = quicksetting_current(i);
    int best = 0;
    for (int k = 1; k < q->count; k++) {
        if (fabs(q->values[k] - v) < fabs(q->values[best] - v)) {
            best = k;
        }
    }
    return best;
}

static void quicksetting_text(int i, char *out, size_t size) {
    const QuickSetting *q = &quickSettings[i];
    double v = q->values[quicksetting_position(i)];
    switch (q->kind) {
        case QM_FRACTION:
            snprintf(out, size, "%d %%", (int) (v * 100 + 0.5));
            break;
        case QM_MINUTES:
            if (v <= 0) {
                snprintf(out, size, "%s", strcmp(q->key, "nightModeMinutes") == 0 ? "sans limite" : "désactivée");
            } else if (v >= 60 && (int) v % 60 == 0) {
                snprintf(out, size, "%d h", (int) v / 60);
            } else if (v > 60) {
                snprintf(out, size, "%d h %02d", (int) v / 60, (int) v % 60);
            } else {
                snprintf(out, size, "%d min", (int) v);
            }
            break;
        case QM_SECONDS:
            if (v < 60) {
                snprintf(out, size, "%d s", (int) v);
            } else {
                snprintf(out, size, "%d min", (int) v / 60);
            }
            break;
        case QM_COUNT:
            if ((int) v >= NIGHT_MODE_EPISODES_MAX) {
                snprintf(out, size, "%d (maximum)", (int) v);
            } else {
                snprintf(out, size, "%d", (int) v);
            }
            break;
        case QM_CHOICE:
            snprintf(out, size, "%s", q->names[quicksetting_position(i)]);
            break;
        case QM_BOOL:
            snprintf(out, size, "%s", v != 0 ? "oui" : "non");
            break;
        default: // QM_BOOL_NOT
            snprintf(out, size, "%s", v != 0 ? "désactivé" : "activé");
            break;
    }
}

static void quicksetting_change(int i, int step) {
    const QuickSetting *q = &quickSettings[i];
    int k = quicksetting_position(i) + step;
    if (q->kind == QM_CHOICE || q->kind == QM_BOOL || q->kind == QM_BOOL_NOT) {
        k = (k + q->count) % q->count; // choices go round
    } else if (k < 0 || k >= q->count) {
        return; // numbers stop at both ends
    }
    double v = q->values[k];
    parameters_set(q->key, v, q->kind == QM_BOOL || q->kind == QM_BOOL_NOT || strcmp(q->key, "storyDisplayTiles") == 0);
    // apply what is not read again at each use
    autosleep_setTimes(parameters_getScreenOnInactivityTime(), parameters_getScreenOffInactivityTime());
    audio_setSpeakerProfile(parameters_getSpeakerProfile());
    if (settings.brightness > parameters_getScreenBrightnessMax()) {
        settings_setBrightness(parameters_getScreenBrightnessMax(), true, false);
    }
    if (app_volume_getCurrent() > parameters_getAudioVolumeMax()) {
        settings_setVolume(parameters_getAudioVolumeMax(), true);
    }
}

static void quickmenu_textAt(const char *text, TTF_Font *font, SDL_Color color, int x, int y, bool right) {
    SDL_Surface *surface = TTF_RenderUTF8_Blended(font, text, color);
    if (surface != NULL) {
        SDL_BlitSurface(surface, NULL, screen, &(SDL_Rect) {right ? x - surface->w : x, y});
        SDL_FreeSurface(surface);
    }
}

static void quickmenu_drawSettings(void) {
    SDL_Color light = {224, 214, 238}, dim = {167, 150, 196}, dark = {37, 16, 58};
    SDL_FillRect(screen, &(SDL_Rect) {60, 40, 520, 400}, SDL_MapRGB(screen->format, 37, 16, 58));
    SDL_FillRect(screen, &(SDL_Rect) {60, 40, 520, 4}, SDL_MapRGB(screen->format, 255, 181, 0));
    video_screenText("Paramètres", fontBold24, colorOrange, 58);
    if (quickmenuSettingIndex < quickmenuSettingFirst) {
        quickmenuSettingFirst = quickmenuSettingIndex;
    } else if (quickmenuSettingIndex >= quickmenuSettingFirst + QUICKSETTINGS_ROWS) {
        quickmenuSettingFirst = quickmenuSettingIndex - QUICKSETTINGS_ROWS + 1;
    }
    for (int r = 0; r < QUICKSETTINGS_ROWS && quickmenuSettingFirst + r < QUICKSETTINGS_COUNT; r++) {
        int i = quickmenuSettingFirst + r, y = 108 + r * 46;
        bool selected = i == quickmenuSettingIndex;
        if (selected) {
            SDL_FillRect(screen, &(SDL_Rect) {76, y - 6, 488, 40}, SDL_MapRGB(screen->format, 255, 181, 0));
        }
        char value[48], shown[56];
        quicksetting_text(i, value, sizeof(value));
        snprintf(shown, sizeof(shown), selected ? "<  %s  >" : "%s", value);
        quickmenu_textAt(quickSettings[i].label, fontRegular18, selected ? dark : light, 90, y + 2, false);
        quickmenu_textAt(shown, fontBold18, selected ? dark : colorOrange, 550, y + 2, true);
    }
    // scroll bar on the right when the list is longer than the box
    int barH = 276 * QUICKSETTINGS_ROWS / QUICKSETTINGS_COUNT;
    int barY = 102 + (276 - barH) * quickmenuSettingFirst / (QUICKSETTINGS_COUNT - QUICKSETTINGS_ROWS);
    SDL_FillRect(screen, &(SDL_Rect) {568, 102, 4, 276}, SDL_MapRGB(screen->format, 70, 45, 98));
    SDL_FillRect(screen, &(SDL_Rect) {568, barY, 4, barH}, SDL_MapRGB(screen->format, 167, 150, 196));
    video_screenText("Gauche / droite : changer     B : retour", fontRegular16, dim, 404);
}

static void quickmenu_readInfo(void) {
    quickmenuAddress[0] = '\0';
    struct ifaddrs *list = NULL;
    if (getifaddrs(&list) == 0) {
        for (struct ifaddrs *a = list; a != NULL; a = a->ifa_next) {
            if (a->ifa_addr != NULL && a->ifa_addr->sa_family == AF_INET && strcmp(a->ifa_name, "wlan0") == 0) {
                inet_ntop(AF_INET, &((struct sockaddr_in *) a->ifa_addr)->sin_addr, quickmenuAddress, sizeof(quickmenuAddress));
            }
        }
        freeifaddrs(list);
    }
    quickmenuCode[0] = '\0';
    FILE *fp = fopen(QUICKMENU_TOKEN_PATH, "r");
    if (fp != NULL) {
        if (fgets(quickmenuCode, sizeof(quickmenuCode), fp) == NULL) {
            quickmenuCode[0] = '\0';
        }
        fclose(fp);
        quickmenuCode[strcspn(quickmenuCode, "\r\n ")] = '\0';
    }
    quickmenuRefreshed = get_time();
}

static void quickmenu_drawCode(void) {
    SDL_Color light = {224, 214, 238}, dim = {167, 150, 196}, dark = {37, 16, 58};
    SDL_FillRect(screen, &(SDL_Rect) {80, 70, 480, 340}, SDL_MapRGB(screen->format, 37, 16, 58));
    SDL_FillRect(screen, &(SDL_Rect) {80, 70, 480, 4}, SDL_MapRGB(screen->format, 255, 181, 0));
    video_screenText("Code parent", fontBold24, colorOrange, 92);
    video_screenText("Pour ouvrir les paramètres", fontRegular18, dim, 132);
    for (int d = 0; d < 4; d++) {
        int x = 320 - 2 * 70 + d * 70 + 6;
        bool selected = d == quickmenuDigit;
        SDL_FillRect(screen, &(SDL_Rect) {x, 182, 58, 72},
                     selected ? SDL_MapRGB(screen->format, 255, 181, 0) : SDL_MapRGB(screen->format, 70, 45, 98));
        char digit[2] = {(char) ('0' + quickmenuDigits[d]), '\0'};
        SDL_Surface *surface = TTF_RenderUTF8_Blended(fontBold24, digit, selected ? dark : light);
        if (surface != NULL) {
            SDL_BlitSurface(surface, NULL, screen, &(SDL_Rect) {x + 29 - surface->w / 2, 218 - surface->h / 2});
            SDL_FreeSurface(surface);
        }
    }
    if (quickmenuCodeWrong) {
        video_screenText("Code incorrect", fontBold18, colorRed, 276);
    }
    video_screenText("Haut / bas : chiffre     Gauche / droite : bouger", fontRegular16, dim, 336);
    video_screenText("A : valider     B : retour", fontRegular16, dim, 362);
}

static void quickmenu_draw(void) {
    if (!quickmenuOpen) {
        return;
    }
    if (quickmenuSettings) {
        quickmenu_drawSettings();
        return;
    }
    if (quickmenuCodePage) {
        quickmenu_drawCode();
        return;
    }
    SDL_Color light = {224, 214, 238}, dim = {167, 150, 196};
    SDL_FillRect(screen, &(SDL_Rect) {80, 70, 480, 340}, SDL_MapRGB(screen->format, 37, 16, 58));
    SDL_FillRect(screen, &(SDL_Rect) {80, 70, 480, 4}, SDL_MapRGB(screen->format, 255, 181, 0));
    video_screenText("Menu rapide", fontBold24, colorOrange, 92);

    bool available = care_wifiAvailable();
    char wifi[64];
    if (!available) {
        snprintf(wifi, sizeof(wifi), DEVICE_ID == MIYOO283 ? "Pas de Wi-Fi sur cette console" : "Wi-Fi non configuré");
    } else {
        int left = care_wifiMinutesLeft();
        if (care_wifiIsOn() && left > 0) {
            snprintf(wifi, sizeof(wifi), "Wi-Fi : activé (%d min)", left);
        } else {
            snprintf(wifi, sizeof(wifi), "Wi-Fi : %s", care_wifiIsOn() ? "activé" : "désactivé");
        }
    }
    const char *labels[QUICKMENU_COUNT] = {wifi, "Paramètres", "Fermer"};
    for (int i = 0; i < QUICKMENU_COUNT; i++) {
        int y = 136 + i * 52;
        if (i == quickmenuIndex) {
            SDL_FillRect(screen, &(SDL_Rect) {110, y - 8, 420, 44}, SDL_MapRGB(screen->format, 255, 181, 0));
        }
        video_screenText(labels[i], fontBold20, i == quickmenuIndex ? (SDL_Color) {37, 16, 58} : light, y);
    }

    if (available && care_wifiIsOn()) {
        char line[96];
        if (quickmenuAddress[0] != '\0') {
            snprintf(line, sizeof(line), "Adresse : %s", quickmenuAddress);
        } else {
            snprintf(line, sizeof(line), "Connexion au réseau...");
        }
        video_screenText(line, fontRegular18, dim, 300);
        if (quickmenuCode[0] != '\0') {
            snprintf(line, sizeof(line), "Code d'accès : %s", quickmenuCode);
            video_screenText(line, fontRegular18, dim, 326);
        }
    } else if (!available && DEVICE_ID != MIYOO283) {
        video_screenText("Réseau à choisir dans Telmi Sync", fontRegular18, dim, 300);
    }
    video_screenText("A : valider     B : fermer", fontRegular16, dim, 372);
}

bool quickmenu_isOpen(void) {
    return quickmenuOpen;
}

void quickmenu_open(void) {
    screenhold_for(5);
    quickmenuLastAction = get_time();
    quickmenuOpen = true;
    quickmenuSettings = false;
    quickmenuCodePage = false;
    quickmenuUnlocked = false;
    quickmenuIndex = care_wifiAvailable() ? QUICKMENU_WIFI : QUICKMENU_SETTINGS;
    quickmenu_readInfo();
    video_overlayHook = quickmenu_draw;
    display_setScreen(true);
    autosleep_keepAwake();
}

void quickmenu_close(void) {
    quickmenuOpen = false;
    quickmenuSettings = false;
    quickmenuCodePage = false;
    quickmenuUnlocked = false;
    video_overlayHook = NULL;
}

void quickmenu_up(void) {
    quickmenuLastAction = get_time();
    autosleep_keepAwake();
    if (quickmenuCodePage) {
        quickmenuDigits[quickmenuDigit] = (quickmenuDigits[quickmenuDigit] + 1) % 10;
        quickmenuCodeWrong = false;
        return;
    }
    if (quickmenuSettings) {
        quickmenuSettingIndex = (quickmenuSettingIndex + QUICKSETTINGS_COUNT - 1) % QUICKSETTINGS_COUNT;
        return;
    }
    quickmenuIndex = (quickmenuIndex + QUICKMENU_COUNT - 1) % QUICKMENU_COUNT;
}

void quickmenu_down(void) {
    quickmenuLastAction = get_time();
    autosleep_keepAwake();
    if (quickmenuCodePage) {
        quickmenuDigits[quickmenuDigit] = (quickmenuDigits[quickmenuDigit] + 9) % 10;
        quickmenuCodeWrong = false;
        return;
    }
    if (quickmenuSettings) {
        quickmenuSettingIndex = (quickmenuSettingIndex + 1) % QUICKSETTINGS_COUNT;
        return;
    }
    quickmenuIndex = (quickmenuIndex + 1) % QUICKMENU_COUNT;
}

void quickmenu_left(void) {
    quickmenuLastAction = get_time();
    autosleep_keepAwake();
    if (quickmenuCodePage) {
        quickmenuDigit = (quickmenuDigit + 3) % 4;
        return;
    }
    if (quickmenuSettings) {
        quicksetting_change(quickmenuSettingIndex, -1);
    }
}

void quickmenu_right(void) {
    quickmenuLastAction = get_time();
    autosleep_keepAwake();
    if (quickmenuCodePage) {
        quickmenuDigit = (quickmenuDigit + 1) % 4;
        return;
    }
    if (quickmenuSettings) {
        quicksetting_change(quickmenuSettingIndex, 1);
    }
}

// B / X / Y: from the settings page back to the menu, else close.
void quickmenu_back(void) {
    quickmenuLastAction = get_time();
    if (quickmenuCodePage) {
        quickmenuCodePage = false;
    } else if (quickmenuSettings) {
        quickmenuSettings = false;
    } else {
        quickmenu_close();
    }
}

void quickmenu_ok(void) {
    quickmenuLastAction = get_time();
    autosleep_keepAwake();
    if (quickmenuSettings) {
        quicksetting_change(quickmenuSettingIndex, 1);
        return;
    }
    if (quickmenuCodePage) {
        int code = quickmenuDigits[0] * 1000 + quickmenuDigits[1] * 100 + quickmenuDigits[2] * 10 + quickmenuDigits[3];
        if (code != parameters_getSettingsCode()) {
            quickmenuCodeWrong = true;
            quickmenuDigits[0] = quickmenuDigits[1] = quickmenuDigits[2] = quickmenuDigits[3] = 0;
            quickmenuDigit = 0;
            return;
        }
        quickmenuCodePage = false;
        quickmenuUnlocked = true;
    } else if (quickmenuIndex == QUICKMENU_SETTINGS && !quickmenuUnlocked && parameters_getSettingsCode() >= 0) {
        quickmenuCodePage = true;
        quickmenuCodeWrong = false;
        quickmenuDigits[0] = quickmenuDigits[1] = quickmenuDigits[2] = quickmenuDigits[3] = 0;
        quickmenuDigit = 0;
        return;
    }
    if (quickmenuIndex == QUICKMENU_SETTINGS) { // code right, already given since the menu opened, or no code
        quickmenuSettings = true;
        quickmenuSettingIndex = 0;
        quickmenuSettingFirst = 0;
        return;
    }
    if (quickmenuIndex == QUICKMENU_WIFI && care_wifiAvailable()) {
        care_wifiSet(!care_wifiIsOn());
        quickmenuAddress[0] = '\0';
    } else {
        quickmenu_close();
    }
}

// Once per second while open: the address appears once the Wi-Fi is connected. True = redraw.
bool quickmenu_tick(void) {
    if (!quickmenuOpen) {
        return false;
    }
    if (get_time() - quickmenuLastAction >= QUICKMENU_IDLE_CLOSE) {
        quickmenu_close();
        return true;
    }
    autosleep_keepAwake(); // no screen sleep in the menu (the settings are read on the screen)
    screenhold_for(3);
    if (get_time() - quickmenuRefreshed < 2) {
        return false;
    }
    char before[32];
    snprintf(before, sizeof(before), "%s", quickmenuAddress);
    quickmenu_readInfo();
    return strcmp(before, quickmenuAddress) != 0;
}

#endif // STORYTELLER_APP_QUICKMENU__
