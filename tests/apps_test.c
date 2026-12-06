#include "os_lua_internal.h"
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
static const char *os_test_text;
static int os_test_read_error;
static char os_test_log[1024];
static unsigned os_test_logs, os_test_samples;
static int os_test_mv = 1650, os_test_adc_error;
static bool os_test_simulated = true;

static int os_test_open(const char *path, void **handle)
{
    char source[1024];
    FILE *file;
    if (strncmp(path, "/store/apps/", 12)) return OS_ERR_NOT_FOUND;
    if (strstr(path, "/data/") != NULL) {
        if (os_test_read_error != OS_OK) return os_test_read_error;
        if (os_test_text == NULL || strstr(path, "/data/text.txt") == NULL)
            return OS_ERR_NOT_FOUND;
        file = tmpfile();
        if (file == NULL) return OS_ERR_IO;
        if (fwrite(os_test_text, 1, strlen(os_test_text), file) != strlen(os_test_text) ||
            fseek(file, 0, SEEK_SET) != 0) {
            fclose(file);
            return OS_ERR_IO;
        }
    } else {
        if (snprintf(source, sizeof(source), "%s/%s", os_test_sources, path + 12) >=
            (int)sizeof(source)) return OS_ERR_LIMIT;
        file = fopen(source, "rb");
        if (file == NULL) return errno == ENOENT ? OS_ERR_NOT_FOUND : OS_ERR_IO;
    }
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
    (void)tag;
    va_start(args, format);
    vsnprintf(os_test_log, sizeof(os_test_log), format, args);
    va_end(args);
    os_test_logs++;
    if (level == 3) fprintf(stderr, "%s\n", os_test_log);
}

static int os_test_adc(int *millivolts, bool *simulated)
{
    os_test_samples++;
    if (os_test_adc_error != OS_OK) return os_test_adc_error;
    *millivolts = os_test_mv;
    *simulated = os_test_simulated;
    return OS_OK;
}

static void os_test_flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_disp_flush_ready(driver);
}

static bool os_test_label(lv_obj_t *object, const char *text)
{
    uint32_t i;
    if (lv_obj_check_type(object, &lv_label_class) &&
        !strcmp(lv_label_get_text(object), text)) return true;
    for (i = 0; i < lv_obj_get_child_cnt(object); i++)
        if (os_test_label(lv_obj_get_child(object, (int32_t)i), text)) return true;
    return false;
}

static lv_obj_t *os_test_find_label(lv_obj_t *object, const char *text)
{
    uint32_t i;
    if (lv_obj_check_type(object, &lv_label_class) &&
        !strcmp(lv_label_get_text(object), text)) return object;
    for (i = 0; i < lv_obj_get_child_cnt(object); i++) {
        lv_obj_t *found = os_test_find_label(lv_obj_get_child(object, (int32_t)i), text);
        if (found != NULL) return found;
    }
    return NULL;
}

static bool os_test_labels_in_root(lv_obj_t *object, lv_obj_t *root)
{
    uint32_t i;
    if (lv_obj_check_type(object, &lv_label_class)) {
        lv_area_t root_area, label_area;
        lv_obj_get_coords(root, &root_area);
        lv_obj_get_coords(object, &label_area);
        if (label_area.x1 < root_area.x1 || label_area.x2 > root_area.x2 ||
            label_area.y1 < root_area.y1 || label_area.y2 > root_area.y2) {
            fprintf(stderr, "Label outside display: %s\n", lv_label_get_text(object));
            return false;
        }
    }
    for (i = 0; i < lv_obj_get_child_cnt(object); i++)
        if (!os_test_labels_in_root(lv_obj_get_child(object, (int32_t)i), root)) return false;
    return true;
}

static lv_obj_t *os_test_shape(lv_obj_t *object, uint32_t color)
{
    uint32_t i;
    if (lv_obj_check_type(object, &lv_obj_class) &&
        lv_obj_get_style_bg_color(object, LV_PART_MAIN).full == lv_color_hex(color).full)
        return object;
    for (i = 0; i < lv_obj_get_child_cnt(object); i++) {
        lv_obj_t *found = os_test_shape(lv_obj_get_child(object, (int32_t)i), color);
        if (found != NULL) return found;
    }
    return NULL;
}

static lv_obj_t *os_test_button(lv_obj_t *object, const char *text)
{
    uint32_t i;
    if (lv_obj_check_type(object, &lv_label_class) &&
        !strcmp(lv_label_get_text(object), text)) {
        lv_obj_t *parent = lv_obj_get_parent(object);
        if (parent != NULL && lv_obj_check_type(parent, &lv_btn_class)) return parent;
    }
    for (i = 0; i < lv_obj_get_child_cnt(object); i++) {
        lv_obj_t *found = os_test_button(lv_obj_get_child(object, (int32_t)i), text);
        if (found != NULL) return found;
    }
    return NULL;
}

static bool os_test_button_labels_fit(lv_obj_t *object)
{
    uint32_t i;
    if (lv_obj_check_type(object, &lv_btn_class)) {
        lv_obj_t *label = lv_obj_get_child(object, 0);
        lv_area_t button_area, label_area;
        if (label == NULL || !lv_obj_check_type(label, &lv_label_class)) return false;
        lv_obj_get_coords(object, &button_area);
        lv_obj_get_coords(label, &label_area);
        if (label_area.x1 < button_area.x1 || label_area.x2 > button_area.x2 ||
            label_area.y1 < button_area.y1 || label_area.y2 > button_area.y2) return false;
    }
    for (i = 0; i < lv_obj_get_child_cnt(object); i++)
        if (!os_test_button_labels_fit(lv_obj_get_child(object, (int32_t)i))) return false;
    return true;
}

static int os_test_eval(os_lua_rt_t *rt, const char *script)
{
    lua_rawgeti(rt->lua, LUA_REGISTRYINDEX, rt->app_ref);
    lua_setglobal(rt->lua, "app");
    if (luaL_dostring(rt->lua, script) != LUA_OK) {
        fprintf(stderr, "%s\n", lua_tostring(rt->lua, -1));
        lua_pop(rt->lua, 1);
        return 1;
    }
    return 0;
}

int main(int argc, char **argv)
{
    os_pal_t pal;
    os_lua_rt_t *rt;
    static lv_color_t pixels[320 * 10];
    static lv_disp_draw_buf_t draw;
    static lv_disp_drv_t driver;
    unsigned before;
    lv_obj_t *graphic, *button;
    int start_x;
    int mv;
    bool simulated;
    lv_font_glyph_dsc_t glyph;
    uint32_t character;
    const uint32_t fallback_characters[] = {
        0x53b3, 0x62e1, 0x6319, 0x66c7, 0x6b6f, 0x6e07, 0x7de0,
        0x7e70, 0x8cc3, 0x9045, 0x925b, 0x9817, 0x99c4, 0xf001, 0xf287
    };
    size_t font_index;
    CHECK(argc == 2);
    os_test_sources = argv[1];
    SDL_SetMainReady();
    CHECK(SDL_Init(SDL_INIT_TIMER) == 0);
    pal = *os_pal_default();
    CHECK(pal.adc_read_mv(&mv, &simulated) == OS_OK && mv == 1650 && simulated);
    CHECK(pal.adc_read_mv(NULL, &simulated) == OS_ERR_INVALID_ARG);
    CHECK(pal.adc_read_mv(&mv, NULL) == OS_ERR_INVALID_ARG);
    pal.fs_open_read = os_test_open;
    pal.fs_read_chunk = os_test_read;
    pal.fs_close_read = os_test_close;
    pal.fs_exists = os_test_exists;
    pal.log = os_test_print;
    pal.adc_read_mv = os_test_adc;
    lv_init();
    CHECK(lv_font_get_line_height(LV_FONT_DEFAULT) >= 20);
    for (character = 0x20; character <= 0x7e; character++) {
        CHECK(lv_font_get_glyph_dsc(LV_FONT_DEFAULT, &glyph, character, 0));
        CHECK(glyph.resolved_font == LV_FONT_DEFAULT);
    }
    CHECK(lv_font_get_glyph_dsc(LV_FONT_DEFAULT, &glyph, 0x4e2d, 0));
    CHECK(glyph.resolved_font == LV_FONT_DEFAULT);
    for (font_index = 0; font_index < sizeof(fallback_characters) / sizeof(fallback_characters[0]);
         font_index++) {
        CHECK(lv_font_get_glyph_dsc(LV_FONT_DEFAULT, &glyph, fallback_characters[font_index], 0));
        CHECK(glyph.resolved_font != LV_FONT_DEFAULT);
    }
    lv_disp_draw_buf_init(&draw, pixels, NULL, 320 * 10);
    lv_disp_drv_init(&driver);
    driver.hor_res = 320;
    driver.ver_res = 240;
    driver.flush_cb = os_test_flush;
    driver.draw_buf = &draw;
    CHECK(lv_disp_drv_register(&driver) != NULL);
    rt = os_rt_create(&pal, lv_scr_act(), 0);
    CHECK(rt != NULL);
    CHECK(os_rt_start(rt, "demo-cycling") == OS_OK);
    CHECK(os_test_label(rt->root, "Requires 640x480 display"));
    CHECK(os_rt_stop(rt) == OS_OK);
    driver.hor_res = 640;
    driver.ver_res = 320;
    lv_disp_drv_update(lv_disp_get_default(), &driver);
    CHECK(os_rt_start(rt, "demo-cycling") == OS_OK);
    CHECK(os_test_label(rt->root, "Requires 640x480 display"));
    CHECK(os_rt_stop(rt) == OS_OK);
    driver.ver_res = 480;
    lv_disp_drv_update(lv_disp_get_default(), &driver);
    CHECK(os_rt_start(rt, "demo-cycling") == OS_OK);
    lv_obj_update_layout(rt->root);
    CHECK(os_test_labels_in_root(rt->root, rt->root));
    CHECK(os_test_label(rt->root, "DEMO DATA"));
    CHECK(os_test_label(rt->root, "SPEED"));
    CHECK(os_test_label(rt->root, "km/h"));
    CHECK(os_test_label(rt->root, "42.8 km"));
    CHECK(os_test_label(rt->root, "01:37:24"));
    graphic = os_test_shape(rt->root, 0x172b3d);
    CHECK(graphic != NULL && lv_obj_get_x(graphic) == 24);
    graphic = os_test_shape(rt->root, 0xf3fbff);
    CHECK(graphic != NULL && lv_obj_get_x(graphic) == 62 && lv_obj_get_y(graphic) == 125);
    os_rt_key(rt, "ok");
    os_rt_loop(rt, 10000);
    CHECK(os_test_label(rt->root, "42.8 km"));
    CHECK(os_test_label(rt->root, "01:37:24"));
    CHECK(os_rt_stop(rt) == OS_OK);
    driver.hor_res = 800;
    lv_disp_drv_update(lv_disp_get_default(), &driver);
    CHECK(os_rt_start(rt, "demo-cycling") == OS_OK);
    lv_obj_update_layout(rt->root);
    CHECK(os_test_labels_in_root(rt->root, rt->root));
    graphic = os_test_shape(rt->root, 0x172b3d);
    CHECK(graphic != NULL && lv_obj_get_x(graphic) == 104);
    CHECK(os_rt_stop(rt) == OS_OK);
    driver.hor_res = 320;
    driver.ver_res = 240;
    lv_disp_drv_update(lv_disp_get_default(), &driver);
    CHECK(os_rt_start(rt, "demo-stopwatch") == OS_OK);
    CHECK(os_test_eval(rt, "local v,e=os.adc.read(); assert(v==nil and e=='permission denied')") == 0);
    CHECK(os_test_samples == 0);
    lv_obj_update_layout(rt->root);
    CHECK(os_test_labels_in_root(rt->root, rt->root));
    button = os_test_find_label(rt->root, "Stopwatch");
    graphic = os_test_shape(rt->root, 0x1b2b40);
    CHECK(button != NULL && graphic != NULL);
    CHECK(lv_obj_get_y(button) + lv_obj_get_height(button) <= lv_obj_get_y(graphic));
    graphic = os_test_shape(rt->root, 0x33d6cf);
    CHECK(graphic != NULL);
    start_x = lv_obj_get_x(graphic);
    button = os_test_button(rt->root, "Start");
    CHECK(button != NULL);
    lv_event_send(button, LV_EVENT_CLICKED, NULL);
    os_rt_loop(rt, 1234);
    CHECK(os_test_label(rt->root, "00:01.234"));
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) > start_x);
    os_rt_key(rt, "ok");
    os_rt_loop(rt, 500);
    CHECK(os_test_label(rt->root, "00:01.234"));
    os_rt_key(rt, "down");
    CHECK(os_test_label(rt->root, "00:00.000"));
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == start_x);
    CHECK(os_rt_stop(rt) == OS_OK);

    CHECK(os_rt_start(rt, "demo-serial-text") == OS_OK);
    lv_obj_update_layout(rt->root);
    CHECK(os_test_labels_in_root(rt->root, rt->root));
    CHECK(os_test_shape(rt->root, 0xf0f6ff) != NULL);
    before = os_test_logs;
    os_rt_loop(rt, 999);
    CHECK(os_test_logs == before);
    os_rt_loop(rt, 1);
    CHECK(!strcmp(os_test_log, "Hello from OneStar."));
    CHECK(os_rt_stop(rt) == OS_OK);
    os_test_text = "First\r\nSecond\n";
    CHECK(os_rt_start(rt, "demo-serial-text") == OS_OK);
    os_rt_loop(rt, 1000);
    CHECK(!strcmp(os_test_log, "First"));
    os_rt_loop(rt, 1000);
    CHECK(!strcmp(os_test_log, "Second"));
    before = os_test_logs;
    os_rt_loop(rt, 1000);
    CHECK(os_test_logs == before && os_test_label(rt->root, "Done"));
    os_rt_key(rt, "ok");
    os_rt_loop(rt, 1000);
    CHECK(!strcmp(os_test_log, "First"));
    CHECK(os_rt_stop(rt) == OS_OK);
    os_test_text = "";
    CHECK(os_rt_start(rt, "demo-serial-text") == OS_OK);
    CHECK(os_test_label(rt->root, "Text file is empty"));
    before = os_test_logs;
    os_rt_loop(rt, 1000);
    CHECK(os_test_logs == before);
    CHECK(os_rt_stop(rt) == OS_OK);
    os_test_read_error = OS_ERR_IO;
    CHECK(os_rt_start(rt, "demo-serial-text") == OS_OK);
    CHECK(strstr(os_test_log, "Text read failed:") != NULL);
    before = os_test_logs;
    os_rt_loop(rt, 1000);
    CHECK(os_test_logs == before);
    CHECK(os_rt_stop(rt) == OS_OK);
    os_test_text = NULL;
    os_test_read_error = OS_OK;

    CHECK(os_rt_start(rt, "demo-voltage") == OS_OK);
    lv_obj_update_layout(rt->root);
    CHECK(os_test_labels_in_root(rt->root, rt->root));
    graphic = os_test_shape(rt->root, 0xffb020);
    CHECK(graphic != NULL);
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == -1000);
    before = os_test_logs;
    os_rt_loop(rt, 4999);
    CHECK(os_test_samples == 0 && os_test_logs == before);
    os_rt_loop(rt, 1);
    CHECK(os_test_samples == 1 && !strcmp(os_test_log, "[SIM] 1.650 V"));
    CHECK(os_test_label(rt->root, "[SIM] 1.650 V"));
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == 155);
    os_test_simulated = false;
    os_test_mv = 2498;
    os_rt_loop(rt, 5000);
    CHECK(os_test_samples == 2 && !strcmp(os_test_log, "[ADC] 2.498 V"));
    os_test_mv = 5000;
    os_rt_loop(rt, 5000);
    CHECK(os_test_label(rt->root, "[ADC] 5.000 V"));
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == 285);
    os_test_mv = 0;
    os_rt_loop(rt, 5000);
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == 25);
    os_test_adc_error = OS_ERR_IO;
    os_rt_loop(rt, 5000);
    CHECK(strstr(os_test_log, "ADC error:") == os_test_log);
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == -1000);
    CHECK(os_test_eval(rt, "local v,e=os.adc.read(); assert(v==nil and e=='filesystem error')") == 0);
    os_test_adc_error = OS_OK;
    os_test_mv = -1;
    CHECK(os_test_eval(rt, "local v,e=os.adc.read(); assert(v==nil and e=='filesystem error')") == 0);
    pal.adc_read_mv = NULL;
    CHECK(os_test_eval(rt, "local v,e=os.adc.read(); assert(v==nil and e=='not supported')") == 0);
    CHECK(os_rt_stop(rt) == OS_OK);
    before = os_test_samples;
    os_rt_loop(rt, 5000);
    CHECK(os_test_samples == before);
    pal.adc_read_mv = os_test_adc;

    CHECK(os_rt_start(rt, "demo-snake") == OS_OK);
    lv_obj_update_layout(rt->root);
    CHECK(os_test_button_labels_fit(rt->root));
    CHECK(os_test_labels_in_root(rt->root, rt->root));
    button = os_test_find_label(rt->root, "Score: 0");
    graphic = os_test_shape(rt->root, 0x152836);
    CHECK(button != NULL && graphic != NULL);
    CHECK(lv_obj_get_y(button) + lv_obj_get_height(button) <= lv_obj_get_y(graphic));
    graphic = os_test_shape(rt->root, 0x48d987);
    CHECK(graphic != NULL);
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == 145 && lv_obj_get_y(graphic) == 93);
    CHECK(os_test_eval(rt, "app.food={x=9,y=5}; app:render()") == 0);
    button = os_test_shape(rt->root, 0xffbd3d);
    CHECK(button != NULL);
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(button) == 161 && lv_obj_get_y(button) == 93);
    CHECK(!os_test_label(rt->root, " @") && !os_test_label(rt->root, " *"));
    os_rt_key(rt, "left");
    os_rt_loop(rt, 150);
    CHECK(os_test_label(rt->root, "Score: 1"));
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == 161 && lv_obj_get_y(graphic) == 93);
    os_rt_key(rt, "up");
    os_rt_key(rt, "left");
    os_rt_loop(rt, 150);
    CHECK(os_test_eval(rt, "assert(app.snake[1].x==9 and app.snake[1].y==4)") == 0);
    CHECK(os_test_eval(rt, "app.snake={{x=16,y=5},{x=15,y=5}}; app.dx=1; app.dy=0") == 0);
    os_rt_loop(rt, 150);
    CHECK(os_test_label(rt->root, "Game over - OK to restart"));
    os_rt_key(rt, "ok");
    CHECK(os_test_label(rt->root, "Score: 0"));
    CHECK(os_test_eval(rt,
        "app.snake={{x=3,y=3},{x=3,y=4},{x=2,y=4},{x=2,y=3},{x=2,y=2}};"
        "app.dx=-1; app.dy=0") == 0);
    os_rt_loop(rt, 150);
    CHECK(os_test_label(rt->root, "Game over - OK to restart"));
    os_rt_key(rt, "ok");
    CHECK(os_test_eval(rt,
        "app.snake={}; for x=1,15,2 do "
        "local down=math.floor((x-1)/2)%2==0; "
        "for y=1,10 do table.insert(app.snake,{x=x,y=down and y or 11-y}) end; "
        "if x<15 then table.insert(app.snake,{x=x+1,y=down and 10 or 1}) end "
        "end; app.food={x=16,y=5}; app:render(); "
        "for i=1,1000 do table.insert(app.snake,table.remove(app.snake,1)); "
        "app:render() end") == 0);
    CHECK(os_rt_error(rt)[0] == '\0');
    os_rt_key(rt, "ok");
    CHECK(lv_obj_get_child_cnt(rt->root) <= 12);
    CHECK(os_test_eval(rt,
        "app.snake={{x=15,y=10}};"
        "for y=1,10 do for x=1,16 do if not (y==10 and x>=15) then "
        "table.insert(app.snake,{x=x,y=y}) end end end;"
        "app.food={x=16,y=10}; app.dx=1; app.dy=0") == 0);
    os_rt_loop(rt, 150);
    CHECK(os_test_label(rt->root, "You win - OK to restart"));
    graphic = os_test_shape(rt->root, 0x238f65);
    CHECK(graphic != NULL);
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == 33 && lv_obj_get_y(graphic) == 29 &&
          lv_obj_get_width(graphic) == 254);
    CHECK(os_rt_error(rt)[0] == '\0');
    CHECK(os_rt_stop(rt) == OS_OK);

    CHECK(os_rt_start(rt, "demo-climb") == OS_OK);
    lv_obj_update_layout(rt->root);
    CHECK(os_test_labels_in_root(rt->root, rt->root));
    button = os_test_find_label(rt->root, "Floor: 0/100");
    graphic = os_test_shape(rt->root, 0x152836);
    CHECK(button != NULL && graphic != NULL);
    CHECK(lv_obj_get_y(button) + lv_obj_get_height(button) <= lv_obj_get_y(graphic));
    CHECK(os_test_shape(rt->root, 0x5ca7ff) != NULL);
    graphic = os_test_shape(rt->root, 0xffc857);
    CHECK(graphic != NULL);
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == 128 && lv_obj_get_y(graphic) == 154);
    CHECK(!os_test_label(rt->root, "==========") && !os_test_label(rt->root, "@"));
    os_rt_key(rt, "left");
    lv_obj_update_layout(rt->root);
    CHECK(lv_obj_get_x(graphic) == 104);
    os_rt_key(rt, "right");
    CHECK(os_test_eval(rt,
        "app.x=app.platforms[1]+20; app.y=37; app.velocity=-100") == 0);
    os_rt_loop(rt, 20);
    CHECK(os_test_label(rt->root, "Floor: 1/100"));
    CHECK(os_test_eval(rt,
        "app.camera=200; app.y=170; app.x=280; app.velocity=-100") == 0);
    os_rt_loop(rt, 20);
    CHECK(os_test_label(rt->root, "Game over - OK to restart"));
    os_rt_key(rt, "ok");
    CHECK(os_test_label(rt->root, "Floor: 0/100"));
    CHECK(os_test_eval(rt,
        "app.x=app.platforms[100]+20; app.y=3601; app.velocity=-100; app.camera=3500") == 0);
    os_rt_loop(rt, 20);
    CHECK(os_test_label(rt->root, "100 floors! OK to restart"));
    os_rt_key(rt, "ok");
    os_rt_key(rt, "left");
    os_rt_key(rt, "right");
    os_rt_loop(rt, 20);
    for (before = 0; before < 6000 && !os_test_label(rt->root, "100 floors! OK to restart"); before++) {
        CHECK(os_test_eval(rt,
            "local target=app.platforms[math.min(100,app.floor+1)]+32;"
            "if app.x<target-12 then app:onKey('right') "
            "elseif app.x>target+12 then app:onKey('left') end") == 0);
        os_rt_loop(rt, 20);
    }
    CHECK(os_test_label(rt->root, "100 floors! OK to restart"));
    CHECK(os_rt_error(rt)[0] == '\0');
    CHECK(os_rt_stop(rt) == OS_OK);
    CHECK(os_rt_start(rt, "demo-hello") == OS_OK);
    lv_obj_update_layout(rt->root);
    CHECK(os_test_labels_in_root(rt->root, rt->root));
    CHECK(os_test_shape(rt->root, 0xe7f4ff) != NULL);
    CHECK(os_test_label(rt->root, "Hello, OneStar!"));
    CHECK(os_rt_stop(rt) == OS_OK);
    CHECK(os_rt_start(rt, "demo-stopwatch") == OS_OK);
    before = os_test_samples;
    CHECK(os_test_eval(rt, "local v,e=os.adc.read(); assert(v==nil and e=='permission denied')") == 0);
    CHECK(os_test_samples == before);
    CHECK(os_rt_stop(rt) == OS_OK);
    {
        static const struct {
            const char *id;
            uint32_t color;
            int x, y;
        } cases[] = {
            {"demo-stopwatch", 0x1b2b40, 20, 30},
            {"demo-serial-text", 0xf0f6ff, 8, 84},
            {"demo-voltage", 0xffb020, 155, 125},
            {"demo-snake", 0x48d987, 145, 93},
            {"demo-climb", 0xffc857, 128, 154},
            {"demo-hello", 0xe7f4ff, 20, 18}
        };
        static const int sizes[][2] = {{480, 320}, {800, 480}};
        size_t size, i;
        os_test_mv = 1650;
        for (size = 0; size < sizeof(sizes) / sizeof(sizes[0]); size++) {
            driver.hor_res = sizes[size][0];
            driver.ver_res = sizes[size][1];
            lv_disp_drv_update(lv_disp_get_default(), &driver);
            for (i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
                CHECK(os_rt_start(rt, cases[i].id) == OS_OK);
                if (!strcmp(cases[i].id, "demo-voltage")) os_rt_loop(rt, 5000);
                graphic = os_test_shape(rt->root, cases[i].color);
                CHECK(graphic != NULL);
                lv_obj_update_layout(rt->root);
                CHECK(os_test_labels_in_root(rt->root, rt->root));
                CHECK(os_test_button_labels_fit(rt->root));
                CHECK(lv_obj_get_x(graphic) == cases[i].x + (sizes[size][0] - 320) / 2 &&
                      lv_obj_get_y(graphic) == cases[i].y + (sizes[size][1] - 240) / 2);
                CHECK(os_rt_stop(rt) == OS_OK);
            }
        }
    }
    CHECK(os_rt_destroy(rt) == OS_OK);
    lv_deinit();
    SDL_Quit();
    puts("PASS: apps, graphics, gameplay, text playback, ADC timing/errors and permissions");
    return 0;
}
