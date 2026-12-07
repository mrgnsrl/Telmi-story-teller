#ifndef STORYTELLER_APP_QUICKMENU__
#define STORYTELLER_APP_QUICKMENU__

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#include "./app_care.h"
#include "./sdl_helper.h"

//
// Quick menu, opened by holding START + SELECT together for 3 seconds: switch the Wi-Fi on or off
// (until the automatic Wi-Fi mode changes by itself) and see what Telmi Sync needs to connect.
// UP / DOWN choose, A validates, B / X / Y / START + SELECT close. Playback goes on underneath.
//

#define QUICKMENU_WIFI 0
#define QUICKMENU_CLOSE 1
#define QUICKMENU_COUNT 2
#define QUICKMENU_TOKEN_PATH "/mnt/SDCARD/Saves/.remoteToken"

static bool quickmenuOpen = false;
static int quickmenuIndex = 0;
static char quickmenuAddress[32] = {'\0'};
static char quickmenuCode[8] = {'\0'};
static long int quickmenuRefreshed = 0;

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

static void quickmenu_draw(void) {
    if (!quickmenuOpen) {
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
    const char *labels[QUICKMENU_COUNT] = {wifi, "Fermer"};
    for (int i = 0; i < QUICKMENU_COUNT; i++) {
        int y = 150 + i * 60;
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
        video_screenText(line, fontRegular18, dim, 290);
        if (quickmenuCode[0] != '\0') {
            snprintf(line, sizeof(line), "Code d'accès : %s", quickmenuCode);
            video_screenText(line, fontRegular18, dim, 318);
        }
    } else if (!available && DEVICE_ID != MIYOO283) {
        video_screenText("Réseau à choisir dans Telmi Sync", fontRegular18, dim, 290);
    }
    video_screenText("A : valider     B : fermer", fontRegular16, dim, 372);
}

bool quickmenu_isOpen(void) {
    return quickmenuOpen;
}

void quickmenu_open(void) {
    quickmenuOpen = true;
    quickmenuIndex = care_wifiAvailable() ? QUICKMENU_WIFI : QUICKMENU_CLOSE;
    quickmenu_readInfo();
    video_overlayHook = quickmenu_draw;
    display_setScreen(true);
    autosleep_keepAwake();
}

void quickmenu_close(void) {
    quickmenuOpen = false;
    video_overlayHook = NULL;
}

void quickmenu_up(void) {
    quickmenuIndex = (quickmenuIndex + QUICKMENU_COUNT - 1) % QUICKMENU_COUNT;
}

void quickmenu_down(void) {
    quickmenuIndex = (quickmenuIndex + 1) % QUICKMENU_COUNT;
}

void quickmenu_ok(void) {
    if (quickmenuIndex == QUICKMENU_WIFI && care_wifiAvailable()) {
        care_wifiSet(!care_wifiIsOn());
        quickmenuAddress[0] = '\0';
    } else {
        quickmenu_close();
    }
}

// Once per second while open: the address appears once the Wi-Fi is connected. True = redraw.
bool quickmenu_tick(void) {
    if (!quickmenuOpen || get_time() - quickmenuRefreshed < 2) {
        return false;
    }
    char before[32];
    snprintf(before, sizeof(before), "%s", quickmenuAddress);
    quickmenu_readInfo();
    return strcmp(before, quickmenuAddress) != 0;
}

#endif // STORYTELLER_APP_QUICKMENU__
