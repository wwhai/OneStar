#include "store_ui.h"
#include "input.h"
#include "nes_runtime.h"
#include "video.h"
#include "os_pal_sdl.h"

#include <SDL.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include "win32_ui.h"
#include <windows.h>
#include <wchar.h>
#endif

typedef struct {
    SDL_Window *window;
    SDL_Renderer *renderer;
    SDL_Texture *texture;
    int mouse_x;
    int mouse_y;
    bool pressed;
} onesim_display_t;

typedef struct {
    uint32_t previous;
    os_lua_rt_t *runtime;
    onesim_store_ui_t *store;
    const os_pal_t *pal;
    bool remote;
    bool *running;
#ifdef _WIN32
    onesim_win_ui_t *native_ui;
#endif
} onesim_frame_t;

static void onesim_frame(void *user)
{
    onesim_frame_t *frame = (onesim_frame_t *)user;
    uint32_t now = SDL_GetTicks();
    uint32_t dt = now - frame->previous;
    os_err_t result;
    frame->previous = now;
    lv_tick_inc(dt);
    os_rt_loop(frame->runtime, dt);
    if (os_rt_running(frame->runtime) && os_rt_error(frame->runtime)[0] != '\0') {
        char error[1024];
        snprintf(error, sizeof(error), "%s", os_rt_error(frame->runtime));
        result = frame->remote ? os_stop() : os_rt_stop(frame->runtime);
        if (result == OS_OK) {
            onesim_store_show(frame->store);
            onesim_store_notice(frame->store, error);
        } else {
            frame->pal->log(3, "OneSim", "Stop failed: %s (%d)", os_error_string(result), result);
            *frame->running = false;
        }
    }
    if (frame->remote) os_poll();
    onesim_store_poll(frame->store);
#ifdef _WIN32
    onesim_win_ui_poll(frame->native_ui);
#endif
    lv_timer_handler();
}

static void onesim_present(onesim_display_t *display)
{
    if (SDL_RenderClear(display->renderer) != 0 ||
        SDL_RenderCopy(display->renderer, display->texture, NULL, NULL) != 0) {
        os_pal_default()->log(3, "OneSim", "Display update failed: %s (%d)",
                              SDL_GetError(), OS_ERR_IO);
    } else {
        SDL_RenderPresent(display->renderer);
    }
}

static void onesim_flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    onesim_display_t *display = (onesim_display_t *)driver->user_data;
    SDL_Rect rect;
    rect.x = area->x1;
    rect.y = area->y1;
    rect.w = area->x2 - area->x1 + 1;
    rect.h = area->y2 - area->y1 + 1;
    if (SDL_UpdateTexture(display->texture, &rect, pixels, rect.w * (int)sizeof(lv_color_t)) != 0) {
        os_pal_default()->log(3, "OneSim", "Display update failed: %s (%d)",
                              SDL_GetError(), OS_ERR_IO);
    } else {
        onesim_present(display);
    }
    lv_disp_flush_ready(driver);
}

static void onesim_mouse_read(lv_indev_drv_t *driver, lv_indev_data_t *data)
{
    onesim_display_t *display = (onesim_display_t *)driver->user_data;
    data->point.x = (lv_coord_t)display->mouse_x;
    data->point.y = (lv_coord_t)display->mouse_y;
    data->state = display->pressed ? LV_INDEV_STATE_PRESSED : LV_INDEV_STATE_RELEASED;
}

static os_err_t onesim_runtime_launch(os_lua_rt_t *runtime, const char *id)
{
    os_err_t result = os_rt_start(runtime, id);
    if (result != OS_OK) return result;
    result = onesim_nes_register(runtime);
    if (result != OS_OK) {
        os_err_t stop_result = os_rt_stop(runtime);
        return stop_result == OS_OK ? result : stop_result;
    }
    return OS_OK;
}

static int onesim_launch(const char *id, void *user)
{
    return onesim_runtime_launch((os_lua_rt_t *)user, id);
}

static int onesim_stop(void *user)
{
    return os_rt_stop((os_lua_rt_t *)user);
}

static int onesim_read_key(const char *path, uint8_t key[32])
{
#ifdef _WIN32
    wchar_t wide[1024];
    FILE *file;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, wide, 1024))
        return -1;
    file = _wfopen(wide, L"rb");
#else
    FILE *file = fopen(path, "rb");
#endif
    size_t count;
    int extra, error, close_result;
    if (file == NULL) return -1;
    count = fread(key, 1, 32, file);
    extra = fgetc(file);
    error = ferror(file);
    close_result = fclose(file);
    if (error || close_result != 0 || count != 32 || extra != EOF) return -1;
    return 0;
}

static bool onesim_read_size(const char *text, size_t *value)
{
    size_t result = 0;
    if (*text == '\0') return false;
    while (*text != '\0') {
        unsigned digit;
        if (*text < '0' || *text > '9') return false;
        digit = (unsigned)(*text++ - '0');
        if (result > (SIZE_MAX - digit) / 10) return false;
        result = result * 10 + digit;
    }
    *value = result;
    return true;
}

static void onesim_usage(const char *name)
{
    fprintf(stderr,
            "Usage: %s [--apps-root DIRECTORY] [--root DIRECTORY]\n"
            "       [--repo URL (--repo-key RAW_ED25519_PUBLIC_KEY | --allow-unsigned)]\n"
            "       [--offline]\n"
            "       [--native-key RAW_ED25519_PUBLIC_KEY] [--allow-unsigned-native]\n"
            "       [--native-pool BYTES]\n"
            "       [--resolution 320x240|480x320|640x480|800x480]\n"
            "Home/Esc: return to store, R: reload app, F1: toggle offline.\n",
            name);
}

static int onesim_main(int argc, char **argv)
{
    const char *repo = NULL;
    const char *apps_root = "apps";
    const char *root = "onesim_data";
    const char *key_path = NULL;
    const char *native_key_path = NULL;
    bool allow_unsigned = false, allow_unsigned_native = false, offline = false, running = true;
    bool configured = false, initialized = false, apps_root_set = false;
    uint8_t key[32], native_key[32];
    size_t native_pool_bytes = 0;
    int i, exit_code = 1;
    onesim_frame_t frame;
    os_config_t config;
    os_lua_rt_t *runtime = NULL;
    onesim_store_ui_t *ui = NULL;
#ifdef _WIN32
    onesim_win_ui_t *native_ui = NULL;
    bool system_font = false;
#endif
    const os_pal_t *pal;
    os_err_t result;
    onesim_display_t display;
    onesim_resolution_t resolution = { 320, 240 };
    lv_color_t *draw_pixels = NULL;
    static lv_disp_draw_buf_t draw_buffer;
    static lv_disp_drv_t display_driver;
    static lv_indev_drv_t input_driver;
    SDL_Event event;
    lv_disp_t *lv_display;
    memset(&display, 0, sizeof(display));
    for (i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--repo") && i + 1 < argc) repo = argv[++i];
        else if (!strcmp(argv[i], "--apps-root") && i + 1 < argc) {
            apps_root = argv[++i];
            apps_root_set = true;
        }
        else if (!strcmp(argv[i], "--root") && i + 1 < argc) root = argv[++i];
        else if (!strcmp(argv[i], "--repo-key") && i + 1 < argc) key_path = argv[++i];
        else if (!strcmp(argv[i], "--native-key") && i + 1 < argc) native_key_path = argv[++i];
        else if (!strcmp(argv[i], "--resolution") && i + 1 < argc) {
            if (!onesim_video_parse_resolution(argv[++i], &resolution)) {
                fprintf(stderr, "Resolution must be 320x240, 480x320, 640x480, or 800x480.\n");
                return 2;
            }
        }
        else if (!strcmp(argv[i], "--native-pool") && i + 1 < argc) {
            if (!onesim_read_size(argv[++i], &native_pool_bytes)) {
                fprintf(stderr, "Native pool size must be a nonnegative byte count.\n");
                return 2;
            }
        }
        else if (!strcmp(argv[i], "--allow-unsigned")) allow_unsigned = true;
        else if (!strcmp(argv[i], "--allow-unsigned-native")) allow_unsigned_native = true;
        else if (!strcmp(argv[i], "--offline")) offline = true;
        else if (!strcmp(argv[i], "--help")) { onesim_usage(argv[0]); return 0; }
        else { onesim_usage(argv[0]); return 2; }
    }
    if ((repo == NULL && key_path != NULL) || (repo != NULL && apps_root_set)) {
        fprintf(stderr, "--repo-key requires --repo; --apps-root is for local examples only.\n");
        return 2;
    }
    if ((repo != NULL && !allow_unsigned && key_path == NULL) ||
        (key_path != NULL && onesim_read_key(key_path, key) != 0)) {
        fprintf(stderr, "Specify a valid 32-byte repository public key, or explicitly enable --allow-unsigned.\n");
        return 2;
    }
    if (native_key_path != NULL && onesim_read_key(native_key_path, native_key) != 0) {
        fprintf(stderr, "Native public key must be a 32-byte Ed25519 public key.\n");
        return 2;
    }
    if (onesim_video_init() != 0) {
        fprintf(stderr, "SDL initialization failed: %s\n", SDL_GetError());
        return 1;
    }
    display.window = SDL_CreateWindow("OneSim", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                      960, 720, SDL_WINDOW_SHOWN | SDL_WINDOW_RESIZABLE);
    if (display.window == NULL) {
        fprintf(stderr, "Window creation failed: %s\n", SDL_GetError());
        goto cleanup;
    }
    display.renderer = SDL_CreateRenderer(display.window, -1,
                                           SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (display.renderer == NULL) {
        fprintf(stderr, "Accelerated rendering unavailable; using software: %s\n", SDL_GetError());
        display.renderer = SDL_CreateRenderer(display.window, -1, SDL_RENDERER_SOFTWARE);
    }
    lv_disp_drv_init(&display_driver);
    if (display.renderer == NULL ||
        onesim_video_set_resolution(display.renderer, &display.texture, &display_driver,
                                    &resolution) != 0) {
        fprintf(stderr, "Renderer initialization failed: %s\n", SDL_GetError());
        goto cleanup;
    }
    result = (os_err_t)os_pal_sdl_configure(root, offline || repo == NULL);
    if (result != OS_OK) {
        fprintf(stderr, "Storage initialization failed: %s\n", os_error_string(result));
        goto cleanup;
    }
    configured = true;
    if (repo == NULL) {
        result = (os_err_t)os_pal_sdl_examples(apps_root);
        if (result != OS_OK) {
            fprintf(stderr, "Cannot open local examples directory: %s (%d)\n",
                    os_error_string(result), result);
            goto cleanup;
        }
    }
    pal = os_pal_default();
    lv_init();
    draw_pixels = (lv_color_t *)SDL_malloc((size_t)resolution.width * 20 * sizeof(*draw_pixels));
    if (draw_pixels == NULL) {
        fprintf(stderr, "Cannot allocate display buffer (%lu bytes)\n",
                (unsigned long)((size_t)resolution.width * 20 * sizeof(*draw_pixels)));
        goto cleanup;
    }
    lv_disp_draw_buf_init(&draw_buffer, draw_pixels, NULL, (uint32_t)resolution.width * 20);
    display_driver.flush_cb = onesim_flush;
    display_driver.draw_buf = &draw_buffer;
    display_driver.user_data = &display;
    lv_display = lv_disp_drv_register(&display_driver);
    if (lv_display == NULL) {
        fprintf(stderr, "LVGL display registration failed\n");
        goto cleanup;
    }
#ifdef _WIN32
    system_font = onesim_win_font_init(lv_display);
    if (!system_font)
        fprintf(stderr, "Windows Chinese font unavailable: %s\n", SDL_GetError());
#endif
    lv_indev_drv_init(&input_driver);
    input_driver.type = LV_INDEV_TYPE_POINTER;
    input_driver.read_cb = onesim_mouse_read;
    input_driver.user_data = &display;
    if (lv_indev_drv_register(&input_driver) == NULL) {
        fprintf(stderr, "LVGL input registration failed\n");
        goto cleanup;
    }
    runtime = os_rt_create(pal, lv_scr_act(), 0);
    if (runtime == NULL) {
        fprintf(stderr, "Lua runtime initialization failed\n");
        goto cleanup;
    }
    memset(&config, 0, sizeof(config));
    config.repo_url = repo;
    config.use_gui = true;
    config.pal = pal;
    config.allow_unsigned_repo = allow_unsigned;
    config.repo_public_key = key_path != NULL ? key : NULL;
    config.allow_unsigned_native = allow_unsigned_native;
    config.native_public_key = native_key_path != NULL ? native_key : NULL;
    config.native_pool_bytes = native_pool_bytes;
    config.launch = onesim_launch;
    config.stop = onesim_stop;
    config.runtime_user = runtime;
    result = os_rt_configure_native(runtime, config.native_public_key,
                                    config.allow_unsigned_native, config.native_pool_bytes);
    if (result != OS_OK) {
        fprintf(stderr, "Native runtime configuration failed: %s\n", os_error_string(result));
        goto cleanup;
    }
    if (repo != NULL) {
        result = os_init(&config);
        if (result != OS_OK) {
            fprintf(stderr, "Store initialization failed: %s\n", os_error_string(result));
            goto cleanup;
        }
        initialized = true;
    }
    ui = repo != NULL ? onesim_store_create(pal, runtime) :
                        onesim_store_create_local(pal, runtime, onesim_runtime_launch);
    if (ui == NULL) {
        fprintf(stderr, "Store UI initialization failed\n");
        goto cleanup;
    }
#ifdef _WIN32
    if (strcmp(SDL_GetCurrentVideoDriver(), "dummy") != 0) {
        native_ui = onesim_win_ui_create(display.window, pal, runtime, ui, repo == NULL);
        if (native_ui == NULL) {
            fprintf(stderr, "Windows native menu initialization failed (%d)\n", OS_ERR_IO);
            goto cleanup;
        }
    }
#endif
    if (repo != NULL) {
        os_open();
        onesim_store_refresh(ui);
    }
    memset(&frame, 0, sizeof(frame));
    frame.previous = SDL_GetTicks();
    frame.runtime = runtime;
    frame.store = ui;
    frame.pal = pal;
    frame.remote = repo != NULL;
    frame.running = &running;
#ifdef _WIN32
    frame.native_ui = native_ui;
    onesim_win_ui_set_modal_tick(native_ui, onesim_frame, &frame);
#endif
    while (running) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_QUIT) running = false;
            else if (event.type == SDL_WINDOWEVENT &&
                     (event.window.event == SDL_WINDOWEVENT_EXPOSED ||
                      event.window.event == SDL_WINDOWEVENT_SIZE_CHANGED))
                onesim_present(&display);
            else if (event.type == SDL_MOUSEMOTION) {
                display.mouse_x = event.motion.x;
                display.mouse_y = event.motion.y;
                if (display.pressed)
                    os_rt_touch(runtime, display.mouse_x, display.mouse_y,
                                onesim_touch_name(event.type));
            } else if (event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_MOUSEBUTTONUP) {
                if (event.button.button == SDL_BUTTON_LEFT) {
                    display.mouse_x = event.button.x;
                    display.mouse_y = event.button.y;
                    display.pressed = event.type == SDL_MOUSEBUTTONDOWN;
                    os_rt_touch(runtime, display.mouse_x, display.mouse_y,
                                onesim_touch_name(event.type));
                }
            } else if (event.type == SDL_KEYUP) {
                os_rt_key_state(runtime, onesim_key_name(event.key.keysym.sym), false);
            } else if (event.type == SDL_KEYDOWN && !event.key.repeat) {
                SDL_Keycode code = event.key.keysym.sym;
                if (code == SDLK_HOME || code == SDLK_ESCAPE) {
                    if (code == SDLK_ESCAPE)
                        os_rt_key_state(runtime, onesim_key_name(code), true);
                    result = repo != NULL ? os_stop() : os_rt_stop(runtime);
                    if (result == OS_OK) onesim_store_show(ui);
                    else pal->log(3, "OneSim", "Stop failed: %s (%d)",
                                  os_error_string(result), result);
                } else if (code == SDLK_F1 && repo != NULL) {
                    offline = !offline;
                    os_pal_sdl_set_offline(offline);
                    onesim_store_notice(ui, offline ? "离线模式" : "在线模式");
                } else if (code == SDLK_r && os_rt_running(runtime)) {
                    char id[OS_ID_SIZE];
                    uint32_t start = SDL_GetTicks();
                    snprintf(id, sizeof(id), "%s", os_rt_app_id(runtime));
                    result = repo != NULL ? os_stop() : os_rt_stop(runtime);
                    if (result == OS_OK)
                        result = repo != NULL ? os_launch(id) :
                            onesim_runtime_launch(runtime, id);
                    pal->log(result == OS_OK ? 1 : 3, "OneSim",
                             "Reload %s: %s (%d, %lu ms)", id, os_error_string(result), result,
                             (unsigned long)(SDL_GetTicks() - start));
                    if (result != OS_OK) {
                        if (!os_rt_running(runtime)) onesim_store_show(ui);
                        onesim_store_notice(ui, os_rt_error(runtime));
                    }
                } else {
                    os_rt_key_state(runtime, onesim_key_name(code), true);
                }
            }
        }
        onesim_frame(&frame);
        SDL_Delay(5);
    }
    exit_code = 0;
cleanup:
    if (ui != NULL) onesim_store_destroy(ui);
    if (initialized) {
        result = os_deinit();
        if (result != OS_OK) {
            fprintf(stderr, "Store shutdown failed: %s (%d)\n", os_error_string(result), result);
            return 1;
        }
    }
    if (runtime != NULL) {
        result = os_rt_destroy(runtime);
        if (result != OS_OK) {
            fprintf(stderr, "Runtime shutdown failed: %s (%d)\n", os_error_string(result), result);
            return 1;
        }
    }
    onesim_nes_shutdown();
#ifdef _WIN32
    if (native_ui != NULL) onesim_win_ui_destroy(native_ui);
    if (system_font) onesim_win_font_shutdown();
#endif
    if (configured) os_pal_sdl_shutdown();
    if (display.texture != NULL) SDL_DestroyTexture(display.texture);
    if (display.renderer != NULL) SDL_DestroyRenderer(display.renderer);
    if (display.window != NULL) SDL_DestroyWindow(display.window);
    SDL_free(draw_pixels);
    SDL_Quit();
    return exit_code;
}

#ifdef _WIN32
int wmain(int argc, wchar_t **wide_argv)
{
    char **argv = (char **)calloc((size_t)argc + 1, sizeof(*argv));
    int i, result = 1;
    if (argv == NULL) return 1;
    for (i = 0; i < argc; i++) {
        int size = WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_argv[i],
                                       -1, NULL, 0, NULL, NULL);
        if (size <= 0 || (argv[i] = (char *)malloc((size_t)size)) == NULL ||
            WideCharToMultiByte(CP_UTF8, WC_ERR_INVALID_CHARS, wide_argv[i],
                                -1, argv[i], size, NULL, NULL) == 0) {
            fprintf(stderr, "Cannot decode command-line arguments\n");
            goto cleanup_args;
        }
    }
    result = onesim_main(argc, argv);
cleanup_args:
    for (i = 0; i < argc; i++) free(argv[i]);
    free(argv);
    return result;
}
#else
int main(int argc, char **argv) { return onesim_main(argc, argv); }
#endif
