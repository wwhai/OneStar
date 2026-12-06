#include "runtime_demo.h"
#include "os_pal_sdl.h"

#include <SDL.h>
#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; \
} } while (0)

static const char *os_test_sources;
static char os_test_log[2048];
static size_t os_test_log_len;

static int os_test_open(const char *path, void **handle)
{
    char source[1024];
    FILE *file;
    int length;
    if (strncmp(path, "/store/apps/", 12)) return OS_ERR_NOT_FOUND;
    length = snprintf(source, sizeof(source), "%s/%s", os_test_sources, path + 12);
    if (length < 0 || (size_t)length >= sizeof(source)) return OS_ERR_LIMIT;
    file = fopen(source, "rb");
    if (file == NULL) return errno == ENOENT ? OS_ERR_NOT_FOUND : OS_ERR_IO;
    *handle = file;
    return OS_OK;
}

static int os_test_read(void *handle, uint8_t *data, size_t capacity, size_t *len)
{
    *len = fread(data, 1, capacity, (FILE *)handle);
    return ferror((FILE *)handle) ? OS_ERR_IO : OS_OK;
}

static int os_test_close(void *handle)
{
    return fclose((FILE *)handle) == 0 ? OS_OK : OS_ERR_IO;
}

static bool os_test_exists(const char *path)
{
    (void)path;
    return false;
}

static void os_test_print(int level, const char *tag, const char *format, ...)
{
    va_list args;
    int length;
    (void)level;
    if (strcmp(tag, "demo-host-api")) return;
    va_start(args, format);
    length = vsnprintf(os_test_log + os_test_log_len,
                       sizeof(os_test_log) - os_test_log_len, format, args);
    va_end(args);
    if (length < 0 || (size_t)length >= sizeof(os_test_log) - os_test_log_len) {
        os_test_log_len = sizeof(os_test_log) - 1;
        return;
    }
    os_test_log_len += (size_t)length;
    if (os_test_log_len < sizeof(os_test_log) - 1) {
        os_test_log[os_test_log_len++] = '\n';
        os_test_log[os_test_log_len] = '\0';
    }
}

static void os_test_flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_disp_flush_ready(driver);
}

int main(int argc, char **argv)
{
    static lv_color_t pixels[320 * 10];
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t driver;
    os_pal_t pal;
    os_lua_rt_t *retained = NULL;
    const char *expected =
        "START demo-host-api\n"
        "MODULE Hello from host\n"
        "KEY ok\n"
        "TOUCH down 160 120\n"
        "MODULE_UNREGISTERED\n"
        "STOP\n";
    CHECK(argc == 2);
    os_test_sources = argv[1];
    SDL_SetMainReady();
    CHECK(SDL_Init(SDL_INIT_TIMER) == 0);
    lv_init();
    lv_disp_draw_buf_init(&draw, pixels, NULL, 320 * 10);
    lv_disp_drv_init(&driver);
    driver.hor_res = 320;
    driver.ver_res = 240;
    driver.flush_cb = os_test_flush;
    driver.draw_buf = &draw;
    CHECK(lv_disp_drv_register(&driver) != NULL);
    pal = *os_pal_default();
    pal.fs_open_read = os_test_open;
    pal.fs_read_chunk = os_test_read;
    pal.fs_close_read = os_test_close;
    pal.fs_exists = os_test_exists;
    pal.log = os_test_print;
    CHECK(os_demo_run(&pal, lv_scr_act(), "demo-host-api", &retained) == OS_OK);
    CHECK(retained == NULL);
    CHECK(!strcmp(os_test_log, expected));
    os_test_log[0] = '\0';
    os_test_log_len = 0;
    driver.hor_res = 480;
    driver.ver_res = 320;
    lv_disp_drv_update(lv_disp_get_default(), &driver);
    CHECK(os_demo_run(&pal, lv_scr_act(), "demo-host-api", &retained) == OS_OK);
    CHECK(retained == NULL);
    CHECK(strstr(os_test_log, "TOUCH down 240 160\n") != NULL);
    CHECK(os_demo_run(&pal, lv_scr_act(), "missing-app", &retained) == OS_ERR_NOT_FOUND);
    CHECK(retained == NULL);
    os_test_log[0] = '\0';
    os_test_log_len = 0;
    pal.thread_context_get = NULL;
    CHECK(os_demo_run(&pal, lv_scr_act(), "demo-host-api", &retained) == OS_ERR_UNSUPPORTED);
    CHECK(retained == NULL);
    CHECK(!strcmp(os_test_log, "START demo-host-api\nSTOP\n"));
    lv_deinit();
    SDL_Quit();
    puts("PASS: host module, input, lifecycle and missing application");
    return 0;
}
