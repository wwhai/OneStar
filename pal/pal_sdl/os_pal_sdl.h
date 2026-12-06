#ifndef OS_PAL_SDL_H
#define OS_PAL_SDL_H

#include "os_pal.h"

int os_pal_sdl_configure(const char *root, bool offline);
int os_pal_sdl_examples(const char *root);
typedef void (*os_sdl_log_sink_t)(int level, const char *tag, const char *message, void *user);
/* Change the sink only before starting or after joining all logging tasks. */
void os_pal_sdl_set_log_sink(os_sdl_log_sink_t sink, void *user);
void os_pal_sdl_set_offline(bool offline);
void os_pal_sdl_shutdown(void);

#endif
