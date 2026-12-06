#include "os_store.h"
#include "os_crc32.h"
#include "os_package.h"
#include "os_sha256.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; \
} } while (0)

static const char os_index[] =
    "{\"generated\":1,\"categories\":[\"tools\"],\"apps\":["
    "{\"id\":\"demo\",\"name\":\"Demo\",\"version\":\"1.0.0\",\"build\":1,"
    "\"category\":\"tools\",\"type\":\"app\",\"summary\":\"Demo\",\"size\":4,"
    "\"icon\":\"icons/demo.bin\",\"publisher\":{\"id\":\"pub\",\"verified\":true},"
    "\"updated\":1,\"detail\":\"apps/demo/detail.json\"},"
    "{\"id\":\"newer\",\"name\":\"Newer\",\"version\":\"1.0.0\",\"build\":1,"
    "\"category\":\"tools\",\"type\":\"app\",\"summary\":\"Newer\",\"size\":4,"
    "\"icon\":\"icons/newer.bin\",\"publisher\":{\"id\":\"pub\",\"verified\":true},"
    "\"updated\":2,\"detail\":\"apps/newer/detail.json\"}]}";

static const char os_detail[] =
    "{\"id\":\"demo\",\"name\":\"Demo\",\"version\":\"1.0.0\",\"build\":1,"
    "\"category\":\"tools\",\"type\":\"app\",\"summary\":\"Demo\","
    "\"description\":\"A demo\",\"size\":4,"
    "\"publisher\":{\"id\":\"pub\",\"verified\":true},\"updated\":1,\"created\":1,"
    "\"min_sdk\":\"1.0.0\",\"arch\":[\"x86_64\"],\"permissions\":[],"
    "\"package_sha256\":\"3a6eb0790f39ac87c94f3856b2dd2c5"
    "d110e6811602261a9a923d3bb23adc8b7\"}";

typedef struct {
    char path[256];
    uint8_t data[128 * 1024];
    size_t len;
    bool used;
    bool dir;
} os_mock_file_t;

#define OS_MOCK_FILES 128

typedef union {
    size_t size;
    long double alignment;
    void *pointer;
} os_mock_allocation_t;

static os_mock_file_t os_files[OS_MOCK_FILES];

typedef struct {
    char id[OS_ID_SIZE];
    char detail[8 * 1024];
    uint8_t pkg[1024];
    size_t pkg_len;
} os_mock_app_t;

static os_mock_app_t os_mock_apps[16];
static size_t os_mock_app_count;
static int os_allocations;
static size_t os_allocated_bytes, os_peak_bytes;
static bool os_offline, os_fail_append, os_valid_signature, os_tamper_after_verify;
static bool os_tamper_detail_after_verify;
static bool os_fail_rename;
static const char *os_fail_open_path;
static const char *os_fail_read_path;
static os_mock_file_t *os_last_opened;
static const char *os_index_response = os_index;
static const char *os_detail_response = os_detail;
static char os_large_index[100 * 1024];
static char os_large_detail[32 * 1024];
static char os_oversized_detail[32 * 1024 + 2];
static char os_large_manifest[32 * 1024];
static uint8_t os_large_package[33 * 1024];

static void *os_mock_alloc(size_t size)
{
    os_mock_allocation_t *header = malloc(sizeof(*header) + size);
    if (header == NULL) return NULL;
    header->size = size;
    os_allocations++;
    os_allocated_bytes += size;
    if (os_allocated_bytes > os_peak_bytes) os_peak_bytes = os_allocated_bytes;
    return header + 1;
}

static void os_mock_free(void *ptr)
{
    if (ptr != NULL) {
        os_mock_allocation_t *header = (os_mock_allocation_t *)ptr - 1;
        os_allocations--;
        os_allocated_bytes -= header->size;
        free(header);
    }
}

static os_mock_file_t *os_mock_file(const char *path, bool create)
{
    size_t i;
    for (i = 0; i < OS_MOCK_FILES; i++) {
        if (os_files[i].used && !strcmp(os_files[i].path, path)) return &os_files[i];
    }
    if (create) {
        for (i = 0; i < OS_MOCK_FILES; i++) {
            if (!os_files[i].used) {
                os_files[i].used = true;
                strcpy(os_files[i].path, path);
                os_files[i].len = 0;
                os_files[i].dir = false;
                return &os_files[i];
            }
        }
    }
    return NULL;
}

static os_mock_file_t *os_mock_make_dir(const char *path)
{
    os_mock_file_t *entry = os_mock_file(path, false);
    size_t i;
    if (entry != NULL) return entry->dir ? entry : NULL;
    for (i = 0; i < OS_MOCK_FILES; i++) {
        if (!os_files[i].used) {
            os_files[i].used = true;
            strcpy(os_files[i].path, path);
            os_files[i].len = 0;
            os_files[i].dir = true;
            return &os_files[i];
        }
    }
    return NULL;
}

static bool os_mock_has_child(const char *path)
{
    size_t i, path_len = strlen(path);
    for (i = 0; i < OS_MOCK_FILES; i++) {
        if (!os_files[i].used) continue;
        if (strncmp(os_files[i].path, path, path_len) != 0) continue;
        if (os_files[i].path[path_len] == '/') return true;
    }
    return false;
}

static int os_mock_write(const char *path, const uint8_t *data, size_t len)
{
    os_mock_file_t *file = os_mock_file(path, true);
    if (file == NULL || len > sizeof(file->data)) return OS_ERR_STORAGE;
    if (len != 0) memcpy(file->data, data, len);
    file->len = len;
    return OS_OK;
}

static int os_mock_append(const char *path, const uint8_t *data, size_t len)
{
    os_mock_file_t *file = os_mock_file(path, false);
    if (os_fail_append || file == NULL || len > sizeof(file->data) - file->len)
        return OS_ERR_STORAGE;
    if (len != 0) memcpy(file->data + file->len, data, len);
    file->len += len;
    return OS_OK;
}

static int os_mock_read(const char *path, uint8_t **data, size_t *len)
{
    os_mock_file_t *file = os_mock_file(path, false);
    if (file == NULL) return OS_ERR_NOT_FOUND;
    *data = (uint8_t *)os_mock_alloc(file->len ? file->len : 1);
    if (*data == NULL) return OS_ERR_NO_MEMORY;
    memcpy(*data, file->data, file->len);
    *len = file->len;
    return OS_OK;
}

static bool os_mock_exists(const char *path)
{
    return os_mock_file(path, false) != NULL;
}

static int os_mock_delete(const char *path)
{
    os_mock_file_t *file = os_mock_file(path, false);
    if (file == NULL) return OS_ERR_NOT_FOUND;
    if (file->dir && os_mock_has_child(path)) return OS_ERR_STORAGE;
    file->used = false;
    file->dir = false;
    return OS_OK;
}

static int os_mock_rename(const char *from, const char *to)
{
    os_mock_file_t *file = os_mock_file(from, false);
    size_t i, from_len, to_len;
    if (file == NULL) return OS_ERR_NOT_FOUND;
    if (os_fail_rename) return OS_ERR_STORAGE;
    if (!strcmp(from, to)) return OS_OK;
    to_len = strlen(to);
    for (i = 0; i < OS_MOCK_FILES; i++) {
        if (!os_files[i].used) continue;
        if (strcmp(os_files[i].path, to) == 0 ||
            (strncmp(os_files[i].path, to, to_len) == 0 && os_files[i].path[to_len] == '/')) {
            os_files[i].used = false;
            os_files[i].dir = false;
        }
    }
    from_len = strlen(from);
    for (i = 0; i < OS_MOCK_FILES; i++) {
        char moved[256];
        int length;
        if (!os_files[i].used) continue;
        if (strcmp(os_files[i].path, from) != 0 &&
            (strncmp(os_files[i].path, from, from_len) != 0 ||
             os_files[i].path[from_len] != '/')) continue;
        length = snprintf(moved, sizeof(moved), "%s%s", to, os_files[i].path + from_len);
        if (length < 0 || (size_t)length >= sizeof(moved)) return OS_ERR_LIMIT;
        strcpy(os_files[i].path, moved);
    }
    return OS_OK;
}

static int os_mock_mkdir(const char *path)
{
    char prefix[256];
    size_t i, length = strlen(path);
    if (length >= sizeof(prefix)) return OS_ERR_STORAGE;
    memcpy(prefix, path, length + 1);
    for (i = 1; i <= length; i++) {
        if (prefix[i] != '/' && prefix[i] != '\0') continue;
        prefix[i] = '\0';
        if (os_mock_make_dir(prefix) == NULL) return OS_ERR_STORAGE;
        if (i < length) prefix[i] = '/';
    }
    return OS_OK;
}
typedef struct {
    os_mock_file_t *file;
    size_t position;
} os_mock_stream_t;

static int os_mock_open_read(const char *path, void **handle)
{
    os_mock_file_t *file = os_mock_file(path, false);
    os_mock_stream_t *stream;
    if (os_fail_open_path != NULL && !strcmp(path, os_fail_open_path))
        return OS_ERR_NO_MEMORY;
    if (file == NULL) return OS_ERR_NOT_FOUND;
    stream = (os_mock_stream_t *)os_mock_alloc(sizeof(*stream));
    if (stream == NULL) return OS_ERR_NO_MEMORY;
    stream->file = file;
    stream->position = 0;
    os_last_opened = file;
    *handle = stream;
    return OS_OK;
}

static int os_mock_read_chunk(void *handle, uint8_t *data, size_t capacity, size_t *len)
{
    os_mock_stream_t *stream = (os_mock_stream_t *)handle;
    size_t count = stream->file->len - stream->position;
    if (os_fail_read_path != NULL && !strcmp(stream->file->path, os_fail_read_path))
        return OS_ERR_IO;
    if (count > capacity) count = capacity;
    memcpy(data, stream->file->data + stream->position, count);
    stream->position += count;
    *len = count;
    return OS_OK;
}

static int os_mock_close_read(void *handle)
{
    os_mock_free(handle);
    return OS_OK;
}

static int os_mock_list(const char *path, os_fs_entry_cb cb, void *user)
{
    size_t i, path_len = strlen(path);
    bool exists = os_mock_file(path, false) != NULL;
    int result = OS_OK;
    if (path_len == 0) return OS_ERR_INVALID_ARG;
    for (i = 0; i < OS_MOCK_FILES; i++) {
        const char *child;
        if (!os_files[i].used) continue;
        if (strncmp(os_files[i].path, path, path_len) != 0) continue;
        if (os_files[i].path[path_len] != '/') continue;
        child = os_files[i].path + path_len + 1;
        if (strchr(child, '/') != NULL) continue;
        exists = true;
        result = cb(child, os_files[i].dir, user);
        if (result != OS_OK) return result;
    }
    return exists ? OS_OK : OS_ERR_NOT_FOUND;
}

static int os_mock_http_send(const uint8_t *data, size_t len, http_resp_cb cb, void *user)
{
    size_t offset;
    for (offset = 0; offset < len;) {
        size_t chunk = len - offset < 7 ? len - offset : 7;
        if (cb(data + offset, chunk, len, user) != OS_OK) return OS_ERR_NETWORK;
        offset += chunk;
    }
    return OS_OK;
}

static int os_mock_http(const char *url, http_resp_cb cb, void *user)
{
    static const uint8_t signature[64] = { 0x55 };
    const uint8_t *data;
    size_t len, i;
    if (os_offline) return OS_ERR_NETWORK;
    if (strstr(url, ".sig") != NULL)
        return os_mock_http_send(signature, sizeof(signature), cb, user);
    for (i = 0; i < os_mock_app_count; i++) {
        char needle[OS_ID_SIZE + 16];
        if (!strstr(url, "apps/")) continue;
        snprintf(needle, sizeof(needle), "apps/%s/", os_mock_apps[i].id);
        if (strstr(url, needle) == NULL) continue;
        if (strstr(url, "detail.json") != NULL)
            return os_mock_http_send((const uint8_t *)os_mock_apps[i].detail,
                                     strlen(os_mock_apps[i].detail), cb, user);
        if (strstr(url, ".onepkg") != NULL)
            return os_mock_http_send(os_mock_apps[i].pkg, os_mock_apps[i].pkg_len, cb, user);
    }
    if (strstr(url, ".sig") != NULL) {
        data = signature; len = sizeof(signature);
    } else if (strstr(url, "index.json") != NULL) {
        data = (const uint8_t *)os_index_response; len = strlen(os_index_response);
    } else if (strstr(url, "detail.json") != NULL) {
        data = (const uint8_t *)os_detail_response; len = strlen(os_detail_response);
    } else if (strstr(url, "demo.onepkg") != NULL) {
        data = (const uint8_t *)"data"; len = 4;
    } else return OS_ERR_NOT_FOUND;
    return os_mock_http_send(data, len, cb, user);
}

static int os_mock_task(void (*fn)(void *), const char *name,
                        uint32_t stack, int prio, void *arg)
{
    (void)name; (void)stack; (void)prio;
    fn(arg);
    return OS_OK;
}

static void *os_mock_mutex_create(void) { return os_files; }
static void os_mock_mutex(void *mutex) { (void)mutex; }
static void os_mock_delay(uint32_t ms) { (void)ms; }
static void os_mock_log(int level, const char *tag, const char *fmt, ...)
{
    (void)level; (void)tag; (void)fmt;
}
static int os_mock_verify(const uint8_t key[32], const uint8_t *message,
                          size_t len, const uint8_t sig[64])
{
    (void)key; (void)message; (void)len;
    return os_valid_signature && sig[0] == 0x55 ? 0 : -1;
}

static char os_mock_verify_buffer[132 * 1024];

static int os_mock_verify_stream(const uint8_t key[32], const uint8_t sig[64],
                                 os_stream_read_cb read, void *user)
{
    uint8_t chunk[19];
    size_t count, offset = 0, i;
    bool index_match, detail_match = false;
    const char *detail_source = os_detail_response;
    os_mock_file_t *file = os_last_opened;
    int result;
    (void)key;
    do {
        count = 0;
        result = read(user, chunk, sizeof(chunk), &count);
        if (result != OS_OK) return result;
        if (offset + count > sizeof(os_mock_verify_buffer)) return OS_ERR_SIGNATURE;
        memcpy(os_mock_verify_buffer + offset, chunk, count);
        offset += count;
    } while (count != 0);
    index_match = offset == strlen(os_index_response) &&
                  !memcmp(os_mock_verify_buffer, os_index_response, offset);
    for (i = 0; i < os_mock_app_count; i++) {
        if (offset != strlen(os_mock_apps[i].detail)) continue;
        if (memcmp(os_mock_verify_buffer, os_mock_apps[i].detail, offset)) continue;
        detail_match = true;
        detail_source = os_mock_apps[i].detail;
        break;
    }
    if (!detail_match && offset == strlen(os_detail_response) &&
        !memcmp(os_mock_verify_buffer, os_detail_response, offset))
        detail_match = true;
    if (!os_valid_signature || sig[0] != 0x55 || (!index_match && !detail_match))
        return OS_ERR_SIGNATURE;
    if ((index_match && os_tamper_after_verify) ||
        (detail_match && os_tamper_detail_after_verify)) {
        const char *response = index_match ? os_index_response : detail_source;
        const char *name = strstr(response, "\"name\":\"");
        size_t position;
        if (file == NULL || name == NULL) return OS_ERR_IO;
        position = (size_t)(name - response) + strlen("\"name\":\"");
        if (position >= file->len) return OS_ERR_IO;
        file->data[position] ^= 1;
    }
    return OS_OK;
}

static const os_pal_t os_mock_pal = {
    .http_get = os_mock_http,
    .fs_write = os_mock_write,
    .fs_read = os_mock_read,
    .fs_exists = os_mock_exists,
    .fs_delete = os_mock_delete,
    .mem_alloc = os_mock_alloc,
    .mem_free = os_mock_free,
    .task_create = os_mock_task,
    .arch = "x86_64",
    .log = os_mock_log,
    .fs_append = os_mock_append,
    .fs_mkdir = os_mock_mkdir,
    .fs_list = os_mock_list,
    .fs_rename = os_mock_rename,
    .fs_open_read = os_mock_open_read,
    .fs_read_chunk = os_mock_read_chunk,
    .fs_close_read = os_mock_close_read,
    .delay_ms = os_mock_delay,
    .mutex_create = os_mock_mutex_create,
    .mutex_lock = os_mock_mutex,
    .mutex_unlock = os_mock_mutex,
    .mutex_destroy = os_mock_mutex,
    .ed25519_verify = os_mock_verify,
    .ed25519_verify_stream = os_mock_verify_stream
};

const os_pal_t *os_pal_default(void) { return &os_mock_pal; }

typedef struct {
    int calls;
    os_err_t result;
    bool verified;
    os_app_detail_t *copy;
} os_callback_result_t;

static void os_detail_callback(os_err_t result, const os_app_detail_t *detail, void *user)
{
    os_callback_result_t *output = (os_callback_result_t *)user;
    output->calls++;
    output->result = result;
    output->verified = detail != NULL && detail->info.publisher_verified;
    if (detail != NULL && output->copy != NULL) *output->copy = *detail;
}

static size_t os_test_package_entry(uint8_t *output, size_t position, const char *name,
                                    const uint8_t *data, size_t len)
{
    size_t name_len = strlen(name), padding;
    output[position++] = (uint8_t)name_len;
    output[position++] = (uint8_t)(name_len >> 8);
    output[position++] = 0;
    output[position++] = 0;
    output[position++] = (uint8_t)len;
    output[position++] = (uint8_t)(len >> 8);
    output[position++] = (uint8_t)(len >> 16);
    output[position++] = (uint8_t)(len >> 24);
    memcpy(output + position, name, name_len);
    position += name_len;
    padding = (4 - (name_len & 3)) & 3;
    memset(output + position, 0, padding);
    position += padding;
    memcpy(output + position, data, len);
    position += len;
    padding = (4 - (len & 3)) & 3;
    memset(output + position, 0, padding);
    return position + padding;
}

static const char os_app_manifest[] =
    "{\"id\":\"demo\",\"name\":\"Demo\",\"version\":\"1.0.0\",\"build\":1,"
    "\"category\":\"tools\",\"type\":\"app\",\"summary\":\"Demo\","
    "\"description\":\"A demo\",\"size\":4,\"publisher\":{\"id\":\"pub\"},"
    "\"updated\":1,\"created\":1,\"min_sdk\":\"1.0.0\",\"arch\":[\"x86_64\"],"
    "\"permissions\":[]}";

static const char os_evil_manifest[] =
    "{\"id\":\"evil\",\"name\":\"Evil\",\"version\":\"1.0.0\",\"build\":1,"
    "\"category\":\"tools\",\"type\":\"app\",\"summary\":\"Evil\","
    "\"description\":\"An evil app\",\"size\":4,\"publisher\":{\"id\":\"pub\"},"
    "\"updated\":1,\"created\":1,\"min_sdk\":\"1.0.0\",\"arch\":[\"x86_64\"],"
    "\"permissions\":[]}";

static int os_mock_install_tree(const char *root)
{
    char path[256];
    int length;
    if (os_mock_make_dir(root) == NULL) return OS_ERR_STORAGE;
    length = snprintf(path, sizeof(path), "%s/manifest.json", root);
    if (length < 0 || (size_t)length >= sizeof(path)) return OS_ERR_LIMIT;
    if (os_mock_write(path, (const uint8_t *)os_app_manifest, strlen(os_app_manifest)) != OS_OK)
        return OS_ERR_STORAGE;
    length = snprintf(path, sizeof(path), "%s/app.lua", root);
    if (length < 0 || (size_t)length >= sizeof(path)) return OS_ERR_LIMIT;
    if (os_mock_write(path, (const uint8_t *)"return {}", 9) != OS_OK) return OS_ERR_STORAGE;
    return OS_OK;
}

static int os_mock_journal(const char *id, bool had_old, bool had_data)
{
    uint8_t record[64];
    uint32_t crc;
    size_t len = 6, id_len = strlen(id);
    int length;
    char path[256];
    if (id_len >= sizeof(record) - 10) return OS_ERR_LIMIT;
    memcpy(record, "OST1", 4);
    record[4] = (uint8_t)((had_old ? 1u : 0u) | (had_data ? 2u : 0u));
    record[5] = (uint8_t)id_len;
    memcpy(record + 6, id, id_len);
    len += id_len;
    crc = os_crc32(record, len);
    record[len++] = (uint8_t)crc;
    record[len++] = (uint8_t)(crc >> 8);
    record[len++] = (uint8_t)(crc >> 16);
    record[len++] = (uint8_t)(crc >> 24);
    length = snprintf(path, sizeof(path), "/store/transactions/%s.txn", id);
    if (length < 0 || (size_t)length >= sizeof(path)) return OS_ERR_LIMIT;
    return os_mock_write(path, record, len) == OS_OK ? OS_OK : OS_ERR_STORAGE;
}

static char os_index_response_buf[32 * 1024];

static size_t os_mock_index_append(size_t used, const char *format, ...)
{
    va_list args;
    int length;
    va_start(args, format);
    length = vsnprintf(os_index_response_buf + used, sizeof(os_index_response_buf) - used,
                       format, args);
    va_end(args);
    if (length < 0 || (size_t)length >= sizeof(os_index_response_buf) - used) return 0;
    return used + (size_t)length;
}

static int os_mock_app_build(const char *id, const char *deps_json)
{
    char manifest[512], detail[8 * 1024];
    char hex[65];
    os_sha256_t sha;
    uint8_t digest[32];
    os_mock_app_t *app;
    size_t manifest_len, package_len, expected;
    uint32_t size = 0;
    int length, attempt;
    if (os_mock_app_count >= sizeof(os_mock_apps) / sizeof(os_mock_apps[0]))
        return OS_ERR_LIMIT;
    app = &os_mock_apps[os_mock_app_count];
    for (attempt = 0; attempt < 3; attempt++) {
        length = snprintf(manifest, sizeof(manifest),
            "{\"id\":\"%s\",\"name\":\"%s\",\"version\":\"1.0.0\",\"build\":1,"
            "\"category\":\"tools\",\"type\":\"app\",\"summary\":\"S\","
            "\"description\":\"D\",\"size\":%lu,\"publisher\":{\"id\":\"pub\"},"
            "\"updated\":1,\"created\":1,\"min_sdk\":\"1.0.0\","
            "\"arch\":[\"x86_64\"],\"permissions\":[]%s%s}",
            id, id, (unsigned long)size, deps_json ? ",\"deps\":" : "",
            deps_json ? deps_json : "");
        if (length < 0 || (size_t)length >= sizeof(manifest)) return OS_ERR_LIMIT;
        manifest_len = (size_t)length;
        memcpy(app->pkg, "ONEPKG1\0", 8);
        package_len = os_test_package_entry(app->pkg, 8, "manifest.json",
                                            (const uint8_t *)manifest, manifest_len);
        package_len = os_test_package_entry(app->pkg, package_len, "app.lua",
                                            (const uint8_t *)"return {}", 9);
        if (package_len + 8 > sizeof(app->pkg)) return OS_ERR_LIMIT;
        memset(app->pkg + package_len, 0, 8);
        package_len += 8;
        expected = package_len;
        if (size == expected) break;
        size = (uint32_t)expected;
    }
    app->pkg_len = package_len;
    os_sha256_init(&sha);
    os_sha256_update(&sha, app->pkg, package_len);
    os_sha256_final(&sha, digest);
    os_sha256_hex(digest, hex);
    length = snprintf(detail, sizeof(detail),
        "{\"id\":\"%s\",\"name\":\"%s\",\"version\":\"1.0.0\",\"build\":1,"
        "\"category\":\"tools\",\"type\":\"app\",\"summary\":\"S\",\"description\":\"D\","
        "\"size\":%lu,\"publisher\":{\"id\":\"pub\",\"verified\":true},\"updated\":1,"
        "\"created\":1,\"min_sdk\":\"1.0.0\",\"arch\":[\"x86_64\"],\"permissions\":[],"
        "\"package_sha256\":\"%s\"%s%s%s}",
        id, id, (unsigned long)package_len, hex,
        deps_json ? ",\"deps\":" : "", deps_json ? deps_json : "",
        deps_json ? "" : "");
    if (length < 0 || (size_t)length >= sizeof(app->detail)) return OS_ERR_LIMIT;
    memcpy(app->detail, detail, (size_t)length + 1);
    memcpy(app->id, id, strlen(id) + 1);
    os_mock_app_count++;
    return OS_OK;
}

static int os_mock_index_build(void)
{
    size_t used, i;
    used = os_mock_index_append(0, "{\"generated\":1,\"categories\":[\"tools\"],\"apps\":[");
    if (used == 0) return OS_ERR_LIMIT;
    for (i = 0; i < os_mock_app_count; i++) {
        used = os_mock_index_append(used,
            "%s{\"id\":\"%s\",\"name\":\"%s\",\"version\":\"1.0.0\",\"build\":1,"
            "\"category\":\"tools\",\"type\":\"app\",\"summary\":\"S\",\"size\":%lu,"
            "\"icon\":\"icons/x.bin\",\"publisher\":{\"id\":\"pub\",\"verified\":true},"
            "\"updated\":%lu,\"detail\":\"apps/%s/detail.json\"}",
            i ? "," : "", os_mock_apps[i].id, os_mock_apps[i].id,
            (unsigned long)os_mock_apps[i].pkg_len, (unsigned long)(i + 1),
            os_mock_apps[i].id);
        if (used == 0) return OS_ERR_LIMIT;
    }
    used = os_mock_index_append(used, "]}");
    if (used == 0) return OS_ERR_LIMIT;
    os_index_response = os_index_response_buf;
    return OS_OK;
}

typedef struct {
    int calls;
    bool dependency_installed_before_confirm;
    size_t dependencies;
} os_confirm_probe_t;

static bool os_confirm_probe(const os_app_detail_t *detail, void *user)
{
    os_confirm_probe_t *probe = (os_confirm_probe_t *)user;
    probe->calls++;
    probe->dependencies = detail->dep_count;
    probe->dependency_installed_before_confirm =
        os_mock_exists("/store/apps/dep/manifest.json");
    return true;
}

static int os_test_dependency_install(void)
{
    uint8_t key[32] = { 1 };
    os_config_t config = { .repo_url = "https://offline.invalid", .pal = &os_mock_pal,
                           .repo_public_key = key };
    os_confirm_probe_t probe;
    const char *needs_deps =
        "[{\"uuid\":\"01020304-0506-0708-090a-0b0c0d0e0f10\",\"id\":\"dep\","
        "\"version\":\"1.0.0\",\"optional\":false}]";
    const char *nested_deps =
        "[{\"uuid\":\"01020304-0506-0708-090a-0b0c0d0e0f13\",\"id\":\"leaf\","
        "\"version\":\"1.0.0\",\"optional\":false}]";
    const char *uses_nested_deps =
        "[{\"uuid\":\"01020304-0506-0708-090a-0b0c0d0e0f14\",\"id\":\"nested\","
        "\"version\":\"1.0.0\",\"optional\":false}]";
    const char *cycle_a_deps =
        "[{\"uuid\":\"01020304-0506-0708-090a-0b0c0d0e0f15\",\"id\":\"cycle-b\","
        "\"version\":\"1.0.0\",\"optional\":false}]";
    const char *cycle_b_deps =
        "[{\"uuid\":\"01020304-0506-0708-090a-0b0c0d0e0f16\",\"id\":\"cycle-a\","
        "\"version\":\"1.0.0\",\"optional\":false}]";
    memset(os_files, 0, sizeof(os_files));
    memset(&probe, 0, sizeof(probe));
    os_mock_app_count = 0;
    CHECK(os_mock_app_build("dep", NULL) == OS_OK);
    CHECK(os_mock_app_build("needs", needs_deps) == OS_OK);
    CHECK(os_mock_app_build("orphan",
        "[{\"uuid\":\"01020304-0506-0708-090a-0b0c0d0e0f11\",\"id\":\"absent\","
        "\"version\":\"1.0.0\",\"optional\":false}]") == OS_OK);
    CHECK(os_mock_app_build("outdated",
        "[{\"uuid\":\"01020304-0506-0708-090a-0b0c0d0e0f12\",\"id\":\"dep\","
        "\"version\":\"^2.0.0\",\"optional\":false}]") == OS_OK);
    CHECK(os_mock_app_build("leaf", NULL) == OS_OK);
    CHECK(os_mock_app_build("nested", nested_deps) == OS_OK);
    CHECK(os_mock_app_build("uses_nested", uses_nested_deps) == OS_OK);
    CHECK(os_mock_app_build("cycle-a", cycle_a_deps) == OS_OK);
    CHECK(os_mock_app_build("cycle-b", cycle_b_deps) == OS_OK);
    CHECK(os_mock_index_build() == OS_OK);
    os_valid_signature = true;
    CHECK(os_init(&config) == OS_OK);
    CHECK(os_refresh() == OS_OK);
    CHECK(os_install("orphan", os_confirm_probe, NULL, &probe) == OS_ERR_DEPENDENCY);
    CHECK(probe.calls == 0);
    CHECK(!os_mock_exists("/store/apps/orphan"));
    CHECK(os_install("outdated", os_confirm_probe, NULL, &probe) == OS_ERR_DEPENDENCY);
    CHECK(probe.calls == 0);
    CHECK(os_install("cycle-a", os_confirm_probe, NULL, &probe) == OS_ERR_DEPENDENCY);
    CHECK(probe.calls == 0);
    CHECK(!os_mock_exists("/store/apps/cycle-a"));
    CHECK(!os_mock_exists("/store/apps/cycle-b"));
    CHECK(os_install("uses_nested", os_confirm_probe, NULL, &probe) == OS_OK);
    CHECK(probe.calls == 1 && probe.dependencies == 1);
    CHECK(os_mock_exists("/store/apps/leaf/manifest.json"));
    CHECK(os_mock_exists("/store/apps/nested/manifest.json"));
    CHECK(os_mock_exists("/store/apps/uses_nested/app.lua"));
    CHECK(os_install("needs", os_confirm_probe, NULL, &probe) == OS_OK);
    CHECK(probe.calls == 2 && probe.dependencies == 1);
    CHECK(!probe.dependency_installed_before_confirm);
    CHECK(os_mock_exists("/store/apps/dep/manifest.json"));
    CHECK(os_mock_exists("/store/apps/needs/app.lua"));
    CHECK(!os_mock_exists("/store/apps/dep/dep.onepkg"));
    CHECK(os_install("needs", os_confirm_probe, NULL, &probe) == OS_OK);
    CHECK(probe.calls == 3);
    CHECK(os_deinit() == OS_OK);
    os_index_response = os_index;
    os_mock_app_count = 0;
    CHECK(os_allocations == 0);
    return 0;
}

static int os_test_power_loss_recovery(void)
{
    uint8_t key[32] = { 1 };
    os_config_t config = { .repo_url = "https://offline.invalid", .pal = &os_mock_pal,
                           .repo_public_key = key };
    os_err_t result;
    memset(os_files, 0, sizeof(os_files));
    CHECK(os_init(&config) == OS_OK);
    CHECK(os_mock_install_tree("/store/apps/demo") == OS_OK);
    CHECK(os_mock_mkdir("/store/backup") == OS_OK);
    CHECK(os_mock_rename("/store/apps/demo", "/store/backup/demo") == OS_OK);
    CHECK(!os_mock_exists("/store/apps/demo"));
    CHECK(os_package_recover(&os_mock_pal) == OS_OK);
    CHECK(os_mock_exists("/store/apps/demo/manifest.json"));
    CHECK(!os_mock_exists("/store/backup/demo"));
    CHECK(os_deinit() == OS_OK);
    CHECK(os_mock_exists("/store/apps/demo/manifest.json"));

    memset(os_files, 0, sizeof(os_files));
    CHECK(os_mock_make_dir("/store/backup/demo") != NULL);
    CHECK(os_mock_write("/store/backup/demo/manifest.json",
                        (const uint8_t *)os_evil_manifest, strlen(os_evil_manifest)) == OS_OK);
    CHECK(os_mock_journal("demo", true, false) == OS_OK);
    result = os_init(&config);
    CHECK(result == OS_OK);
    CHECK(!os_mock_exists("/store/apps/demo"));
    CHECK(!os_mock_exists("/store/backup/demo"));
    CHECK(os_mock_exists("/store/quarantine/demo.journal.0"));
    CHECK(os_mock_exists("/store/quarantine/demo.backup.0"));
    CHECK(os_deinit() == OS_OK);
    CHECK(os_init(&config) == OS_OK);
    CHECK(os_deinit() == OS_OK);

    memset(os_files, 0, sizeof(os_files));
    CHECK(os_mock_write("/store/transactions/demo.txn", (const uint8_t *)"broken", 6) == OS_OK);
    CHECK(os_init(&config) == OS_OK);
    CHECK(!os_mock_exists("/store/transactions/demo.txn"));
    CHECK(os_mock_exists("/store/quarantine/demo.journal.0"));
    CHECK(os_deinit() == OS_OK);

    memset(os_files, 0, sizeof(os_files));
    CHECK(os_mock_install_tree("/store/staging/demo") == OS_OK);
    CHECK(os_mock_journal("demo", false, false) == OS_OK);
    CHECK(os_init(&config) == OS_OK);
    CHECK(!os_mock_exists("/store/staging/demo"));
    CHECK(!os_mock_exists("/store/transactions/demo.txn"));
    CHECK(!os_mock_exists("/store/apps/demo"));
    CHECK(os_deinit() == OS_OK);

    memset(os_files, 0, sizeof(os_files));
    CHECK(os_init(&config) == OS_OK);
    CHECK(os_mock_install_tree("/store/apps/demo") == OS_OK);
    CHECK(os_mock_rename("/store/apps/demo", "/store/backup/demo") == OS_OK);
    CHECK(os_mock_make_dir("/store/apps/demo") != NULL);
    CHECK(os_mock_write("/store/apps/demo/manifest.json", (const uint8_t *)"{\"id\":", 6) == OS_OK);
    CHECK(os_package_recover(&os_mock_pal) == OS_OK);
    CHECK(os_mock_exists("/store/apps/demo/app.lua"));
    CHECK(!os_mock_exists("/store/backup/demo"));
    CHECK(os_mock_exists("/store/quarantine/demo.invalid.0"));
    CHECK(os_deinit() == OS_OK);

    memset(os_files, 0, sizeof(os_files));
    CHECK(os_init(&config) == OS_OK);
    CHECK(os_mock_make_dir("/store/backup/demo") != NULL);
    CHECK(os_mock_write("/store/backup/demo/manifest.json",
                        (const uint8_t *)os_evil_manifest, strlen(os_evil_manifest)) == OS_OK);
    os_fail_rename = true;
    result = os_package_recover(&os_mock_pal);
    os_fail_rename = false;
    CHECK(result == OS_ERR_IO);
    CHECK(os_mock_exists("/store/backup/demo/manifest.json"));
    CHECK(!os_mock_exists("/store/quarantine/demo.backup.0"));
    CHECK(os_deinit() == OS_OK);
    CHECK(os_allocations == 0);
    return 0;
}

static int os_test_package_memory(os_app_detail_t *detail)
{
    static const char prefix[] =
        "{\"id\":\"demo\",\"name\":\"Demo\",\"version\":\"1.0.0\",\"build\":1,"
        "\"category\":\"tools\",\"type\":\"app\",\"summary\":\"Demo\","
        "\"description\":\"A demo\",\"size\":4,\"publisher\":{\"id\":\"pub\"},"
        "\"updated\":1,\"created\":1,\"min_sdk\":\"1.0.0\","
        "\"arch\":[\"x86_64\"],\"permissions\":[],\"future\":\"";
    static const uint8_t source[] = "return {}";
    os_sha256_t sha;
    uint8_t digest[32];
    size_t manifest_len, package_len, peak;
    char *id;
    memcpy(os_large_manifest, prefix, sizeof(prefix) - 1);
    manifest_len = sizeof(prefix) - 1;
    CHECK(manifest_len + 32000 + 3 <= sizeof(os_large_manifest));
    memset(os_large_manifest + manifest_len, 'x', 32000);
    manifest_len += 32000;
    memcpy(os_large_manifest + manifest_len, "\"}", 3);
    manifest_len += 2;
    CHECK(manifest_len <= 32u * 1024u);

    memcpy(os_large_package, "ONEPKG1\0", 8);
    package_len = os_test_package_entry(os_large_package, 8, "manifest.json",
                                        (const uint8_t *)os_large_manifest, manifest_len);
    package_len = os_test_package_entry(os_large_package, package_len, "app.lua",
                                        source, sizeof(source) - 1);
    CHECK(package_len + 8 <= sizeof(os_large_package));
    memset(os_large_package + package_len, 0, 8);
    package_len += 8;
    CHECK(os_mock_write("/store/apps/demo.onepkg", os_large_package, package_len) == OS_OK);
    detail->info.size = (uint32_t)package_len;
    memset(detail->package_sha256, '0', 64);
    detail->package_sha256[64] = '\0';
    os_peak_bytes = os_allocated_bytes;
    CHECK(os_package_install(&os_mock_pal, "/store/apps/demo.onepkg", detail) ==
          OS_ERR_CHECKSUM);
    if (os_peak_bytes > 40u * 1024u)
        fprintf(stderr, "50-app package peak PAL allocations: %lu bytes\n",
                (unsigned long)os_peak_bytes);
    CHECK(os_peak_bytes <= 40u * 1024u);
    peak = os_peak_bytes;
    CHECK(!os_mock_exists("/store/staging/demo"));

    os_sha256_init(&sha);
    os_sha256_update(&sha, os_large_package, package_len);
    os_sha256_final(&sha, digest);
    os_sha256_hex(digest, detail->package_sha256);
    CHECK(os_mock_write("/store/apps/demo", NULL, 0) == OS_OK);
    id = strstr(os_large_manifest, "\"id\":\"demo\"");
    CHECK(id != NULL);
    memcpy(id + strlen("\"id\":\""), "evil", 4);
    CHECK(os_mock_write("/store/apps/demo/manifest.json",
                        (const uint8_t *)os_large_manifest, manifest_len) == OS_OK);
    os_peak_bytes = os_allocated_bytes;
    CHECK(os_package_install(&os_mock_pal, "/store/apps/demo.onepkg", detail) ==
          OS_ERR_ALREADY_EXISTS);
    CHECK(os_peak_bytes <= 40u * 1024u);
    if (os_peak_bytes > peak) peak = os_peak_bytes;
    os_peak_bytes = os_allocated_bytes;
    CHECK(os_package_remove(&os_mock_pal, "demo") == OS_ERR_MANIFEST_INVALID);
    CHECK(os_peak_bytes <= 40u * 1024u);
    if (os_peak_bytes > peak) peak = os_peak_bytes;
    os_fail_read_path = "/store/apps/demo/manifest.json";
    CHECK(os_package_remove(&os_mock_pal, "demo") == OS_ERR_IO);
    os_fail_read_path = NULL;
    memcpy(os_oversized_detail, os_large_manifest, manifest_len);
    memset(os_oversized_detail + manifest_len, ' ', 32u * 1024u + 1 - manifest_len);
    CHECK(os_mock_write("/store/apps/demo/manifest.json",
                        (const uint8_t *)os_oversized_detail, 32u * 1024u) == OS_OK);
    CHECK(os_package_remove(&os_mock_pal, "demo") == OS_ERR_MANIFEST_INVALID);
    CHECK(os_mock_write("/store/apps/demo/manifest.json",
                        (const uint8_t *)os_oversized_detail, 32u * 1024u + 1) == OS_OK);
    CHECK(os_package_remove(&os_mock_pal, "demo") == OS_ERR_LIMIT);
    printf("50-app package peak PAL allocations: %lu bytes\n", (unsigned long)peak);
    return 0;
}

static os_err_t os_launch_error;

static int os_mock_launch(const char *id, void *user)
{
    int *calls = (int *)user;
    if (strcmp(id, "demo")) return OS_ERR_NOT_FOUND;
    (*calls)++;
    return os_launch_error;
}

static os_err_t os_stop_error;

static int os_mock_stop(void *user)
{
    int *calls = (int *)user;
    (*calls) += 10;
    return os_stop_error;
}

typedef struct {
    os_err_t download;
    os_err_t install;
    os_err_t uninstall;
} os_reentrant_result_t;

static bool os_confirm_cancel(const os_app_detail_t *detail, void *user)
{
    (void)detail; (void)user;
    return false;
}

static bool os_confirm_allow(const os_app_detail_t *detail, void *user)
{
    (void)detail; (void)user;
    return true;
}

static bool os_confirm_reentrant(const os_app_detail_t *detail, void *user)
{
    os_reentrant_result_t *result = (os_reentrant_result_t *)user;
    (void)detail;
    result->download = os_download("demo", NULL, NULL);
    result->install = os_install("demo", os_confirm_cancel, NULL, NULL);
    result->uninstall = os_uninstall("demo");
    return false;
}

static int os_test_unsigned(void)
{
    int lifecycle_calls = 0;
    os_config_t config = { .repo_url = "http://offline.invalid", .pal = &os_mock_pal,
                           .allow_unsigned_repo = true, .launch = os_mock_launch,
                           .stop = os_mock_stop, .runtime_user = &lifecycle_calls };
    os_callback_result_t callback = { 0 };
    os_reentrant_result_t reentrant = { 0 };
    os_state_t state;
    os_app_info_t first, second;
    CHECK(os_init(&config) == OS_OK);
    CHECK(os_refresh() == OS_OK);
    CHECK(os_get_state(&state) == OS_OK);
    CHECK(state.app_count == 2);
    CHECK(os_get_app(0, &first) == OS_OK && !strcmp(first.id, "newer"));
    CHECK(os_get_app(1, &second) == OS_OK && !strcmp(second.id, "demo"));
    CHECK(!first.publisher_verified && !second.publisher_verified);
    CHECK(os_get_app(2, &first) == OS_ERR_NOT_FOUND);
    CHECK(os_get_app(0, NULL) == OS_ERR_INVALID_ARG);
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    CHECK(callback.calls == 0);
    os_poll();
    CHECK(callback.calls == 1 && callback.result == OS_OK && !callback.verified);
    os_offline = true;
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    CHECK(callback.calls == 2 && callback.result == OS_OK && !callback.verified);
    CHECK(os_refresh() == OS_ERR_NETWORK);
    CHECK(os_get_state(&state) == OS_OK && state.app_count == 2);
    os_offline = false;
    CHECK(os_install("demo", os_confirm_reentrant, NULL, &reentrant) == OS_ERR_CANCELLED);
    CHECK(reentrant.download == OS_ERR_BUSY && reentrant.install == OS_ERR_BUSY &&
          reentrant.uninstall == OS_ERR_BUSY);
    os_fail_append = true;
    CHECK(os_download("demo", NULL, NULL) == OS_ERR_STORAGE);
    CHECK(os_get_state(&state) == OS_OK && state.download == OS_DOWNLOAD_ERROR);
    CHECK(!os_mock_exists("/store/apps/demo.part"));
    os_fail_append = false;
    CHECK(os_download("demo", NULL, NULL) == OS_OK);
    CHECK(os_get_state(&state) == OS_OK && state.download == OS_DOWNLOAD_DONE);
    CHECK(os_mock_exists("/store/apps/demo.onepkg"));
    CHECK(os_download("../demo", NULL, NULL) == OS_ERR_INVALID_ARG);
    CHECK(os_mock_write("/store/apps/demo/app.lua", (const uint8_t *)"", 0) == OS_OK);
    CHECK(os_launch("demo") == OS_OK && lifecycle_calls == 1);
    os_stop_error = OS_ERR_BUSY;
    CHECK(os_stop() == OS_ERR_BUSY && lifecycle_calls == 11);
    CHECK(os_launch("demo") == OS_ERR_BUSY && lifecycle_calls == 21);
    CHECK(os_uninstall("demo") == OS_ERR_BUSY && lifecycle_calls == 31);
    CHECK(os_mock_exists("/store/apps/demo/app.lua"));
    CHECK(os_install("demo", os_confirm_allow, NULL, NULL) == OS_ERR_BUSY &&
          lifecycle_calls == 41);
    CHECK(os_mock_exists("/store/apps/demo/app.lua"));
    CHECK(os_deinit() == OS_ERR_BUSY && lifecycle_calls == 51);
    CHECK(os_get_state(&state) == OS_OK);
    os_stop_error = OS_OK;
    CHECK(os_stop() == OS_OK && lifecycle_calls == 61);
    CHECK(os_stop() == OS_OK && lifecycle_calls == 61);
    os_launch_error = OS_ERR_BUSY;
    CHECK(os_launch("demo") == OS_ERR_BUSY && lifecycle_calls == 62);
    os_stop_error = OS_ERR_BUSY;
    CHECK(os_uninstall("demo") == OS_ERR_BUSY && lifecycle_calls == 72);
    CHECK(os_mock_exists("/store/apps/demo/app.lua"));
    os_stop_error = OS_OK;
    CHECK(os_stop() == OS_OK && lifecycle_calls == 82);
    os_launch_error = OS_OK;
    CHECK(os_launch("demo") == OS_OK && lifecycle_calls == 83);
    CHECK(os_deinit() == OS_OK && lifecycle_calls == 93);
    CHECK(os_allocations == 0);
    return 0;
}

static int os_test_signed(void)
{
    uint8_t key[32] = { 1 };
    os_config_t config = { .repo_url = "https://offline.invalid", .pal = &os_mock_pal,
                           .repo_public_key = key };
    os_callback_result_t callback = { 0 };
    os_state_t state;
    os_app_info_t app;
    memset(os_files, 0, sizeof(os_files));
    os_valid_signature = false;
    CHECK(os_init(&config) == OS_OK);
    CHECK(os_refresh() == OS_ERR_SIGNATURE);
    CHECK(os_get_state(&state) == OS_OK && state.app_count == 0);
    os_valid_signature = true;
    CHECK(os_refresh() == OS_OK);
    CHECK(os_get_state(&state) == OS_OK && state.app_count == 2);
    CHECK(os_get_app(0, &app) == OS_OK && app.publisher_verified);
    os_tamper_after_verify = true;
    CHECK(os_refresh() == OS_ERR_CHECKSUM);
    os_tamper_after_verify = false;
    CHECK(os_get_app(0, &app) == OS_OK && !strcmp(app.name, "Newer"));
    {
        os_mock_file_t *file = os_mock_file("/store/cache/index-0.bin", false);
        CHECK(file != NULL && file->len >= sizeof(app));
        file->data[0] ^= 1;
        CHECK(os_get_app(1, &app) == OS_ERR_CHECKSUM);
        CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_ERR_CHECKSUM);
        file->data[0] ^= 1;
    }
    os_fail_append = true;
    CHECK(os_refresh() == OS_ERR_STORAGE);
    os_fail_append = false;
    CHECK(os_get_app(0, &app) == OS_OK && !strcmp(app.name, "Newer"));
    os_tamper_detail_after_verify = true;
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    os_poll();
    CHECK(callback.calls == 1 && callback.result == OS_ERR_CHECKSUM && !callback.verified);
    CHECK(!os_mock_exists("/store/cache/detail/demo.json"));
    CHECK(!os_mock_exists("/store/cache/detail.tmp"));
    os_tamper_detail_after_verify = false;
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    os_poll();
    CHECK(callback.calls == 2 && callback.result == OS_OK && callback.verified);
    os_offline = true;
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    CHECK(callback.calls == 3 && callback.result == OS_OK && callback.verified);
    os_tamper_detail_after_verify = true;
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    os_poll();
    CHECK(callback.calls == 4 && callback.result == OS_ERR_NETWORK && !callback.verified);
    os_tamper_detail_after_verify = false;
    CHECK(os_mock_write("/store/cache/detail/demo.json", (const uint8_t *)os_detail,
                        strlen(os_detail)) == OS_OK);
    {
        os_mock_file_t *signature = os_mock_file("/store/cache/detail/demo.json.sig", false);
        CHECK(signature != NULL && signature->len == 64);
        signature->data[signature->len++] = 0;
        CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
        os_poll();
        CHECK(callback.calls == 5 && callback.result == OS_ERR_NETWORK && !callback.verified);
        signature->len--;
    }
    os_offline = false;
    CHECK(os_mock_delete("/store/cache/detail/demo.json") == OS_OK);
    os_fail_open_path = "/store/cache/detail.tmp";
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    os_poll();
    CHECK(callback.calls == 6 && callback.result == OS_ERR_NO_MEMORY);
    CHECK(!os_mock_exists("/store/cache/detail.tmp"));
    os_fail_open_path = NULL;
    os_fail_read_path = "/store/cache/detail.tmp";
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    os_poll();
    CHECK(callback.calls == 7 && callback.result == OS_ERR_IO);
    CHECK(!os_mock_exists("/store/cache/detail.tmp"));
    os_fail_read_path = NULL;
    memcpy(os_oversized_detail, os_detail, strlen(os_detail));
    memset(os_oversized_detail + strlen(os_detail), ' ',
           32u * 1024u + 1 - strlen(os_detail));
    os_oversized_detail[32u * 1024u] = '\0';
    os_detail_response = os_oversized_detail;
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    os_poll();
    CHECK(callback.calls == 8 && callback.result == OS_OK && callback.verified);
    CHECK(os_mock_delete("/store/cache/detail/demo.json") == OS_OK);
    os_oversized_detail[32u * 1024u] = ' ';
    os_oversized_detail[sizeof(os_oversized_detail) - 1] = '\0';
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    os_poll();
    CHECK(callback.calls == 9 && callback.result == OS_ERR_LIMIT);
    CHECK(!os_mock_exists("/store/cache/detail.tmp"));
    os_detail_response = os_detail;
    CHECK(os_deinit() == OS_OK);
    CHECK(os_allocations == 0);
    return 0;
}

static int os_test_fifty_app_memory(void)
{
    uint8_t key[32] = { 1 };
    os_config_t config = { .repo_url = "https://offline.invalid", .pal = &os_mock_pal,
                           .repo_public_key = key };
    os_state_t state;
    os_app_info_t app;
    os_callback_result_t callback = { 0 };
    os_app_detail_t *detail;
    size_t used, i;
    int written;
    memset(os_files, 0, sizeof(os_files));
    written = snprintf(os_large_index, sizeof(os_large_index),
                       "{\"generated\":1,\"categories\":[\"tools\"],\"future\":\"");
    CHECK(written > 0 && (size_t)written < sizeof(os_large_index));
    used = (size_t)written;
    CHECK(used + 60000 < sizeof(os_large_index));
    memset(os_large_index + used, 'x', 60000);
    used += 60000;
    written = snprintf(os_large_index + used, sizeof(os_large_index) - used,
                       "\",\"apps\":[");
    CHECK(written > 0 && (size_t)written < sizeof(os_large_index) - used);
    used += (size_t)written;
    for (i = 0; i < OS_MAX_APPS; i++) {
        char id[OS_ID_SIZE];
        if (i == 0) strcpy(id, "demo");
        else snprintf(id, sizeof(id), "app%02lu", (unsigned long)i);
        written = snprintf(os_large_index + used, sizeof(os_large_index) - used,
            "%s{\"id\":\"%s\",\"name\":\"App %lu\",\"version\":\"1.0.0\","
            "\"build\":1,\"category\":\"tools\",\"type\":\"app\",\"summary\":\"Test\","
            "\"size\":4,\"icon\":\"icons/x.bin\",\"publisher\":{\"id\":\"pub\","
            "\"verified\":true},\"updated\":%lu,\"detail\":\"apps/x/detail.json\"}",
            i ? "," : "", id, (unsigned long)i, (unsigned long)i);
        CHECK(written > 0 && (size_t)written < sizeof(os_large_index) - used);
        used += (size_t)written;
    }
    CHECK(used + 3 <= sizeof(os_large_index));
    memcpy(os_large_index + used, "]}", 3);
    os_index_response = os_large_index;
    os_peak_bytes = 0;
    os_valid_signature = true;
    CHECK(os_init(&config) == OS_OK);
    CHECK(os_refresh() == OS_OK);
    CHECK(os_get_state(&state) == OS_OK && state.app_count == OS_MAX_APPS);
    for (i = 0; i < OS_MAX_APPS; i++) {
        char expected[OS_ID_SIZE];
        size_t ordinal = OS_MAX_APPS - i - 1;
        if (ordinal == 0) strcpy(expected, "demo");
        else snprintf(expected, sizeof(expected), "app%02lu", (unsigned long)ordinal);
        CHECK(os_get_app(i, &app) == OS_OK && !strcmp(app.id, expected));
        CHECK(app.publisher_verified);
    }
    CHECK(os_refresh() == OS_OK);
    if (os_peak_bytes > 40u * 1024u)
        fprintf(stderr, "50-app core peak allocations: %lu bytes\n", (unsigned long)os_peak_bytes);
    CHECK(os_peak_bytes <= 40u * 1024u);
    printf("50-app index peak PAL allocations: %lu bytes\n", (unsigned long)os_peak_bytes);

    used = strlen(os_detail) - 1;
    CHECK(used + 28000 + 16 < sizeof(os_large_detail));
    memcpy(os_large_detail, os_detail, used);
    memcpy(os_large_detail + used, ",\"future\":\"", 11);
    used += 11;
    memset(os_large_detail + used, 'y', 28000);
    used += 28000;
    memcpy(os_large_detail + used, "\"}", 3);
    os_detail_response = os_large_detail;
    detail = (os_app_detail_t *)os_mock_alloc(sizeof(*detail));
    CHECK(detail != NULL);
    callback.copy = detail;
    os_peak_bytes = os_allocated_bytes;
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    os_poll();
    CHECK(callback.calls == 1 && callback.result == OS_OK && callback.verified);
    if (os_peak_bytes > 40u * 1024u)
        fprintf(stderr, "50-app detail peak allocations: %lu bytes\n", (unsigned long)os_peak_bytes);
    CHECK(os_peak_bytes <= 40u * 1024u);
    printf("50-app network detail peak PAL allocations: %lu bytes\n",
           (unsigned long)os_peak_bytes);
    os_peak_bytes = os_allocated_bytes;
    os_offline = true;
    CHECK(os_get_app_detail("demo", os_detail_callback, &callback) == OS_OK);
    CHECK(callback.calls == 2 && callback.result == OS_OK && callback.verified);
    CHECK(os_peak_bytes <= 40u * 1024u);
    printf("50-app cached detail peak PAL allocations: %lu bytes\n",
           (unsigned long)os_peak_bytes);
    os_offline = false;
    CHECK(os_test_package_memory(detail) == 0);
    os_mock_free(detail);
    CHECK(os_deinit() == OS_OK);
    os_index_response = os_index;
    os_detail_response = os_detail;
    CHECK(os_allocations == 0 && os_allocated_bytes == 0);
    return 0;
}

int main(void)
{
    if (os_test_unsigned() || os_test_signed() || os_test_power_loss_recovery() ||
        os_test_dependency_install() || os_test_fifty_app_memory()) return 1;
    return 0;
}
