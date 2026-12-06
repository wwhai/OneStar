#include "runtime_demo.h"
#include "os_pal_esp32.h"

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static lv_color_t os_demo_pixels[CONFIG_ONESTAR_API_WIDTH * 5];
static lv_disp_draw_buf_t os_demo_draw;
static lv_disp_drv_t os_demo_display;

static void os_demo_flush(lv_disp_drv_t *driver, const lv_area_t *area, lv_color_t *pixels)
{
    (void)area;
    (void)pixels;
    lv_disp_flush_ready(driver);
}

void app_main(void)
{
    os_lua_rt_t *retained = NULL;
    os_err_t result;
    result = (os_err_t)os_pal_esp32_mount(false);
    if (result != OS_OK) {
        ESP_LOGE("runtime-demo", "Storage mount failed (%d)", result);
        return;
    }
    lv_init();
    lv_disp_draw_buf_init(&os_demo_draw, os_demo_pixels, NULL, CONFIG_ONESTAR_API_WIDTH * 5);
    lv_disp_drv_init(&os_demo_display);
    os_demo_display.hor_res = CONFIG_ONESTAR_API_WIDTH;
    os_demo_display.ver_res = CONFIG_ONESTAR_API_HEIGHT;
    os_demo_display.flush_cb = os_demo_flush;
    os_demo_display.draw_buf = &os_demo_draw;
    if (lv_disp_drv_register(&os_demo_display) == NULL) {
        ESP_LOGE("runtime-demo", "Display initialization failed (%d)", OS_ERR_NO_MEMORY);
    } else {
        result = os_demo_run(os_pal_default(), lv_scr_act(), CONFIG_ONESTAR_API_APP_ID,
                             &retained);
        if (result != OS_OK) ESP_LOGE("runtime-demo", "Demo failed (%d)", result);
    }
    while (retained != NULL) {
        ESP_LOGE("runtime-demo", "Runtime resources retained; retrying shutdown (%d)", result);
        vTaskDelay(pdMS_TO_TICKS(1000));
        result = os_rt_destroy(retained);
        if (result == OS_OK) retained = NULL;
    }
    lv_deinit();
    result = (os_err_t)os_pal_esp32_unmount();
    if (result != OS_OK) ESP_LOGE("runtime-demo", "Storage unmount failed (%d)", result);
}
