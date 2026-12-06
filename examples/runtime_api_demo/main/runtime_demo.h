#ifndef RUNTIME_DEMO_H
#define RUNTIME_DEMO_H

#include "os_lua_rt.h"

os_err_t os_demo_run(const os_pal_t *pal, lv_obj_t *screen, const char *id,
                     os_lua_rt_t **retained);

#endif
