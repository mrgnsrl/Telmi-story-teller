#ifndef UTILS_CONSOLE_NAME_H__
#define UTILS_CONSOLE_NAME_H__

//
// Name given to the console in Telmi Sync (written by telmiRemote in Saves/.remoteName), and the pill
// drawn with it on the system screens (boot, shutdown, low battery, charging). Header only.
//

#include <SDL2/SDL.h>
#include <SDL2/SDL_ttf.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>

#define CONSOLE_NAME_PATH "/mnt/SDCARD/Saves/.remoteName"
#define CONSOLE_NAME_MAX 32

// The console's name, "Telmi" when none was set.
static inline void consoleName_read(char *out, size_t size)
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
static inline void consoleName_fillRoundRect(SDL_Surface *surface, SDL_Rect r, int radius, Uint32 color)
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

// The console's name in a pill (small console pictogram, name in orange), on a transparent surface to blit.
static inline SDL_Surface *consoleName_renderPill(TTF_Font *font)
{
    if (font == NULL)
        return NULL;
    char name[CONSOLE_NAME_MAX + 8];
    consoleName_read(name, sizeof(name));
    SDL_Surface *text = TTF_RenderUTF8_Blended(font, name, (SDL_Color){255, 181, 0});
    if (text == NULL)
        return NULL;
    int h = 34, w = text->w + 56;
    SDL_Surface *pill = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ARGB8888);
    if (pill != NULL) {
        SDL_FillRect(pill, NULL, SDL_MapRGBA(pill->format, 0, 0, 0, 0));
        consoleName_fillRoundRect(pill, (SDL_Rect){0, 0, w, h}, 17, SDL_MapRGBA(pill->format, 20, 8, 34, 255));
        consoleName_fillRoundRect(pill, (SDL_Rect){12, 7, 18, 20}, 4, SDL_MapRGBA(pill->format, 208, 192, 238, 255));
        SDL_FillRect(pill, &(SDL_Rect){15, 10, 12, 8}, SDL_MapRGBA(pill->format, 37, 16, 58, 255));
        SDL_BlitSurface(text, NULL, pill, &(SDL_Rect){40, (h - text->h) / 2});
        SDL_SetSurfaceBlendMode(pill, SDL_BLENDMODE_BLEND);
    }
    SDL_FreeSurface(text);
    return pill;
}

// Where the pill goes: top left, or top right.
static inline SDL_Rect consoleName_pillPosition(SDL_Surface *surface, SDL_Surface *pill, bool right)
{
    return (SDL_Rect){right ? surface->w - 16 - pill->w : 16, 14, pill->w, pill->h};
}

// Draws the pill once on a surface.
static inline void consoleName_drawPill(SDL_Surface *surface, TTF_Font *font, bool right)
{
    if (surface == NULL)
        return;
    SDL_Surface *pill = consoleName_renderPill(font);
    if (pill == NULL)
        return;
    SDL_Rect at = consoleName_pillPosition(surface, pill, right);
    SDL_BlitSurface(pill, NULL, surface, &at);
    SDL_FreeSurface(pill);
}

#endif // UTILS_CONSOLE_NAME_H__
