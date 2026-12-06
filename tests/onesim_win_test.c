#include "win32_ui.h"
#include "os_pal_sdl.h"
#include "os_manifest.h"

#include <SDL.h>
#include <SDL_syswm.h>
#include <direct.h>
#include <process.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s (%s)\n", __FILE__, __LINE__, #expr, SDL_GetError()); return 1; \
} } while (0)

static void flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_disp_flush_ready(driver);
}

static UINT find_command(HMENU menu, const wchar_t *text)
{
    int i, count = GetMenuItemCount(menu);
    for (i = 0; i < count; i++) {
        wchar_t name[512];
        if (GetMenuStringW(menu, (UINT)i, name, 512, MF_BYPOSITION) &&
            wcscmp(name, text) == 0) return GetMenuItemID(menu, i);
    }
    return (UINT)-1;
}

static HWND find_tool(HWND owner, const wchar_t *title)
{
    HWND child = NULL;
    while ((child = FindWindowExW(NULL, child, L"OneSimToolWindow", title)) != NULL) {
        if (GetWindow(child, GW_OWNER) == owner) return child;
    }
    return NULL;
}

static bool tool_has_text(HWND tool, const wchar_t *expected)
{
    wchar_t text[20000];
    HWND edit = GetDlgItem(tool, 1);
    if (edit == NULL || GetWindowTextW(edit, text, 20000) == 0) return false;
    return wcsstr(text, expected) != NULL;
}

typedef struct {
    os_lua_rt_t *runtime;
    onesim_win_ui_t *ui;
    uint32_t previous;
    unsigned ticks;
} modal_state_t;

static void modal_tick(void *user)
{
    modal_state_t *state = (modal_state_t *)user;
    uint32_t now = SDL_GetTicks();
    os_rt_loop(state->runtime, now - state->previous);
    state->previous = now;
    state->ticks++;
    onesim_win_ui_poll(state->ui);
}

int main(int argc, char **argv)
{
    static lv_color_t pixels[320 * 10];
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t driver;
    SDL_Window *window;
    SDL_SysWMinfo info;
    lv_disp_t *display;
    lv_font_glyph_dsc_t glyph;
    const uint8_t *bitmap;
    const os_pal_t *pal;
    os_lua_rt_t *runtime;
    onesim_store_ui_t *store;
    onesim_win_ui_t *ui;
    HMENU bar, apps, view;
    HWND log_window, info_window;
    UINT command;
    char root[1024];
    size_t i;
    bool has_ink = false;
    modal_state_t modal;
    CHECK(argc == 3);
    CHECK(snprintf(root, sizeof(root), "%s-%ld", argv[2], (long)_getpid()) < (int)sizeof(root));
    CHECK(_mkdir(root) == 0);
    SDL_SetMainReady();
    CHECK(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) == 0);
    window = SDL_CreateWindow("OneSim native test", 0, 0, 640, 480, SDL_WINDOW_HIDDEN);
    CHECK(window != NULL);
    SDL_VERSION(&info.version);
    CHECK(SDL_GetWindowWMInfo(window, &info) == SDL_TRUE && info.subsystem == SDL_SYSWM_WINDOWS);
    CHECK(os_pal_sdl_configure(root, true) == OS_OK);
    CHECK(os_pal_sdl_examples(argv[1]) == OS_OK);
    pal = os_pal_default();
    lv_init();
    lv_disp_draw_buf_init(&draw, pixels, NULL, 320 * 10);
    lv_disp_drv_init(&driver);
    driver.hor_res = 320; driver.ver_res = 240;
    driver.flush_cb = flush; driver.draw_buf = &draw;
    display = lv_disp_drv_register(&driver);
    CHECK(display != NULL);
    CHECK(onesim_win_font_init(display));
    {
        lv_obj_t *label = lv_label_create(lv_scr_act());
        const lv_font_t *font = lv_obj_get_style_text_font(label, LV_PART_MAIN);
        os_app_detail_t *detail = (os_app_detail_t *)pal->mem_alloc(sizeof(*detail));
        uint32_t offset = 0, character;
        size_t missing = 0;
        CHECK(detail != NULL);
        CHECK(os_manifest_read_package_file(pal, "/store/apps/demo-stopwatch/manifest.json",
                                            detail) == OS_OK);
        while ((character = _lv_txt_encoded_next(detail->description, &offset)) != 0) {
            if (character < 0x20) continue;
            if (!lv_font_get_glyph_dsc(LV_FONT_DEFAULT, &glyph, character, 0)) missing++;
            CHECK(lv_font_get_glyph_dsc(font, &glyph, character, 0) && !glyph.is_placeholder);
        }
        CHECK(missing > 0);
        pal->mem_free(detail);
        CHECK(lv_font_get_glyph_dsc(font, &glyph, 0x79d2, 0));
        CHECK(glyph.resolved_font != NULL && !glyph.is_placeholder);
        bitmap = lv_font_get_glyph_bitmap(glyph.resolved_font, 0x79d2);
        CHECK(bitmap != NULL);
        for (i = 0; i < (size_t)glyph.box_w * glyph.box_h; i++)
            if (bitmap[i] != 0) has_ink = true;
        CHECK(has_ink);
        lv_obj_del(label);
    }
    runtime = os_rt_create(pal, lv_scr_act(), 0);
    CHECK(runtime != NULL);
    store = onesim_store_create_local(pal, runtime, NULL);
    CHECK(store != NULL);
    ui = onesim_win_ui_create(window, pal, runtime, store, true);
    CHECK(ui != NULL);
    modal.runtime = runtime;
    modal.ui = ui;
    modal.previous = SDL_GetTicks();
    modal.ticks = 0;
    onesim_win_ui_set_modal_tick(ui, modal_tick, &modal);
    CHECK(lv_obj_get_child_cnt(lv_layer_top()) == 0);
    bar = GetMenu(info.info.win.window);
    CHECK(bar != NULL && GetMenuItemCount(bar) >= 2);
    apps = GetSubMenu(bar, 0);
    view = GetSubMenu(bar, 1);
    CHECK(apps != NULL && view != NULL);
    SendMessageW(info.info.win.window, WM_INITMENUPOPUP, (WPARAM)apps, 0);
    command = find_command(apps, L"Hello OneStar");
    CHECK(command != (UINT)-1);
    SendMessageW(info.info.win.window, WM_COMMAND, command, 0);
    onesim_win_ui_poll(ui);
    CHECK(os_rt_running(runtime) && !strcmp(os_rt_app_id(runtime), "demo-hello"));
    command = find_command(view, L"App Info");
    CHECK(command != (UINT)-1);
    SendMessageW(info.info.win.window, WM_COMMAND, command, 0);
    onesim_win_ui_poll(ui);
    info_window = find_tool(info.info.win.window, L"OneSim - App Info");
    CHECK(info_window != NULL && tool_has_text(info_window, L"demo-hello"));
    command = find_command(view, L"Logs");
    CHECK(command != (UINT)-1);
    SendMessageW(info.info.win.window, WM_COMMAND, command, 0);
    onesim_win_ui_poll(ui);
    log_window = find_tool(info.info.win.window, L"OneSim - Logs");
    CHECK(log_window != NULL && tool_has_text(log_window, L"Started demo-hello"));
    pal->log(3, "test", "Example error %d", OS_ERR_LUA);
    onesim_win_ui_poll(ui);
    CHECK(tool_has_text(log_window, L"Example error -21"));
    pal->log(1, "test", "truncated \xe4\xb8");
    onesim_win_ui_poll(ui);
    CHECK(tool_has_text(log_window, L"truncated"));
    for (i = 0; i < 70; i++) pal->log(1, "test", "line %lu", (unsigned long)i);
    onesim_win_ui_poll(ui);
    CHECK(tool_has_text(log_window, L"line 69"));
    CHECK(!tool_has_text(log_window, L"line 0\r\n"));
    SendMessageW(info.info.win.window, WM_INITMENUPOPUP, (WPARAM)apps, 0);
    command = find_command(apps, L"Stopwatch");
    CHECK(command != (UINT)-1);
    SendMessageW(info.info.win.window, WM_COMMAND, command, 0);
    onesim_win_ui_poll(ui);
    CHECK(os_rt_running(runtime) && !strcmp(os_rt_app_id(runtime), "demo-stopwatch"));
    CHECK(tool_has_text(info_window, L"\x7b80\x5355\x79d2\x8868"));
    SendMessageW(info.info.win.window, WM_INITMENUPOPUP, (WPARAM)apps, 0);
    command = find_command(apps, L"Serial Text");
    CHECK(command != (UINT)-1);
    SendMessageW(info.info.win.window, WM_COMMAND, command, 0);
    onesim_win_ui_poll(ui);
    CHECK(os_rt_running(runtime) && !strcmp(os_rt_app_id(runtime), "demo-serial-text"));
    CHECK(tool_has_text(info_window, L"demo-serial-text"));
    modal.previous = SDL_GetTicks();
    SendMessageW(info.info.win.window, WM_ENTERMENULOOP, 0, 0);
    SDL_Delay(1100);
    SDL_PumpEvents();
    SendMessageW(info.info.win.window, WM_EXITMENULOOP, 0, 0);
    CHECK(tool_has_text(log_window, L"Hello from OneStar."));
    CHECK(modal.ticks > 0);
    {
        unsigned ticks = modal.ticks;
        SDL_Delay(100);
        SDL_PumpEvents();
        CHECK(modal.ticks == ticks);
    }
    CHECK(os_rt_stop(runtime) == OS_OK);
    onesim_win_ui_poll(ui);
    CHECK(tool_has_text(info_window, L"No app is running"));
    onesim_store_destroy(store);
    CHECK(os_rt_destroy(runtime) == OS_OK);
    onesim_win_ui_destroy(ui);
    lv_deinit();
    onesim_win_font_shutdown();
    os_pal_sdl_shutdown();
    SDL_DestroyWindow(window);
    SDL_Quit();
    CHECK(_rmdir(root) == 0);
    puts("PASS: native Windows menus, logs, app info, and Chinese glyphs");
    return 0;
}
