#include "store_ui.h"
#include "os_pal_sdl.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define os_test_mkdir(path) _mkdir(path)
#define os_test_rmdir _rmdir
#define os_test_pid _getpid
#else
#include <sys/stat.h>
#include <unistd.h>
#define os_test_mkdir(path) mkdir(path, 0700)
#define os_test_rmdir rmdir
#define os_test_pid getpid
#endif

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; \
} } while (0)

static void flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_disp_flush_ready(driver);
}

static lv_obj_t *find_label(lv_obj_t *object, const char *text)
{
    uint32_t i;
    if (lv_obj_check_type(object, &lv_label_class) &&
        !strcmp(lv_label_get_text(object), text)) return object;
    for (i = 0; i < lv_obj_get_child_cnt(object); i++) {
        lv_obj_t *found = find_label(lv_obj_get_child(object, (int32_t)i), text);
        if (found != NULL) return found;
    }
    return NULL;
}

int main(int argc, char **argv)
{
    static lv_color_t pixels[640 * 10];
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t driver;
    const os_pal_t *pal;
    os_lua_rt_t *runtime;
    onesim_store_ui_t *ui;
    lv_obj_t *label, *button;
    void *handle = NULL;
    uint8_t bytes[8];
    size_t count;
    char root[1024];
    CHECK(argc == 3);
    SDL_SetMainReady();
    CHECK(SDL_Init(SDL_INIT_TIMER) == 0);
    CHECK(snprintf(root, sizeof(root), "%s-%ld", argv[2], (long)os_test_pid()) <
          (int)sizeof(root));
    CHECK(os_test_mkdir(root) == 0);
    CHECK(os_pal_sdl_configure(root, true) == OS_OK);
    CHECK(os_pal_sdl_examples(argv[1]) == OS_OK);
    pal = os_pal_default();
    CHECK(pal->fs_open_read("/store/apps/demo-cycling/app.lua", &handle) == OS_OK);
    CHECK(pal->fs_read_chunk(handle, bytes, sizeof(bytes), &count) == OS_OK && count > 0);
    CHECK(pal->fs_close_read(handle) == OS_OK);
    CHECK(pal->fs_open_read("/store/apps/../demo-cycling/app.lua", &handle) != OS_OK);
    CHECK(pal->fs_mkdir("/store/apps/demo-cycling/data") == OS_OK);
    CHECK(pal->fs_write("/store/apps/demo-cycling/data/probe", (const uint8_t *)"saved", 5)
          == OS_OK);
    CHECK(pal->fs_open_read("/store/apps/demo-cycling/data/probe", &handle) == OS_OK);
    CHECK(pal->fs_read_chunk(handle, bytes, sizeof(bytes), &count) == OS_OK);
    CHECK(count == 5 && !memcmp(bytes, "saved", 5));
    CHECK(pal->fs_close_read(handle) == OS_OK);
    lv_init();
    lv_disp_draw_buf_init(&draw, pixels, NULL, 640 * 10);
    lv_disp_drv_init(&driver);
    driver.hor_res = 640;
    driver.ver_res = 480;
    driver.flush_cb = flush;
    driver.draw_buf = &draw;
    CHECK(lv_disp_drv_register(&driver) != NULL);
    runtime = os_rt_create(pal, lv_scr_act(), 0);
    CHECK(runtime != NULL);
    ui = onesim_store_create_local(pal, runtime, NULL);
    CHECK(ui != NULL);
    lv_obj_update_layout(lv_scr_act());
    label = find_label(lv_scr_act(), "Cycling Computer");
    CHECK(label != NULL);
    button = lv_obj_get_parent(label);
    CHECK(lv_obj_check_type(button, &lv_btn_class));
    lv_event_send(button, LV_EVENT_CLICKED, NULL);
    CHECK(os_rt_running(runtime));
    CHECK(!strcmp(os_rt_app_id(runtime), "demo-cycling"));
    CHECK(find_label(lv_scr_act(), "DEMO DATA") != NULL);
    CHECK(os_rt_stop(runtime) == OS_OK);
    onesim_store_show(ui);
    lv_obj_update_layout(lv_scr_act());
    CHECK(find_label(lv_scr_act(), "Cycling Computer") != NULL);
    label = find_label(lv_scr_act(), "Hello OneStar");
    CHECK(label != NULL);
    lv_event_send(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    CHECK(os_rt_running(runtime) && !strcmp(os_rt_app_id(runtime), "demo-hello"));
    label = find_label(lv_scr_act(), "Tap me");
    CHECK(label != NULL);
    lv_event_send(lv_obj_get_parent(label), LV_EVENT_CLICKED, NULL);
    CHECK(find_label(lv_scr_act(), "Count: 1") != NULL);
    CHECK(pal->fs_open_read("/store/apps/demo-hello/data/count.txt", &handle) == OS_OK);
    CHECK(pal->fs_read_chunk(handle, bytes, sizeof(bytes), &count) == OS_OK);
    CHECK(count == 1 && bytes[0] == '1');
    CHECK(pal->fs_close_read(handle) == OS_OK);
    CHECK(os_rt_stop(runtime) == OS_OK);
    onesim_store_destroy(ui);
    CHECK(os_rt_destroy(runtime) == OS_OK);
    lv_deinit();
    CHECK(pal->fs_delete("/store/apps/demo-cycling/data/probe") == OS_OK);
    CHECK(pal->fs_delete("/store/apps/demo-cycling/data") == OS_OK);
    CHECK(pal->fs_delete("/store/apps/demo-cycling") == OS_OK);
    CHECK(pal->fs_delete("/store/apps/demo-hello/data/count.txt") == OS_OK);
    CHECK(pal->fs_delete("/store/apps/demo-hello/data") == OS_OK);
    CHECK(pal->fs_delete("/store/apps/demo-hello") == OS_OK);
    CHECK(pal->fs_delete("/store/apps") == OS_OK);
    CHECK(pal->fs_delete("/store") == OS_OK);
    os_pal_sdl_shutdown();
    CHECK(os_test_rmdir(root) == 0);
    SDL_Quit();
    puts("PASS: local examples, launch, return and isolated data");
    return 0;
}
