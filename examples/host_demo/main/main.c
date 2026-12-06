#include "os_lua_rt.h"
#include "os_pal_esp32.h"

#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static lv_color_t host_pixels[CONFIG_ONESTAR_DEMO_WIDTH * 5];
static lv_disp_draw_buf_t host_draw;
static lv_disp_drv_t host_display;

static void host_flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_disp_flush_ready(driver);
}

void app_main(void)
{
    os_lua_rt_t *runtime;
    os_err_t result;
    uint32_t previous;

    result = (os_err_t)os_pal_esp32_mount(false);
    if (result != OS_OK) {
        ESP_LOGE("host", "Storage mount failed (%d)", result);
        return;
    }
    lv_init();
    lv_disp_draw_buf_init(&host_draw, host_pixels, NULL, CONFIG_ONESTAR_DEMO_WIDTH * 5);
    lv_disp_drv_init(&host_display);
    host_display.hor_res = CONFIG_ONESTAR_DEMO_WIDTH;
    host_display.ver_res = CONFIG_ONESTAR_DEMO_HEIGHT;
    host_display.flush_cb = host_flush;
    host_display.draw_buf = &host_draw;
    if (lv_disp_drv_register(&host_display) == NULL) {
        ESP_LOGE("host", "Display initialization failed (%d)", OS_ERR_NO_MEMORY);
        lv_deinit();
        result = (os_err_t)os_pal_esp32_unmount();
        if (result != OS_OK) ESP_LOGE("host", "Storage unmount failed (%d)", result);
        return;
    }
    runtime = os_rt_create(os_pal_default(), lv_scr_act(), 0);
    if (runtime == NULL) {
        ESP_LOGE("host", "Runtime initialization failed (%d)", OS_ERR_NO_MEMORY);
        lv_deinit();
        result = (os_err_t)os_pal_esp32_unmount();
        if (result != OS_OK) ESP_LOGE("host", "Storage unmount failed (%d)", result);
        return;
    }
    result = os_rt_start(runtime, CONFIG_ONESTAR_DEMO_APP_ID);
    if (result != OS_OK)
        ESP_LOGE("host", "Application start failed (%d): %s", result, os_rt_error(runtime));
    previous = (uint32_t)(esp_timer_get_time() / 1000);
    while (result == OS_OK && os_rt_running(runtime)) {
        uint32_t now = (uint32_t)(esp_timer_get_time() / 1000);
        uint32_t elapsed = now - previous;
        previous = now;
        lv_tick_inc(elapsed);
        os_rt_loop(runtime, elapsed);
        lv_timer_handler();
        if (os_rt_error(runtime)[0] != '\0') {
            ESP_LOGE("host", "Application failed (%d): %s", OS_ERR_LUA, os_rt_error(runtime));
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(20));
    }
    result = os_rt_destroy(runtime);
    if (result != OS_OK) {
        ESP_LOGE("host", "Runtime shutdown failed; resources retained (%d)", result);
        return;
    }
    lv_deinit();
    result = (os_err_t)os_pal_esp32_unmount();
    if (result != OS_OK) ESP_LOGE("host", "Storage unmount failed (%d)", result);
}
