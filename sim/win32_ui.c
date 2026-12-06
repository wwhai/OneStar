#include "win32_ui.h"
#include "os_manifest.h"
#include "os_pal_sdl.h"

#include <SDL_syswm.h>
#include <stdio.h>
#include <string.h>
#include <windows.h>

#define ONESIM_WIN_LOG_LINES 64
#define ONESIM_WIN_LOG_LINE_SIZE 256
#define ONESIM_WIN_APP_BASE 1000
#define ONESIM_WIN_INFO 2000
#define ONESIM_WIN_LOGS 2001

struct onesim_win_ui {
    const os_pal_t *pal;
    os_lua_rt_t *runtime;
    onesim_store_ui_t *store;
    bool local;
    HWND window;
    WNDPROC previous_proc;
    HMENU bar;
    HMENU apps;
    HWND info_window;
    HWND log_window;
    char apps_id[OS_MAX_APPS][OS_ID_SIZE];
    size_t app_count;
    UINT pending;
    char pending_app[OS_ID_SIZE];
    void (*modal_tick)(void *);
    void *modal_user;
    bool in_modal_tick;
    bool menu_timer;
    char info_id[OS_ID_SIZE];
    void *log_mutex;
    char lines[ONESIM_WIN_LOG_LINES][ONESIM_WIN_LOG_LINE_SIZE];
    size_t log_start;
    size_t log_count;
    unsigned long log_version;
    unsigned long rendered_version;
};

static HDC onesim_font_dc;
static HFONT onesim_font_handle;
static HGDIOBJ onesim_font_old;
static lv_font_t onesim_font_chain[8];
static lv_font_t onesim_system_font;
static uint8_t onesim_font_raw[4096];
static uint8_t onesim_font_bitmap[4096];
static const MAT2 onesim_font_matrix = {{0, 1}, {0, 0}, {0, 0}, {0, 1}};

static bool onesim_win_glyph(uint32_t codepoint, GLYPHMETRICS *metrics, DWORD *size)
{
    wchar_t character;
    WORD index;
    if (onesim_font_dc == NULL || codepoint > 0xffff || (codepoint >= 0xd800 && codepoint <= 0xdfff))
        return false;
    character = (wchar_t)codepoint;
    if (GetGlyphIndicesW(onesim_font_dc, &character, 1, &index, GGI_MARK_NONEXISTING_GLYPHS)
        == GDI_ERROR || index == 0xffff) return false;
    *size = GetGlyphOutlineW(onesim_font_dc, character, GGO_GRAY8_BITMAP, metrics,
                             0, NULL, &onesim_font_matrix);
    return *size != GDI_ERROR && *size <= sizeof(onesim_font_raw) &&
           (size_t)metrics->gmBlackBoxX * metrics->gmBlackBoxY <= sizeof(onesim_font_bitmap);
}

static bool onesim_win_glyph_dsc(const lv_font_t *font, lv_font_glyph_dsc_t *out,
                                 uint32_t letter, uint32_t next)
{
    GLYPHMETRICS metrics;
    DWORD size;
    (void)font;
    (void)next;
    if (!onesim_win_glyph(letter, &metrics, &size)) return false;
    memset(out, 0, sizeof(*out));
    out->adv_w = (uint16_t)metrics.gmCellIncX;
    out->box_w = (uint16_t)metrics.gmBlackBoxX;
    out->box_h = (uint16_t)metrics.gmBlackBoxY;
    out->ofs_x = (int16_t)metrics.gmptGlyphOrigin.x;
    out->ofs_y = (int16_t)(metrics.gmptGlyphOrigin.y - (int)metrics.gmBlackBoxY);
    out->bpp = 8;
    return true;
}

static const uint8_t *onesim_win_glyph_bitmap(const lv_font_t *font, uint32_t letter)
{
    GLYPHMETRICS metrics;
    DWORD size, actual;
    size_t x, y, stride;
    (void)font;
    if (!onesim_win_glyph(letter, &metrics, &size)) return NULL;
    actual = GetGlyphOutlineW(onesim_font_dc, (UINT)letter, GGO_GRAY8_BITMAP, &metrics,
                              size, onesim_font_raw, &onesim_font_matrix);
    if (actual == GDI_ERROR || actual != size) return NULL;
    stride = (metrics.gmBlackBoxX + 3u) & ~3u;
    for (y = 0; y < metrics.gmBlackBoxY; y++)
        for (x = 0; x < metrics.gmBlackBoxX; x++)
            onesim_font_bitmap[y * metrics.gmBlackBoxX + x] =
                (uint8_t)((onesim_font_raw[y * stride + x] * 255u + 32u) / 64u);
    return onesim_font_bitmap;
}

bool onesim_win_font_init(lv_disp_t *display)
{
    GLYPHMETRICS metrics;
    DWORD size;
    const lv_font_t *source = LV_FONT_DEFAULT;
    size_t i;
    if (display == NULL || onesim_font_dc != NULL) {
        SDL_SetError("Invalid system font initialization state");
        return false;
    }
    onesim_font_dc = CreateCompatibleDC(NULL);
    if (onesim_font_dc == NULL) {
        SDL_SetError("Cannot create Windows font context (%lu)", (unsigned long)GetLastError());
        return false;
    }
    onesim_font_handle = CreateFontW(-20, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                                     DEFAULT_CHARSET, OUT_TT_PRECIS, CLIP_DEFAULT_PRECIS,
                                     ANTIALIASED_QUALITY, DEFAULT_PITCH, L"Microsoft YaHei");
    if (onesim_font_handle == NULL) {
        SDL_SetError("Cannot create Windows font (%lu)", (unsigned long)GetLastError());
        onesim_win_font_shutdown();
        return false;
    }
    onesim_font_old = SelectObject(onesim_font_dc, onesim_font_handle);
    if (onesim_font_old == NULL || onesim_font_old == HGDI_ERROR ||
        !onesim_win_glyph(0x79d2, &metrics, &size)) {
        SDL_SetError("Windows Chinese font unavailable (%lu)",
                     (unsigned long)GetLastError());
        onesim_win_font_shutdown();
        return false;
    }
    memset(&onesim_system_font, 0, sizeof(onesim_system_font));
    onesim_system_font.get_glyph_dsc = onesim_win_glyph_dsc;
    onesim_system_font.get_glyph_bitmap = onesim_win_glyph_bitmap;
    onesim_system_font.line_height = source->line_height;
    onesim_system_font.base_line = source->base_line;
    for (i = 0; source != NULL && i < sizeof(onesim_font_chain) / sizeof(onesim_font_chain[0]); i++) {
        onesim_font_chain[i] = *source;
        source = source->fallback;
        onesim_font_chain[i].fallback = source != NULL && i + 1 <
            sizeof(onesim_font_chain) / sizeof(onesim_font_chain[0]) ?
            &onesim_font_chain[i + 1] : &onesim_system_font;
    }
    if (source != NULL) {
        SDL_SetError("Unexpected simulator font fallback chain length");
        onesim_win_font_shutdown();
        return false;
    }
    lv_obj_set_style_text_font(lv_disp_get_scr_act(display), &onesim_font_chain[0], LV_PART_MAIN);
    return true;
}

void onesim_win_font_shutdown(void)
{
    if (onesim_font_dc != NULL && onesim_font_old != NULL && onesim_font_old != HGDI_ERROR)
        SelectObject(onesim_font_dc, onesim_font_old);
    if (onesim_font_handle != NULL) DeleteObject(onesim_font_handle);
    if (onesim_font_dc != NULL) DeleteDC(onesim_font_dc);
    onesim_font_old = NULL;
    onesim_font_handle = NULL;
    onesim_font_dc = NULL;
}

static void onesim_win_log(int level, const char *tag, const char *message, void *user)
{
    onesim_win_ui_t *ui = (onesim_win_ui_t *)user;
    size_t index;
    ui->pal->mutex_lock(ui->log_mutex);
    if (ui->log_count == ONESIM_WIN_LOG_LINES) {
        index = ui->log_start;
        ui->log_start = (ui->log_start + 1) % ONESIM_WIN_LOG_LINES;
    } else {
        index = (ui->log_start + ui->log_count) % ONESIM_WIN_LOG_LINES;
        ui->log_count++;
    }
    snprintf(ui->lines[index], sizeof(ui->lines[index]), "[%d] [%s] %s", level, tag, message);
    ui->log_version++;
    ui->pal->mutex_unlock(ui->log_mutex);
}

static bool onesim_win_wide(const char *text, wchar_t *wide, int count)
{
    return MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, text, -1, wide, count) != 0;
}

static int onesim_win_app_entry(const char *id, bool is_dir, void *user)
{
    onesim_win_ui_t *ui = (onesim_win_ui_t *)user;
    os_app_detail_t *detail;
    os_err_t result;
    char path[OS_PATH_SIZE];
    wchar_t name[OS_NAME_SIZE * 2], escaped[OS_NAME_SIZE * 4];
    size_t i, n = 0;
    int written;
    if (!is_dir || !os_manifest_valid_id(id)) return OS_OK;
    if (ui->app_count >= OS_MAX_APPS) return OS_ERR_LIMIT;
    written = snprintf(path, sizeof(path), "/store/apps/%s/manifest.json", id);
    if (written < 0 || (size_t)written >= sizeof(path)) return OS_ERR_LIMIT;
    detail = (os_app_detail_t *)ui->pal->mem_alloc(sizeof(*detail));
    if (detail == NULL) return OS_ERR_NO_MEMORY;
    result = os_manifest_read_package_file(ui->pal, path, detail);
    if (result == OS_OK && strcmp(id, detail->info.id)) result = OS_ERR_MANIFEST_INVALID;
    if (result == OS_OK && !onesim_win_wide(detail->info.name, name,
                                            (int)(sizeof(name) / sizeof(name[0]))))
        result = OS_ERR_MANIFEST_INVALID;
    if (result == OS_OK) {
        for (i = 0; name[i] != L'\0' && n + 2 < sizeof(escaped) / sizeof(escaped[0]); i++) {
            if (name[i] == L'&') escaped[n++] = L'&';
            escaped[n++] = name[i];
        }
        escaped[n] = L'\0';
        if (!AppendMenuW(ui->apps, MF_STRING, ONESIM_WIN_APP_BASE + ui->app_count, escaped))
            result = OS_ERR_NO_MEMORY;
        else {
            snprintf(ui->apps_id[ui->app_count], sizeof(ui->apps_id[ui->app_count]), "%s", id);
            ui->app_count++;
        }
    }
    ui->pal->mem_free(detail);
    return result;
}

static void onesim_win_update_apps(onesim_win_ui_t *ui)
{
    int result;
    while (GetMenuItemCount(ui->apps) > 0) {
        if (!DeleteMenu(ui->apps, 0, MF_BYPOSITION)) {
            ui->pal->log(3, "OneSim", "Cannot refresh app menu (%d)", OS_ERR_IO);
            return;
        }
    }
    ui->app_count = 0;
    result = ui->pal->fs_list("/store/apps", onesim_win_app_entry, ui);
    if (result != OS_OK) {
        ui->pal->log(3, "OneSim", "App list failed: %s (%d)", os_error_string(result), result);
        AppendMenuW(ui->apps, MF_STRING | MF_GRAYED, 0, L"App list failed; see logs");
    } else if (ui->app_count == 0) {
        AppendMenuW(ui->apps, MF_STRING | MF_GRAYED, 0, L"No available apps");
    }
}

static LRESULT CALLBACK onesim_win_tool_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    if (message == WM_CLOSE) {
        ShowWindow(window, SW_HIDE);
        return 0;
    }
    if (message == WM_SIZE) {
        HWND edit = GetDlgItem(window, 1);
        if (edit != NULL) MoveWindow(edit, 0, 0, LOWORD(lparam), HIWORD(lparam), TRUE);
        return 0;
    }
    return DefWindowProcW(window, message, wparam, lparam);
}

static HWND onesim_win_tool(onesim_win_ui_t *ui, const wchar_t *title)
{
    WNDCLASSW cls;
    HWND window, edit;
    memset(&cls, 0, sizeof(cls));
    cls.lpfnWndProc = onesim_win_tool_proc;
    cls.hInstance = GetModuleHandleW(NULL);
    cls.hCursor = LoadCursorW(NULL, MAKEINTRESOURCEW(32512));
    cls.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    cls.lpszClassName = L"OneSimToolWindow";
    if (!RegisterClassW(&cls) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return NULL;
    window = CreateWindowExW(WS_EX_TOOLWINDOW, cls.lpszClassName, title,
                             WS_OVERLAPPEDWINDOW | WS_CLIPCHILDREN,
                             CW_USEDEFAULT, CW_USEDEFAULT, 640, 480,
                             ui->window, NULL, cls.hInstance, NULL);
    if (window == NULL) return NULL;
    edit = CreateWindowExW(WS_EX_CLIENTEDGE, L"EDIT", L"",
                           WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_LEFT | ES_MULTILINE |
                           ES_AUTOVSCROLL | ES_READONLY,
                           0, 0, 0, 0, window, (HMENU)(INT_PTR)1, cls.hInstance, NULL);
    if (edit == NULL) {
        DestroyWindow(window);
        return NULL;
    }
    SendMessageW(edit, WM_SETFONT, (WPARAM)GetStockObject(DEFAULT_GUI_FONT), TRUE);
    {
        RECT area;
        GetClientRect(window, &area);
        MoveWindow(edit, 0, 0, area.right, area.bottom, TRUE);
    }
    if (IsWindowVisible(ui->window)) ShowWindow(window, SW_SHOW);
    return window;
}

static void onesim_win_set_text(HWND window, const char *text)
{
    wchar_t wide[20000];
    HWND edit = GetDlgItem(window, 1);
    if (edit == NULL || !MultiByteToWideChar(CP_UTF8, 0, text, -1, wide,
                                              (int)(sizeof(wide) / sizeof(wide[0])))) {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Cannot display UTF-8 text (%d)", OS_ERR_INVALID_ARG);
        return;
    }
    if (!SetWindowTextW(edit, wide))
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Cannot update tool window (%d)", OS_ERR_IO);
}

static void onesim_win_info(onesim_win_ui_t *ui)
{
    char text[4096], path[OS_PATH_SIZE];
    const char *id = os_rt_running(ui->runtime) ? os_rt_app_id(ui->runtime) : "";
    os_app_detail_t *detail;
    os_err_t result;
    size_t used, i;
    int written;
    snprintf(ui->info_id, sizeof(ui->info_id), "%s", id);
    if (*id == '\0') {
        onesim_win_set_text(ui->info_window, "No app is running");
        return;
    }
    detail = (os_app_detail_t *)ui->pal->mem_alloc(sizeof(*detail));
    if (detail == NULL) {
        ui->pal->log(3, "OneSim", "App info allocation failed (%d)", OS_ERR_NO_MEMORY);
        onesim_win_set_text(ui->info_window, "App info failed: out of memory");
        return;
    }
    written = snprintf(path, sizeof(path), "/store/apps/%s/manifest.json", id);
    result = written < 0 || (size_t)written >= sizeof(path) ? OS_ERR_LIMIT :
             os_manifest_read_package_file(ui->pal, path, detail);
    if (result != OS_OK) {
        snprintf(text, sizeof(text), "App info failed: %s (%d)", os_error_string(result), result);
        ui->pal->log(3, "OneSim", "%s", text);
    } else {
        written = snprintf(text, sizeof(text),
                           "Running: %s\r\nID: %s\r\nVersion: %s (build %lu)\r\n"
                           "Category: %s\r\nType: %s\r\nPublisher: %s\r\n"
                           "Minimum SDK: %s\r\nSummary: %s\r\nDescription: %s\r\nPermissions:",
                           detail->info.name, detail->info.id, detail->info.version,
                           (unsigned long)detail->info.build, detail->info.category,
                           detail->info.type, detail->publisher_name, detail->min_sdk,
                           detail->info.summary, detail->description);
        used = written < 0 ? 0 : (size_t)written;
        if (used >= sizeof(text)) used = sizeof(text) - 1;
        if (detail->permission_count == 0) snprintf(text + used, sizeof(text) - used, " none");
        for (i = 0; i < detail->permission_count && used < sizeof(text) - 1; i++) {
            written = snprintf(text + used, sizeof(text) - used, " %s", detail->permissions[i]);
            if (written < 0 || (size_t)written >= sizeof(text) - used) break;
            used += (size_t)written;
        }
    }
    onesim_win_set_text(ui->info_window, text);
    ui->pal->mem_free(detail);
}

static LRESULT CALLBACK onesim_win_main_proc(HWND window, UINT message, WPARAM wparam, LPARAM lparam)
{
    onesim_win_ui_t *ui = (onesim_win_ui_t *)GetPropW(window, L"OneSimNativeUI");
    if (ui == NULL) return DefWindowProcW(window, message, wparam, lparam);
    if (message == WM_INITMENUPOPUP && (HMENU)wparam == ui->apps) {
        onesim_win_update_apps(ui);
    } else if (message == WM_ENTERMENULOOP && ui->modal_tick != NULL) {
        ui->menu_timer = SetTimer(window, (UINT_PTR)ui, 30, NULL) != 0;
        if (!ui->menu_timer)
            ui->pal->log(3, "OneSim", "Cannot start menu timer (%d)", OS_ERR_IO);
    } else if (message == WM_EXITMENULOOP && ui->menu_timer) {
        if (!KillTimer(window, (UINT_PTR)ui))
            ui->pal->log(3, "OneSim", "Cannot stop menu timer (%d)", OS_ERR_IO);
        ui->menu_timer = false;
    } else if (message == WM_TIMER && wparam == (UINT_PTR)ui && ui->menu_timer &&
               ui->modal_tick != NULL) {
        if (!ui->in_modal_tick) {
            ui->in_modal_tick = true;
            ui->modal_tick(ui->modal_user);
            ui->in_modal_tick = false;
        }
        return 0;
    } else if (message == WM_COMMAND && HIWORD(wparam) == 0) {
        UINT command = LOWORD(wparam);
        if (command == ONESIM_WIN_INFO || command == ONESIM_WIN_LOGS ||
            (command >= ONESIM_WIN_APP_BASE && command < ONESIM_WIN_APP_BASE + ui->app_count)) {
            if (command >= ONESIM_WIN_APP_BASE && command < ONESIM_WIN_APP_BASE + ui->app_count)
                snprintf(ui->pending_app, sizeof(ui->pending_app), "%s",
                         ui->apps_id[command - ONESIM_WIN_APP_BASE]);
            ui->pending = command;
            return 0;
        }
    }
    return CallWindowProcW(ui->previous_proc, window, message, wparam, lparam);
}

onesim_win_ui_t *onesim_win_ui_create(SDL_Window *window, const os_pal_t *pal,
                                      os_lua_rt_t *runtime, onesim_store_ui_t *store, bool local)
{
    SDL_SysWMinfo info;
    onesim_win_ui_t *ui;
    HMENU view;
    if (window == NULL || pal == NULL || runtime == NULL || store == NULL) return NULL;
    SDL_VERSION(&info.version);
    if (!SDL_GetWindowWMInfo(window, &info) || info.subsystem != SDL_SYSWM_WINDOWS) return NULL;
    ui = (onesim_win_ui_t *)pal->mem_alloc(sizeof(*ui));
    if (ui == NULL) return NULL;
    memset(ui, 0, sizeof(*ui));
    ui->pal = pal;
    ui->runtime = runtime;
    ui->store = store;
    ui->local = local;
    ui->window = info.info.win.window;
    ui->log_mutex = pal->mutex_create();
    ui->bar = CreateMenu();
    ui->apps = CreatePopupMenu();
    view = CreatePopupMenu();
    if (ui->log_mutex == NULL || ui->bar == NULL || ui->apps == NULL || view == NULL) {
        if (view != NULL) DestroyMenu(view);
        if (ui->apps != NULL) DestroyMenu(ui->apps);
        if (ui->bar != NULL) DestroyMenu(ui->bar);
        if (ui->log_mutex != NULL) pal->mutex_destroy(ui->log_mutex);
        pal->mem_free(ui);
        return NULL;
    }
    if (!AppendMenuW(view, MF_STRING, ONESIM_WIN_INFO, L"App Info") ||
        !AppendMenuW(view, MF_STRING, ONESIM_WIN_LOGS, L"Logs") ||
        !AppendMenuW(ui->bar, MF_POPUP, (UINT_PTR)ui->apps, L"Apps")) {
        DestroyMenu(view);
        DestroyMenu(ui->apps);
        DestroyMenu(ui->bar);
        pal->mutex_destroy(ui->log_mutex);
        pal->mem_free(ui);
        return NULL;
    }
    if (!AppendMenuW(ui->bar, MF_POPUP, (UINT_PTR)view, L"View")) {
        DestroyMenu(view);
        DestroyMenu(ui->bar);
        pal->mutex_destroy(ui->log_mutex);
        pal->mem_free(ui);
        return NULL;
    }
    if (!SetPropW(ui->window, L"OneSimNativeUI", ui)) {
        DestroyMenu(ui->bar);
        pal->mutex_destroy(ui->log_mutex);
        pal->mem_free(ui);
        return NULL;
    }
    SetLastError(0);
    ui->previous_proc = (WNDPROC)(LONG_PTR)SetWindowLongPtrW(ui->window, GWLP_WNDPROC,
                                                            (LONG_PTR)onesim_win_main_proc);
    if (ui->previous_proc == NULL || !SetMenu(ui->window, ui->bar)) {
        if (ui->previous_proc != NULL)
            SetWindowLongPtrW(ui->window, GWLP_WNDPROC, (LONG_PTR)ui->previous_proc);
        RemovePropW(ui->window, L"OneSimNativeUI");
        DestroyMenu(ui->bar);
        pal->mutex_destroy(ui->log_mutex);
        pal->mem_free(ui);
        return NULL;
    }
    DrawMenuBar(ui->window);
    os_pal_sdl_set_log_sink(onesim_win_log, ui);
    onesim_win_update_apps(ui);
    return ui;
}

void onesim_win_ui_poll(onesim_win_ui_t *ui)
{
    UINT command;
    size_t i, used;
    char text[ONESIM_WIN_LOG_LINES * (ONESIM_WIN_LOG_LINE_SIZE + 2)];
    const char *id;
    if (ui == NULL) return;
    command = ui->pending;
    ui->pending = 0;
    if (command >= ONESIM_WIN_APP_BASE && command < ONESIM_WIN_APP_BASE + OS_MAX_APPS) {
        const char *app = ui->pending_app;
        os_err_t result;
        if (ui->local) {
            result = os_rt_stop(ui->runtime);
            if (result == OS_OK) result = os_rt_start(ui->runtime, app);
        } else result = os_launch(app);
        if (result == OS_OK) onesim_store_hide(ui->store);
        else {
            ui->pal->log(3, "OneSim", "Cannot start %s: %s (%d): %s", app,
                         os_error_string(result), result, os_rt_error(ui->runtime));
            if (!os_rt_running(ui->runtime)) onesim_store_show(ui->store);
        }
    } else if (command == ONESIM_WIN_INFO) {
        if (ui->info_window == NULL) ui->info_window = onesim_win_tool(ui, L"OneSim - App Info");
        if (ui->info_window == NULL)
            ui->pal->log(3, "OneSim", "Cannot create app info window (%d)", OS_ERR_IO);
        else {
            if (IsWindowVisible(ui->window)) ShowWindow(ui->info_window, SW_SHOW);
            onesim_win_info(ui);
        }
    } else if (command == ONESIM_WIN_LOGS) {
        if (ui->log_window == NULL) ui->log_window = onesim_win_tool(ui, L"OneSim - Logs");
        if (ui->log_window == NULL)
            ui->pal->log(3, "OneSim", "Cannot create log window (%d)", OS_ERR_IO);
        else {
            if (IsWindowVisible(ui->window)) ShowWindow(ui->log_window, SW_SHOW);
            ui->rendered_version = (unsigned long)-1;
        }
    }
    id = os_rt_running(ui->runtime) ? os_rt_app_id(ui->runtime) : "";
    if (ui->info_window != NULL && strcmp(id, ui->info_id)) onesim_win_info(ui);
    if (ui->log_window == NULL) return;
    ui->pal->mutex_lock(ui->log_mutex);
    if (ui->rendered_version == ui->log_version) {
        ui->pal->mutex_unlock(ui->log_mutex);
        return;
    }
    text[0] = '\0';
    used = 0;
    for (i = 0; i < ui->log_count; i++) {
        const char *line = ui->lines[(ui->log_start + i) % ONESIM_WIN_LOG_LINES];
        int written = snprintf(text + used, sizeof(text) - used, "%s\r\n", line);
        if (written < 0 || (size_t)written >= sizeof(text) - used) break;
        used += (size_t)written;
    }
    ui->rendered_version = ui->log_version;
    ui->pal->mutex_unlock(ui->log_mutex);
    onesim_win_set_text(ui->log_window, used ? text : "No logs yet");
    SendMessageW(GetDlgItem(ui->log_window, 1), EM_SETSEL, (WPARAM)-1, (LPARAM)-1);
    SendMessageW(GetDlgItem(ui->log_window, 1), EM_SCROLLCARET, 0, 0);
}

void onesim_win_ui_set_modal_tick(onesim_win_ui_t *ui, void (*tick)(void *), void *user)
{
    if (ui == NULL) return;
    ui->modal_tick = tick;
    ui->modal_user = user;
}

void onesim_win_ui_destroy(onesim_win_ui_t *ui)
{
    if (ui == NULL) return;
    os_pal_sdl_set_log_sink(NULL, NULL);
    if (ui->menu_timer && !KillTimer(ui->window, (UINT_PTR)ui))
        fprintf(stderr, "Cannot stop native menu timer (%d)\n", OS_ERR_IO);
    if (ui->info_window != NULL) DestroyWindow(ui->info_window);
    if (ui->log_window != NULL) DestroyWindow(ui->log_window);
    SetMenu(ui->window, NULL);
    SetWindowLongPtrW(ui->window, GWLP_WNDPROC, (LONG_PTR)ui->previous_proc);
    RemovePropW(ui->window, L"OneSimNativeUI");
    DestroyMenu(ui->bar);
    ui->pal->mutex_destroy(ui->log_mutex);
    ui->pal->mem_free(ui);
}
