#ifndef ONESIM_WIN32_UI_H
#define ONESIM_WIN32_UI_H

#include "store_ui.h"
#include <SDL.h>

typedef struct onesim_win_ui onesim_win_ui_t;

bool onesim_win_font_init(lv_disp_t *display);
void onesim_win_font_shutdown(void);
onesim_win_ui_t *onesim_win_ui_create(SDL_Window *window, const os_pal_t *pal,
                                      os_lua_rt_t *runtime, onesim_store_ui_t *store,
                                      bool local);
void onesim_win_ui_poll(onesim_win_ui_t *ui);
void onesim_win_ui_set_modal_tick(onesim_win_ui_t *ui, void (*tick)(void *), void *user);
void onesim_win_ui_destroy(onesim_win_ui_t *ui);

#endif
