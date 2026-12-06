#include "nes_runtime.h"

#include <SDL.h>

#include "os_pal.h"

#include <cstdio>
#include <cstring>
#include <vector>

#define CHECK(expression) do { \
    if (!(expression)) { \
        std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expression); \
        return 1; \
    } \
} while (0)

extern "C" const os_pal_t *os_pal_default(void)
{
    return nullptr;
}

int main()
{
    std::vector<uint8_t> rom(16 + 16384 + 8192, 0);
    std::vector<uint8_t> frame(ONESIM_NES_FRAME_BYTES, 0);
    uint8_t invalid_rom[16] = {};
    uint32_t sequence = 0;
    bool received_frame = false;

    CHECK(SDL_Init(SDL_INIT_TIMER) == 0);
    CHECK(onesim_nes_osd_initialize() == OS_OK);
    CHECK(onesim_nes_osd_initialize() == OS_OK);
    CHECK(onesim_nes_start(invalid_rom, sizeof(invalid_rom)) == OS_ERR_BAD_FORMAT);

    std::memcpy(rom.data(), "NES\x1a", 4);
    rom[4] = 1;
    rom[5] = 1;
    rom[16] = 0x4c;
    rom[17] = 0x00;
    rom[18] = 0x80;
    rom[16 + 0x3ffa] = 0x00;
    rom[16 + 0x3ffb] = 0x80;
    rom[16 + 0x3ffc] = 0x00;
    rom[16 + 0x3ffd] = 0x80;
    rom[16 + 0x3ffe] = 0x00;
    rom[16 + 0x3fff] = 0x80;

    CHECK(onesim_nes_set_button("left", true) == OS_OK);
    CHECK(onesim_nes_set_button("unknown", true) == OS_ERR_INVALID_ARG);
    CHECK(onesim_nes_start(rom.data(), rom.size()) == OS_OK);
    for (int attempt = 0; attempt < 200 && !received_frame; attempt++) {
        SDL_Delay(10);
        received_frame = onesim_nes_copy_frame(frame.data(), frame.size(), &sequence);
    }
    CHECK(received_frame && sequence > 0);
    CHECK(onesim_nes_running());
    CHECK(onesim_nes_stop() == OS_OK);
    CHECK(!onesim_nes_running());
    CHECK(onesim_nes_stop() == OS_OK);
    onesim_nes_osd_shutdown();
    SDL_Quit();
    return 0;
}
