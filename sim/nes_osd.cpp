#include "nes_runtime.h"

#include <SDL.h>

#include <algorithm>
#include <cstdarg>
#include <cstdio>
#include <cstring>

extern "C" {
#include "bitmap.h"
#include "event.h"
#include "nesinput.h"
#include "nofrendo.h"
#include "osd.h"
int osd_init_sound(void);
}

static bitmap_t *g_bitmap;
static SDL_mutex *g_frame_mutex;
static SDL_TimerID g_timer;
static SDL_AudioDeviceID g_audio_device;
static void (*g_timer_callback)(void);
static void (*g_audio_callback)(void *, int);
static uint8_t *g_rom;
static size_t g_rom_size;
static size_t g_rom_position;
static uint8_t g_frame[ONESIM_NES_FRAME_BYTES];
static uint32_t g_frame_sequence;
static uint32_t g_palette[256];
static SDL_atomic_t g_buttons;
static SDL_atomic_t g_stop_requested;
static nesinput_t g_joypad;
static bool g_joypad_registered;
static bool g_video_ready;

static Uint32 onesim_nes_timer(Uint32 interval, void *)
{
    if (g_timer_callback != nullptr) g_timer_callback();
    return interval;
}

static void onesim_nes_audio(void *, Uint8 *stream, int length)
{
    if (g_audio_callback != nullptr)
        g_audio_callback(stream, length / (int)sizeof(int16_t));
    else
        std::memset(stream, 0, (size_t)length);
}

static uint8_t onesim_nes_rgb565(uint32_t color, bool high)
{
    uint16_t rgb = (uint16_t)((((color >> 19) & 0x1fu) << 11) |
                              (((color >> 10) & 0x3fu) << 5) |
                              ((color >> 3) & 0x1fu));
    return high ? (uint8_t)(rgb >> 8) : (uint8_t)rgb;
}

extern "C" int nofrendo_log_init(void) { return 0; }
extern "C" void nofrendo_log_shutdown(void) {}

extern "C" int nofrendo_log_print(const char *text)
{
    if (text != nullptr) std::fputs(text, stdout);
    return 0;
}

extern "C" int nofrendo_log_printf(const char *format, ...)
{
    va_list args;
    int result;
    va_start(args, format);
    result = std::vprintf(format, args);
    va_end(args);
    std::fflush(stdout);
    return result;
}

extern "C" void nofrendo_log_assert(int expression, int line, const char *file, char *message)
{
    if (!expression)
        std::fprintf(stderr, "ASSERT FAILED: %s:%d %s\n",
                     file != nullptr ? file : "?", line,
                     message != nullptr ? message : "");
}

extern "C" bitmap_t *vid_getbuffer(void)
{
    if (g_bitmap == nullptr)
        g_bitmap = bmp_create(ONESIM_NES_WIDTH, ONESIM_NES_HEIGHT, 0);
    g_video_ready = g_bitmap != nullptr && g_bitmap->data != nullptr;
    return g_bitmap;
}

extern "C" int vid_init(int, int, viddriver_t *)
{
    return vid_getbuffer() != nullptr ? 0 : -1;
}

extern "C" void vid_shutdown(void)
{
    g_video_ready = false;
}

extern "C" int vid_setmode(int, int) { return 0; }

extern "C" void vid_setpalette(rgb_t *palette)
{
    if (palette == nullptr || g_frame_mutex == nullptr) return;
    SDL_LockMutex(g_frame_mutex);
    for (int i = 0; i < 256; i++) {
        g_palette[i] = ((uint32_t)palette[i].r << 16) |
                       ((uint32_t)palette[i].g << 8) |
                       (uint32_t)palette[i].b;
    }
    SDL_UnlockMutex(g_frame_mutex);
}

extern "C" void vid_flush(void)
{
    if (!g_video_ready || g_bitmap == nullptr || g_frame_mutex == nullptr) return;
    SDL_LockMutex(g_frame_mutex);
    for (int y = 0; y < ONESIM_NES_HEIGHT; y++) {
        const uint8_t *source = g_bitmap->line[y];
        uint8_t *destination = g_frame + y * ONESIM_NES_WIDTH * 2;
        for (int x = 0; x < ONESIM_NES_WIDTH; x++) {
            uint32_t color = g_palette[source[x]];
            destination[x * 2] = onesim_nes_rgb565(color, false);
            destination[x * 2 + 1] = onesim_nes_rgb565(color, true);
        }
    }
    g_frame_sequence++;
    SDL_UnlockMutex(g_frame_mutex);
}

extern "C" void osd_getvideoinfo(vidinfo_t *info)
{
    info->default_width = ONESIM_NES_WIDTH;
    info->default_height = ONESIM_NES_HEIGHT;
    info->driver = nullptr;
}

extern "C" void osd_getsoundinfo(sndinfo_t *info)
{
    info->sample_rate = 44100;
    info->bps = 16;
}

extern "C" int osd_init(void)
{
    if (g_frame_mutex == nullptr || vid_getbuffer() == nullptr) return -1;
    if (!g_joypad_registered) {
        g_joypad.type = INP_JOYPAD0;
        g_joypad.data = 0;
        input_register(&g_joypad);
        g_joypad_registered = true;
    }
    if (osd_init_sound() != 0)
        std::fprintf(stderr, "[OSD] Audio unavailable; continuing without sound.\n");
    return 0;
}

extern "C" void osd_shutdown(void)
{
    if (g_timer != 0) {
        SDL_RemoveTimer(g_timer);
        g_timer = 0;
    }
    if (g_audio_device != 0) {
        SDL_CloseAudioDevice(g_audio_device);
        g_audio_device = 0;
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
    }
    g_audio_callback = nullptr;
    g_timer_callback = nullptr;
    g_video_ready = false;
    bmp_destroy(&g_bitmap);
}

extern "C" int osd_main(int argc, char *argv[])
{
    if (argc < 2) return -1;
    return main_loop(argv[argc - 1], system_nes);
}

extern "C" int osd_installtimer(int frequency, void *function, int, void *, int)
{
    if (frequency <= 0 || function == nullptr) return -1;
    g_timer_callback = (void (*)(void))function;
    g_timer = SDL_AddTimer((Uint32)(1000 / frequency), onesim_nes_timer, nullptr);
    return g_timer != 0 ? 0 : -1;
}

extern "C" void osd_getinput(void)
{
    if (SDL_AtomicGet(&g_stop_requested) != 0)
        nofrendo_request_quit();
    g_joypad.data = SDL_AtomicGet(&g_buttons);
}

extern "C" void osd_getmouse(int *x, int *y, int *button)
{
    *x = 0;
    *y = 0;
    *button = 0;
}

extern "C" void osd_fullname(char *full, const char *shortname)
{
    std::snprintf(full, PATH_MAX, "%s", shortname);
}

extern "C" char *osd_newextension(char *path, char *extension)
{
    char *dot = std::strrchr(path, '.');
    if (dot != nullptr) std::strcpy(dot, extension);
    return path;
}

extern "C" int osd_makesnapname(char *, int) { return -1; }
extern "C" void osd_togglefullscreen(int) {}
extern "C" void osd_initvideo(int *lines) { *lines = ONESIM_NES_HEIGHT; }
extern "C" void osd_shutdownvideo(void) {}
extern "C" void osd_setscreen(int, int, int, int) {}

extern "C" void osd_setsound(void (*callback)(void *, int))
{
    g_audio_callback = callback;
}

extern "C" int osd_init_sound(void)
{
    SDL_AudioSpec wanted = {};
    SDL_AudioSpec obtained = {};
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return -1;
    wanted.freq = 44100;
    wanted.format = AUDIO_S16SYS;
    wanted.channels = 1;
    wanted.samples = 1024;
    wanted.callback = onesim_nes_audio;
    g_audio_device = SDL_OpenAudioDevice(nullptr, 0, &wanted, &obtained, 0);
    if (g_audio_device == 0) {
        SDL_QuitSubSystem(SDL_INIT_AUDIO);
        return -1;
    }
    SDL_PauseAudioDevice(g_audio_device, 0);
    return 0;
}

extern "C" void osd_stopsound(void)
{
    if (g_audio_device != 0) SDL_PauseAudioDevice(g_audio_device, 1);
}
extern "C" void osd_writesound(void *, int) {}
extern "C" int osd_gettime(void) { return (int)SDL_GetTicks(); }
extern "C" char *osd_getromdata(void) { return nullptr; }
extern "C" void osd_release_romdata(void) {}

extern "C" int osd_rom_open(const char *)
{
    if (g_rom == nullptr || g_rom_size == 0) return -1;
    g_rom_position = 0;
    return 0;
}

extern "C" int osd_rom_read(void *destination, int length)
{
    size_t count;
    if (g_rom == nullptr || destination == nullptr || length <= 0) return -1;
    count = std::min((size_t)length, g_rom_size - g_rom_position);
    std::memcpy(destination, g_rom + g_rom_position, count);
    g_rom_position += count;
    return (int)count;
}

extern "C" void osd_rom_close(void)
{
    g_rom_position = 0;
}

os_err_t onesim_nes_osd_initialize(void)
{
    if (g_frame_mutex != nullptr) return OS_OK;
    g_frame_mutex = SDL_CreateMutex();
    if (g_frame_mutex == nullptr) return OS_ERR_NO_MEMORY;
    std::memset(g_frame, 0, sizeof(g_frame));
    std::memset(g_palette, 0, sizeof(g_palette));
    g_frame_sequence = 0;
    SDL_AtomicSet(&g_buttons, 0);
    SDL_AtomicSet(&g_stop_requested, 0);
    return OS_OK;
}

void onesim_nes_osd_shutdown(void)
{
    if (g_frame_mutex == nullptr) return;
    SDL_DestroyMutex(g_frame_mutex);
    g_frame_mutex = nullptr;
    onesim_nes_osd_release_rom();
}

os_err_t onesim_nes_osd_set_rom(const uint8_t *rom, size_t rom_size)
{
    uint8_t *copy;
    if (rom == nullptr || rom_size < 16 || std::memcmp(rom, "NES\x1a", 4) != 0)
        return OS_ERR_BAD_FORMAT;
    if (g_frame_mutex == nullptr) return OS_ERR_NOT_INITIALIZED;
    if (g_rom != nullptr) return OS_ERR_BUSY;
    copy = (uint8_t *)SDL_malloc(rom_size);
    if (copy == nullptr) return OS_ERR_NO_MEMORY;
    std::memcpy(copy, rom, rom_size);
    g_rom = copy;
    g_rom_size = rom_size;
    g_rom_position = 0;
    SDL_LockMutex(g_frame_mutex);
    std::memset(g_frame, 0, sizeof(g_frame));
    g_frame_sequence = 0;
    SDL_UnlockMutex(g_frame_mutex);
    SDL_AtomicSet(&g_buttons, 0);
    SDL_AtomicSet(&g_stop_requested, 0);
    return OS_OK;
}

void onesim_nes_osd_release_rom(void)
{
    SDL_free(g_rom);
    g_rom = nullptr;
    g_rom_size = 0;
    g_rom_position = 0;
}

void onesim_nes_osd_request_stop(void)
{
    SDL_AtomicSet(&g_stop_requested, 1);
}

void onesim_nes_osd_set_buttons(uint32_t buttons)
{
    SDL_AtomicSet(&g_buttons, (int)buttons);
}

bool onesim_nes_osd_copy_frame(uint8_t *data, size_t capacity, uint32_t *sequence)
{
    bool changed = false;
    if (data == nullptr || sequence == nullptr || capacity < sizeof(g_frame) ||
        g_frame_mutex == nullptr)
        return false;
    SDL_LockMutex(g_frame_mutex);
    if (g_frame_sequence != *sequence) {
        std::memcpy(data, g_frame, sizeof(g_frame));
        *sequence = g_frame_sequence;
        changed = true;
    }
    SDL_UnlockMutex(g_frame_mutex);
    return changed;
}
