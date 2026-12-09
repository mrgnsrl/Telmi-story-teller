#include <SDL2/SDL.h>
#include <SDL2/SDL_image.h>
#include <SDL2/SDL_ttf.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "system/display.h"
#include "utils/file.h"
#include "utils/flags.h"
#include "utils/log.h"

#define SYSTEM_RESOURCES "/mnt/SDCARD/.tmp_update/res/"
#define FALLBACK_FONT "/mnt/SDCARD/.tmp_update/res/Exo2-Bold.ttf"

SDL_Surface *loadImage(const char *name)
{
    char image_path[512];
    sprintf(image_path, "%s%s.png", SYSTEM_RESOURCES, name);
    return IMG_Load(image_path);
}

TTF_Font *loadFont(int size)
{
    return TTF_OpenFont(FALLBACK_FONT, size);
}

#define CONSOLE_NAME_PATH "/mnt/SDCARD/Saves/.remoteName"
#define CONSOLE_NAME_MAX 32

// Name given to the console in Telmi Sync (same file as telmiRemote), "Telmi" when none was set.
static void readConsoleName(char *out, size_t size)
{
    snprintf(out, size, "Telmi");
    FILE *fp = fopen(CONSOLE_NAME_PATH, "r");
    if (fp == NULL)
        return;
    char line[CONSOLE_NAME_MAX + 8];
    if (fgets(line, sizeof(line), fp)) {
        line[strcspn(line, "\r\n")] = '\0';
        if (line[0] != '\0')
            snprintf(out, size, "%s", line);
    }
    fclose(fp);
}

// Rectangle with rounded corners, drawn line by line.
static void fillRoundRect(SDL_Surface *surface, SDL_Rect r, int radius, Uint32 color)
{
    if (radius * 2 > r.h)
        radius = r.h / 2;
    for (int row = 0; row < r.h; row++) {
        int dy = 0;
        if (row < radius)
            dy = radius - row;
        else if (row >= r.h - radius)
            dy = row - (r.h - radius - 1);
        int inset = 0;
        while (dy > 0 && inset < radius && (radius - inset) * (radius - inset) + dy * dy > radius * radius)
            inset++;
        SDL_FillRect(surface, &(SDL_Rect){r.x + inset, r.y + row, r.w - 2 * inset, 1}, color);
    }
}

// The console's name in a pill: a small console pictogram, then the name in orange.
static void drawConsoleName(SDL_Surface *screen, TTF_Font *font, bool right)
{
    char name[CONSOLE_NAME_MAX + 8];
    readConsoleName(name, sizeof(name));
    if (font == NULL)
        return;
    SDL_Surface *text = TTF_RenderUTF8_Blended(font, name, (SDL_Color){255, 181, 0});
    if (text == NULL)
        return;
    int h = 34, w = text->w + 56;
    int x = right ? 640 - 16 - w : 16, y = 14;
    fillRoundRect(screen, (SDL_Rect){x, y, w, h}, 17, SDL_MapRGB(screen->format, 20, 8, 34));
    fillRoundRect(screen, (SDL_Rect){x + 12, y + 7, 18, 20}, 4, SDL_MapRGB(screen->format, 208, 192, 238));
    SDL_FillRect(screen, &(SDL_Rect){x + 15, y + 10, 12, 8}, SDL_MapRGB(screen->format, 37, 16, 58));
    SDL_BlitSurface(text, NULL, screen, &(SDL_Rect){x + 40, y + (h - text->h) / 2});
    SDL_FreeSurface(text);
}

int main(int argc, char *argv[])
{
    display_getResolution();

    // Boot : Loading screen
    // End_Save : Ending screen with save
    // End : Ending screen without save

    SDL_Init(SDL_INIT_VIDEO);
    IMG_Init(IMG_INIT_PNG);
    TTF_Init();

    SDL_Window *window = SDL_CreateWindow("main", 0, 0, DISPLAY_WIDTH, DISPLAY_HEIGHT, SDL_WINDOW_SHOWN);
    SDL_Renderer *renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    SDL_Surface *screen = SDL_CreateRGBSurface(0, 640, 480, 32, 0, 0, 0, 0);
    SDL_Texture *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING, screen->w, screen->h);

    SDL_Surface *background;
    bool show_version = true;
    bool name_right = false; // the shutdown and low battery pictures have the Telmi logo top left

    if (argc > 1 && strcmp(argv[1], "End") == 0) {
        background = loadImage("Screen_Off");
        name_right = true;
    } else if (argc > 1 && strcmp(argv[1], "lowBat") == 0) {
        background = loadImage("lowBat");
        show_version = false;
        name_right = true;
    } else {
        background = loadImage("bootScreen");
    }

    char message_str[STR_MAX] = "";
    if (argc > 2) {
        strncpy(message_str, argv[2], STR_MAX - 1);
    }

    if (background) {
        SDL_BlitSurface(background, NULL, screen, NULL);
        SDL_FreeSurface(background);
    }

    TTF_Font *font = loadFont(18);
    SDL_Color color = {255, 255, 255};

    TTF_Font *nameFont = loadFont(20);
    drawConsoleName(screen, nameFont, name_right);
    if (nameFont)
        TTF_CloseFont(nameFont);

    if (show_version) {
        const char *version_str = file_read("/mnt/SDCARD/.tmp_update/telmiVersion/version.txt");
        if (version_str != NULL && strlen(version_str) > 0) {
            SDL_Surface *version = TTF_RenderUTF8_Blended(font, version_str, color);
            if (version) {
                SDL_BlitSurface(version, NULL, screen, &(SDL_Rect){20, 450 - version->h / 2});
                SDL_FreeSurface(version);
            }
        }
    }

    if (strlen(message_str) > 0) {
        SDL_Surface *message = TTF_RenderUTF8_Blended(font, message_str, color);
        if (message) {
            SDL_BlitSurface(message, NULL, screen, &(SDL_Rect){620 - message->w, 450 - message->h / 2});
            SDL_FreeSurface(message);
        }
    }

    SDL_RenderClear(renderer);
    SDL_UpdateTexture(texture, NULL, screen->pixels, screen->pitch);
    SDL_RenderCopy(renderer, texture, NULL, NULL);
    SDL_RenderPresent(renderer);

    SDL_Delay(500);

    if (argc > 1 && strcmp(argv[1], "Boot") != 0)
        temp_flag_set(".offOrder", false);

#ifndef PLATFORM_MIYOOMINI
    sleep(4); // for debugging purposes
#endif

    TTF_Quit();
    SDL_FreeSurface(screen);
    SDL_DestroyTexture(texture);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return EXIT_SUCCESS;
}
