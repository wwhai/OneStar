#include "nes_runtime.h"

#include <SDL.h>

#include <cstring>

extern "C" {
#include "os_lua_internal.h"
#include "noftypes.h"
#include "nesinput.h"
#include "nofrendo.h"
#include "osd.h"
}

static SDL_Thread *g_worker;
static SDL_atomic_t g_running;
static SDL_atomic_t g_result;
static uint32_t g_buttons;
static uint8_t g_lua_frame[ONESIM_NES_FRAME_BYTES];

static int onesim_nes_worker(void *)
{
    char program[] = "onesim-nes";
    char rom_name[] = "game.nes";
    char *arguments[] = { program, rom_name, nullptr };
    int result = nofrendo_main(2, arguments);
    SDL_AtomicSet(&g_result, result);
    SDL_AtomicSet(&g_running, 0);
    return result;
}

static int ONENB_CALL onesim_nes_lua_start(lua_State *lua)
{
    size_t size;
    const char *rom = luaL_checklstring(lua, 1, &size);
    os_err_t result = onesim_nes_start((const uint8_t *)rom, size);
    if (result != OS_OK) {
        lua_pushnil(lua);
        lua_pushstring(lua, os_error_string(result));
        return 2;
    }
    lua_pushboolean(lua, 1);
    return 1;
}

static int ONENB_CALL onesim_nes_lua_stop(lua_State *lua)
{
    os_err_t result = onesim_nes_stop();
    if (result != OS_OK) {
        lua_pushnil(lua);
        lua_pushstring(lua, os_error_string(result));
        return 2;
    }
    lua_pushboolean(lua, 1);
    return 1;
}

static int ONENB_CALL onesim_nes_lua_frame(lua_State *lua)
{
    lua_Integer input_sequence = luaL_optinteger(lua, 2, 0);
    uint32_t sequence;
    os_err_t result;
    if (input_sequence < 0 || (uint64_t)input_sequence > UINT32_MAX)
        return luaL_error(lua, "invalid frame sequence");
    sequence = (uint32_t)input_sequence;
    if (!onesim_nes_copy_frame(g_lua_frame, sizeof(g_lua_frame), &sequence)) {
        lua_pushnil(lua);
        return 1;
    }
    result = os_lua_image_set_data(lua, 1, g_lua_frame, sizeof(g_lua_frame));
    if (result != OS_OK)
        return luaL_error(lua, "cannot update NES image: %s", os_error_string(result));
    lua_pushinteger(lua, (lua_Integer)sequence);
    return 1;
}

static int ONENB_CALL onesim_nes_lua_button(lua_State *lua)
{
    const char *button = luaL_checkstring(lua, 1);
    bool pressed = lua_toboolean(lua, 2) != 0;
    os_err_t result = onesim_nes_set_button(button, pressed);
    if (result != OS_OK) return luaL_error(lua, "unknown NES button: %s", button);
    return 0;
}

static int ONENB_CALL onesim_nes_lua_status(lua_State *lua)
{
    lua_pushboolean(lua, onesim_nes_running());
    lua_pushinteger(lua, SDL_AtomicGet(&g_result));
    return 2;
}

static const one_lua_module_t onesim_nes_module[] = {
    { "start", onesim_nes_lua_start },
    { "stop", onesim_nes_lua_stop },
    { "frame", onesim_nes_lua_frame },
    { "button", onesim_nes_lua_button },
    { "status", onesim_nes_lua_status },
    { nullptr, nullptr }
};

os_err_t onesim_nes_register(os_lua_rt_t *runtime)
{
    os_err_t result = onesim_nes_osd_initialize();
    if (result != OS_OK) return result;
    return os_rt_register_module(runtime, "nes", onesim_nes_module);
}

void onesim_nes_shutdown(void)
{
    (void)onesim_nes_stop();
    onesim_nes_osd_shutdown();
}

os_err_t onesim_nes_start(const uint8_t *rom, size_t rom_size)
{
    os_err_t result;
    if (g_worker != nullptr) return OS_ERR_BUSY;
    if (rom == nullptr || rom_size < 16 || rom_size > 8u * 1024u * 1024u)
        return OS_ERR_BAD_FORMAT;
    result = onesim_nes_osd_set_rom(rom, rom_size);
    if (result != OS_OK) return result;
    g_buttons = 0;
    onesim_nes_osd_set_buttons(g_buttons);
    SDL_AtomicSet(&g_result, 0);
    SDL_AtomicSet(&g_running, 1);
    g_worker = SDL_CreateThread(onesim_nes_worker, "OneStar NES", nullptr);
    if (g_worker == nullptr) {
        SDL_AtomicSet(&g_running, 0);
        onesim_nes_osd_release_rom();
        return OS_ERR_IO;
    }
    return OS_OK;
}

os_err_t onesim_nes_stop(void)
{
    int result;
    if (g_worker == nullptr) return OS_OK;
    onesim_nes_osd_request_stop();
    SDL_WaitThread(g_worker, &result);
    g_worker = nullptr;
    g_buttons = 0;
    onesim_nes_osd_set_buttons(g_buttons);
    onesim_nes_osd_release_rom();
    return result == 0 ? OS_OK : OS_ERR_IO;
}

os_err_t onesim_nes_set_button(const char *button, bool pressed)
{
    uint32_t bit;
    if (button == nullptr) return OS_ERR_INVALID_ARG;
    if (std::strcmp(button, "a") == 0) bit = INP_PAD_A;
    else if (std::strcmp(button, "b") == 0) bit = INP_PAD_B;
    else if (std::strcmp(button, "select") == 0) bit = INP_PAD_SELECT;
    else if (std::strcmp(button, "start") == 0) bit = INP_PAD_START;
    else if (std::strcmp(button, "up") == 0) bit = INP_PAD_UP;
    else if (std::strcmp(button, "down") == 0) bit = INP_PAD_DOWN;
    else if (std::strcmp(button, "left") == 0) bit = INP_PAD_LEFT;
    else if (std::strcmp(button, "right") == 0) bit = INP_PAD_RIGHT;
    else return OS_ERR_INVALID_ARG;
    if (pressed) g_buttons |= bit;
    else g_buttons &= ~bit;
    onesim_nes_osd_set_buttons(g_buttons);
    return OS_OK;
}

bool onesim_nes_copy_frame(uint8_t *data, size_t capacity, uint32_t *sequence)
{
    return onesim_nes_osd_copy_frame(data, capacity, sequence);
}

bool onesim_nes_running(void)
{
    return SDL_AtomicGet(&g_running) != 0;
}
