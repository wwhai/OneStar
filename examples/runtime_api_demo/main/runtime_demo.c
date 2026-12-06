#include "runtime_demo.h"
#include "lua.h"

static int ONENB_CALL os_demo_message(lua_State *lua)
{
    lua_pushstring(lua, "Hello from host");
    return 1;
}

static const one_lua_module_t os_demo_module[] = {
    { "message", os_demo_message },
    { NULL, NULL }
};

static os_err_t os_demo_check(os_lua_rt_t *runtime, const os_pal_t *pal)
{
    const char *error = os_rt_error(runtime);
    if (error[0] == '\0') return OS_OK;
    pal->log(3, "runtime-demo", "Application failed (%d): %s", OS_ERR_LUA, error);
    return OS_ERR_LUA;
}

os_err_t os_demo_run(const os_pal_t *pal, lv_obj_t *screen, const char *id,
                     os_lua_rt_t **retained)
{
    os_lua_rt_t *runtime;
    os_err_t result, cleanup;
    lv_disp_t *display;
    if (pal == NULL || pal->log == NULL || screen == NULL || id == NULL || retained == NULL)
        return OS_ERR_INVALID_ARG;
    *retained = NULL;
    runtime = os_rt_create(pal, screen, 0);
    if (runtime == NULL) {
        pal->log(3, "runtime-demo", "Runtime creation failed (%d)", OS_ERR_NO_MEMORY);
        return OS_ERR_NO_MEMORY;
    }
    result = os_rt_configure_native(runtime, NULL, false, 0);
    if (result != OS_OK)
        pal->log(3, "runtime-demo", "Native configuration failed (%d)", result);
    if (result == OS_OK) {
        result = os_rt_start(runtime, id);
        if (result != OS_OK)
            pal->log(3, "runtime-demo", "Application start failed (%d): %s",
                     result, os_rt_error(runtime));
    }
    if (result == OS_OK) {
        pal->log(1, "runtime-demo", "Running %s", os_rt_app_id(runtime));
        result = os_rt_register_module(runtime, "host", os_demo_module);
        if (result != OS_OK)
            pal->log(3, "runtime-demo", "Module registration failed (%d)", result);
    }
    if (result == OS_OK) {
        lv_tick_inc(20);
        os_rt_loop(runtime, 20);
        lv_timer_handler();
        result = os_demo_check(runtime, pal);
    }
    if (result == OS_OK) {
        os_rt_key(runtime, "ok");
        result = os_demo_check(runtime, pal);
    }
    if (result == OS_OK) {
        display = lv_obj_get_disp(screen);
        os_rt_touch(runtime, lv_disp_get_hor_res(display) / 2,
                    lv_disp_get_ver_res(display) / 2, "down");
        result = os_demo_check(runtime, pal);
    }
    if (result == OS_OK) {
        result = os_rt_unregister_module(runtime, "host");
        if (result != OS_OK)
            pal->log(3, "runtime-demo", "Module unregister failed (%d)", result);
    }
    if (result == OS_OK) {
        lv_tick_inc(20);
        os_rt_loop(runtime, 20);
        lv_timer_handler();
        result = os_demo_check(runtime, pal);
    }
    if (os_rt_running(runtime)) {
        cleanup = os_rt_stop(runtime);
        if (cleanup != OS_OK) {
            pal->log(3, "runtime-demo", "Application stop failed (%d)", cleanup);
            *retained = runtime;
            return cleanup;
        }
        cleanup = os_demo_check(runtime, pal);
        if (result == OS_OK) result = cleanup;
    }
    cleanup = os_rt_destroy(runtime);
    if (cleanup != OS_OK) {
        pal->log(3, "runtime-demo", "Runtime destroy failed (%d)", cleanup);
        *retained = runtime;
        return cleanup;
    }
    return result;
}
