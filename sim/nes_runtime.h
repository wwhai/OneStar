#ifndef ONESIM_NES_RUNTIME_H
#define ONESIM_NES_RUNTIME_H

#include "os_store.h"

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct os_lua_rt os_lua_rt_t;

#define ONESIM_NES_WIDTH 256
#define ONESIM_NES_HEIGHT 240
#define ONESIM_NES_FRAME_BYTES (ONESIM_NES_WIDTH * ONESIM_NES_HEIGHT * 2)

#ifdef __cplusplus
extern "C" {
#endif

os_err_t onesim_nes_register(os_lua_rt_t *runtime);
void onesim_nes_shutdown(void);
os_err_t onesim_nes_start(const uint8_t *rom, size_t rom_size);
os_err_t onesim_nes_stop(void);
os_err_t onesim_nes_set_button(const char *button, bool pressed);
bool onesim_nes_copy_frame(uint8_t *data, size_t capacity, uint32_t *sequence);
bool onesim_nes_running(void);

#ifdef __cplusplus
}
#endif

os_err_t onesim_nes_osd_initialize(void);
void onesim_nes_osd_shutdown(void);
os_err_t onesim_nes_osd_set_rom(const uint8_t *rom, size_t rom_size);
void onesim_nes_osd_release_rom(void);
void onesim_nes_osd_request_stop(void);
void onesim_nes_osd_set_buttons(uint32_t buttons);
bool onesim_nes_osd_copy_frame(uint8_t *data, size_t capacity, uint32_t *sequence);

#endif
