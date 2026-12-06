#ifndef TESTS_LOCAL_REPO_H
#define TESTS_LOCAL_REPO_H

#include "os_store.h"

#include <SDL.h>
#include <stdio.h>
#include <string.h>

#define OS_TEST_LOCAL_REPO_URL "http://offline.invalid"

static const char *os_test_local_repo_root;
static uint32_t os_test_local_repo_detail_delay_ms;

static void os_test_local_repo_set_root(const char *root)
{
    os_test_local_repo_root = root;
}

static inline void os_test_local_repo_set_detail_delay(uint32_t delay_ms)
{
    os_test_local_repo_detail_delay_ms = delay_ms;
}

static int os_test_local_repo_http_get(const char *url, http_resp_cb callback, void *user)
{
    static const char prefix[] = OS_TEST_LOCAL_REPO_URL;
    uint8_t buffer[4096];
    char path[OS_PATH_SIZE * 2];
    const char *relative;
    const char *component;
    FILE *file;
    long file_size;
    int result = OS_OK;
    int path_length;
    size_t count;
    if (url == NULL || callback == NULL || os_test_local_repo_root == NULL ||
        strncmp(url, prefix, sizeof(prefix) - 1) != 0)
        return OS_ERR_NETWORK;
    relative = url + sizeof(prefix) - 1;
    if (relative[0] != '/') return OS_ERR_NETWORK;
    component = relative + 1;
    while (*component != '\0') {
        const char *end = strchr(component, '/');
        size_t component_len = end != NULL ? (size_t)(end - component) : strlen(component);
        if (component_len == 2 && component[0] == '.' && component[1] == '.')
            return OS_ERR_PERMISSION;
        if (end == NULL) break;
        component = end + 1;
    }
    path_length = snprintf(path, sizeof(path), "%s%s",
                           os_test_local_repo_root, relative);
    if (path_length < 0 || path_length >= (int)sizeof(path))
        return OS_ERR_LIMIT;
    if (os_test_local_repo_detail_delay_ms != 0 &&
        strstr(relative, "/detail.json") != NULL)
        SDL_Delay(os_test_local_repo_detail_delay_ms);
    file = fopen(path, "rb");
    if (file == NULL) return OS_ERR_NOT_FOUND;
    if (fseek(file, 0, SEEK_END) != 0 || (file_size = ftell(file)) < 0 ||
        fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return OS_ERR_IO;
    }
    while ((count = fread(buffer, 1, sizeof(buffer), file)) != 0) {
        result = callback(buffer, count, (size_t)file_size, user);
        if (result != OS_OK) break;
    }
    if (ferror(file) && result == OS_OK) result = OS_ERR_IO;
    if (fclose(file) != 0 && result == OS_OK) result = OS_ERR_IO;
    return result;
}

#endif
