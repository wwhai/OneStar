#include "video.h"
#include "store_ui.h"
#include "os_pal_sdl.h"

#include <stdio.h>
#include <stdlib.h>

#ifdef _WIN32
#include <SDL_syswm.h>
#include <windows.h>
#endif

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s (%s)\n", __FILE__, __LINE__, #expr, SDL_GetError()); \
    return 1; \
} } while (0)

static int max_flushed_x, max_flushed_y;

static void check_flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    (void)pixels;
    if (area->x2 > max_flushed_x) max_flushed_x = area->x2;
    if (area->y2 > max_flushed_y) max_flushed_y = area->y2;
    lv_disp_flush_ready(driver);
}

static int mock_mkdir(const char *path)
{
    (void)path;
    return OS_OK;
}

static bool mock_exists(const char *path)
{
    return !strcmp(path, "/store/apps/demo/app.lua");
}

static int mock_list(const char *path, os_fs_entry_cb callback, void *user)
{
    if (!strcmp(path, "/store/apps")) return callback("demo", true, user);
    return OS_OK;
}

static lv_obj_t *find_button(lv_obj_t *object, const char *text)
{
    uint32_t i;
    if (lv_obj_check_type(object, &lv_label_class) &&
        !strcmp(lv_label_get_text(object), text)) {
        lv_obj_t *parent = lv_obj_get_parent(object);
        if (parent != NULL && lv_obj_check_type(parent, &lv_btn_class)) return parent;
    }
    for (i = 0; i < lv_obj_get_child_cnt(object); i++) {
        lv_obj_t *found = find_button(lv_obj_get_child(object, (int32_t)i), text);
        if (found != NULL) return found;
    }
    return NULL;
}

#ifdef _WIN32
typedef HANDLE (WINAPI *onesim_get_dpi_context_t)(HWND);
typedef int (WINAPI *onesim_get_dpi_awareness_t)(HANDLE);
typedef UINT (WINAPI *onesim_get_window_dpi_t)(HWND);

static int check_window_dpi(SDL_Window *window, int window_w, int window_h,
                            int output_w, int output_h)
{
    union { FARPROC raw; onesim_get_dpi_context_t call; } get_context;
    union { FARPROC raw; onesim_get_dpi_awareness_t call; } get_awareness;
    union { FARPROC raw; onesim_get_window_dpi_t call; } get_dpi;
    SDL_SysWMinfo info;
    HMODULE user32 = GetModuleHandleA("user32.dll");
    UINT dpi;
    CHECK(user32 != NULL);
    get_context.raw = GetProcAddress(user32, "GetWindowDpiAwarenessContext");
    get_awareness.raw = GetProcAddress(user32, "GetAwarenessFromDpiAwarenessContext");
    get_dpi.raw = GetProcAddress(user32, "GetDpiForWindow");
    CHECK(get_context.raw != NULL && get_awareness.raw != NULL && get_dpi.raw != NULL);
    SDL_VERSION(&info.version);
    CHECK(SDL_GetWindowWMInfo(window, &info) == SDL_TRUE);
    CHECK(info.subsystem == SDL_SYSWM_WINDOWS);
    CHECK(get_awareness.call(get_context.call(info.info.win.window)) > 0);
    dpi = get_dpi.call(info.info.win.window);
    CHECK(dpi > 0);
    CHECK(output_w == MulDiv(window_w, (int)dpi, 96));
    CHECK(output_h == MulDiv(window_h, (int)dpi, 96));
    return 0;
}
#endif

int main(void)
{
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    SDL_Event event;
    lv_disp_drv_t driver;
    lv_disp_draw_buf_t draw_buffer;
    lv_disp_t *display;
    os_lua_rt_t *runtime;
    onesim_store_ui_t *ui;
    os_pal_t pal;
    os_config_t config;
    lv_obj_t *root, *status, *list, *button;
    static lv_color_t pixels[800 * 20];
    onesim_resolution_t resolution;
    const char *sizes[] = { "320x240", "480x320", "640x480", "800x480" };
    const int widths[] = { 320, 480, 640, 800 };
    const int heights[] = { 240, 320, 480, 480 };
    size_t i;
    int window_w, window_h, output_w, output_h;
    int texture_w, texture_h;

    CHECK(!onesim_video_parse_resolution("", &resolution));
    CHECK(!onesim_video_parse_resolution("1024x768", &resolution));
    CHECK(!onesim_video_parse_resolution("320x240extra", &resolution));
    CHECK(!onesim_video_parse_resolution("320X240", &resolution));

#ifdef _WIN32
    CHECK(_putenv_s("SDL_WINDOWS_DPI_SCALING", "") == 0);
#else
    CHECK(SDL_setenv("SDL_VIDEODRIVER", "dummy", 1) == 0);
#endif
    CHECK(onesim_video_init() == 0);
    window = SDL_CreateWindow("OneSim video test", SDL_WINDOWPOS_CENTERED,
                              SDL_WINDOWPOS_CENTERED, 960, 720,
                              SDL_WINDOW_HIDDEN | SDL_WINDOW_RESIZABLE);
    CHECK(window != NULL);
    renderer = SDL_CreateRenderer(window, -1, SDL_RENDERER_SOFTWARE);
    CHECK(renderer != NULL);
    SDL_GetWindowSize(window, &window_w, &window_h);
    CHECK(SDL_GetRendererOutputSize(renderer, &output_w, &output_h) == 0);
    CHECK(output_w > 0 && output_h > 0);
    lv_init();
    pal = *os_pal_default();
    pal.fs_mkdir = mock_mkdir;
    pal.fs_exists = mock_exists;
    pal.fs_list = mock_list;
    memset(&config, 0, sizeof(config));
    config.repo_url = "http://offline.invalid";
    config.allow_unsigned_repo = true;
    config.pal = &pal;
    CHECK(os_init(&config) == OS_OK);
    for (i = 0; i < sizeof(sizes) / sizeof(sizes[0]); i++) {
        CHECK(onesim_video_parse_resolution(sizes[i], &resolution));
        CHECK(resolution.width == widths[i] && resolution.height == heights[i]);
        lv_disp_drv_init(&driver);
        texture = NULL;
        CHECK(onesim_video_set_resolution(renderer, &texture, &driver, &resolution) == 0);
        CHECK(texture != NULL);
        CHECK(SDL_QueryTexture(texture, NULL, NULL, &texture_w, &texture_h) == 0);
        CHECK(texture_w == widths[i] && texture_h == heights[i]);
        SDL_RenderGetLogicalSize(renderer, &output_w, &output_h);
        CHECK(output_w == widths[i] && output_h == heights[i]);
        CHECK(driver.hor_res == widths[i] && driver.ver_res == heights[i]);
        lv_disp_draw_buf_init(&draw_buffer, pixels, NULL, (uint32_t)widths[i] * 20);
        driver.draw_buf = &draw_buffer;
        driver.flush_cb = check_flush;
        display = lv_disp_drv_register(&driver);
        CHECK(display != NULL);
        CHECK(lv_disp_get_hor_res(display) == widths[i]);
        CHECK(lv_disp_get_ver_res(display) == heights[i]);
        max_flushed_x = max_flushed_y = -1;
        lv_refr_now(display);
        CHECK(max_flushed_x == widths[i] - 1 && max_flushed_y == heights[i] - 1);
        runtime = os_rt_create(&pal, lv_disp_get_scr_act(display), 0);
        CHECK(runtime != NULL);
        ui = onesim_store_create(&pal, runtime);
        CHECK(ui != NULL);
        lv_obj_update_layout(lv_disp_get_scr_act(display));
        root = lv_obj_get_child(lv_disp_get_scr_act(display), 0);
        status = lv_obj_get_child(root, 1);
        list = lv_obj_get_child(root, 5);
        CHECK(!strcmp(lv_label_get_text(lv_obj_get_child(root, 0)), "OneStar"));
        CHECK(lv_obj_get_width(root) == widths[i] && lv_obj_get_height(root) == heights[i]);
        CHECK(lv_obj_get_y(status) + lv_obj_get_height(status) <= heights[i]);
        CHECK(lv_obj_get_y(status) >= lv_obj_get_y(list) + lv_obj_get_height(list));
        CHECK(lv_obj_get_y(lv_obj_get_child(root, 0)) +
              lv_obj_get_height(lv_obj_get_child(root, 0)) <=
              lv_obj_get_y(lv_obj_get_child(root, 2)));
        onesim_store_notice(ui, "A long status message that must remain visible within the display "
                                "without overlapping the store content or running off the screen.");
        lv_obj_update_layout(root);
        CHECK(strstr(lv_label_get_text(status), "...") != NULL);
        CHECK(lv_obj_get_y(status) + lv_obj_get_height(status) <= heights[i]);
        onesim_store_notice(ui, "");
        CHECK(lv_obj_get_width(list) == widths[i] - 6);
        CHECK(lv_obj_get_height(list) == heights[i] - 94);
        button = find_button(root, "\xe5\xb7\xb2\xe5\xae\x89\xe8\xa3\x85");
        CHECK(button != NULL);
        lv_event_send(button, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(root);
        button = find_button(root, "demo");
        CHECK(button != NULL);
        lv_event_send(button, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(root);
        list = lv_obj_get_child(root, 5);
        CHECK(lv_obj_get_width(list) == widths[i] - 6);
        CHECK(lv_obj_get_height(list) == heights[i] - 94);
        button = find_button(root, "\xe5\x8d\xb8\xe8\xbd\xbd");
        CHECK(button != NULL);
        lv_event_send(button, LV_EVENT_CLICKED, NULL);
        lv_obj_update_layout(root);
        list = lv_obj_get_child(root, 2);
        CHECK(lv_obj_get_width(list) == widths[i] - 6);
        CHECK(lv_obj_get_height(list) == heights[i] - 113);
        button = find_button(root, "\xe5\x8f\x96\xe6\xb6\x88");
        CHECK(button != NULL && lv_obj_get_y(button) == heights[i] - 65);
        onesim_store_destroy(ui);
        CHECK(os_rt_destroy(runtime) == OS_OK);
        lv_disp_remove(display);
        SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
        SDL_zero(event);
        event.type = SDL_MOUSEMOTION;
        event.motion.windowID = SDL_GetWindowID(window);
        event.motion.x = window_w / 2;
        event.motion.y = window_h / 2;
        CHECK(SDL_PushEvent(&event) == 1);
        CHECK(SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_MOUSEMOTION, SDL_MOUSEMOTION) == 1);
        CHECK(abs(event.motion.x - widths[i] / 2) <= 1);
        CHECK(abs(event.motion.y - heights[i] / 2) <= 1);
        SDL_zero(event);
        event.type = SDL_MOUSEBUTTONDOWN;
        event.button.windowID = SDL_GetWindowID(window);
        event.button.button = SDL_BUTTON_LEFT;
        event.button.x = window_w * 3 / 4;
        event.button.y = window_h / 2;
        CHECK(SDL_PushEvent(&event) == 1);
        CHECK(SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONDOWN) == 1);
        CHECK(abs(event.button.x - widths[i] * 3 / 4) <= 1);
        CHECK(abs(event.button.y - heights[i] / 2) <= 1);
        SDL_DestroyTexture(texture);
    }
    CHECK(os_deinit() == OS_OK);
    CHECK(SDL_GetRendererOutputSize(renderer, &output_w, &output_h) == 0);
    CHECK(SDL_RenderSetLogicalSize(renderer, 320, 240) == 0);
#ifdef _WIN32
    CHECK(check_window_dpi(window, window_w, window_h, output_w, output_h) == 0);
#endif
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    SDL_zero(event);
    event.type = SDL_MOUSEMOTION;
    event.motion.windowID = SDL_GetWindowID(window);
    event.motion.x = window_w / 2;
    event.motion.y = window_h / 2;
    CHECK(SDL_PushEvent(&event) == 1);
    CHECK(SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_MOUSEMOTION, SDL_MOUSEMOTION) == 1);
    CHECK(event.type == SDL_MOUSEMOTION);
    CHECK(event.motion.x == 160 && event.motion.y == 120);
    SDL_zero(event);
    event.type = SDL_MOUSEBUTTONDOWN;
    event.button.windowID = SDL_GetWindowID(window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = window_w * 3 / 4;
    event.button.y = window_h * 3 / 4;
    CHECK(SDL_PushEvent(&event) == 1);
    CHECK(SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_MOUSEBUTTONDOWN, SDL_MOUSEBUTTONDOWN) == 1);
    CHECK(event.button.x == 240 && event.button.y == 180);
    SDL_zero(event);
    event.type = SDL_MOUSEBUTTONUP;
    event.button.windowID = SDL_GetWindowID(window);
    event.button.button = SDL_BUTTON_LEFT;
    event.button.x = window_w / 4;
    event.button.y = window_h / 4;
    CHECK(SDL_PushEvent(&event) == 1);
    CHECK(SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_MOUSEBUTTONUP, SDL_MOUSEBUTTONUP) == 1);
    CHECK(event.button.x == 80 && event.button.y == 60);
    SDL_SetWindowSize(window, 1200, 720);
    SDL_GetWindowSize(window, &window_w, &window_h);
    CHECK(window_w == 1200 && window_h == 720);
    SDL_FlushEvents(SDL_FIRSTEVENT, SDL_LASTEVENT);
    SDL_zero(event);
    event.type = SDL_MOUSEMOTION;
    event.motion.windowID = SDL_GetWindowID(window);
    event.motion.x = window_w / 2;
    event.motion.y = window_h / 2;
    CHECK(SDL_PushEvent(&event) == 1);
    CHECK(SDL_PeepEvents(&event, 1, SDL_GETEVENT, SDL_MOUSEMOTION, SDL_MOUSEMOTION) == 1);
    CHECK(abs(event.motion.x - 160) <= 1 && abs(event.motion.y - 120) <= 1);
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(window);
    SDL_Quit();
    puts("PASS: OneSim video output and logical mouse coordinates");
    return 0;
}
