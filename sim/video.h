#ifndef ONESIM_VIDEO_H
#define ONESIM_VIDEO_H

#include <SDL.h>
#include "lvgl.h"
#include <stdbool.h>
#include <string.h>

typedef struct {
    int width;
    int height;
} onesim_resolution_t;

static inline bool onesim_video_parse_resolution(const char *text, onesim_resolution_t *resolution)
{
    if (!strcmp(text, "320x240")) {
        resolution->width = 320;
        resolution->height = 240;
    } else if (!strcmp(text, "480x320")) {
        resolution->width = 480;
        resolution->height = 320;
    } else if (!strcmp(text, "640x480")) {
        resolution->width = 640;
        resolution->height = 480;
    } else if (!strcmp(text, "800x480")) {
        resolution->width = 800;
        resolution->height = 480;
    } else {
        return false;
    }
    return true;
}

static inline int onesim_video_set_resolution(SDL_Renderer *renderer, SDL_Texture **texture,
                                               lv_disp_drv_t *driver,
                                               const onesim_resolution_t *resolution)
{
    if (SDL_RenderSetLogicalSize(renderer, resolution->width, resolution->height) != 0)
        return -1;
    *texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_RGB565, SDL_TEXTUREACCESS_STREAMING,
                                 resolution->width, resolution->height);
    if (*texture == NULL) return -1;
    driver->hor_res = (lv_coord_t)resolution->width;
    driver->ver_res = (lv_coord_t)resolution->height;
    return 0;
}

static inline int onesim_video_init(void)
{
#ifdef _WIN32
    /* This hint was added in SDL 2.24; older headers need no new dependency. */
    const char *dpi_hint = "SDL_WINDOWS_DPI_SCALING";
    if (SDL_GetHint(dpi_hint) == NULL) {
        SDL_version version;
        SDL_GetVersion(&version);
        if (SDL_VERSIONNUM(version.major, version.minor, version.patch) <
            SDL_VERSIONNUM(2, 24, 0)) {
            SDL_LogWarn(SDL_LOG_CATEGORY_VIDEO,
                        "DPI-aware rendering requires SDL 2.24 or newer");
        } else if (SDL_SetHint(dpi_hint, "1") != SDL_TRUE) {
            return SDL_SetError("Cannot enable Windows DPI-aware video scaling");
        }
    }
#endif
    SDL_SetMainReady();
    return SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER);
}

#endif
