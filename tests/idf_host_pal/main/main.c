#include "os_lua_rt.h"

static __thread void *context;

static void *host_context_get(void)
{
    return context;
}

static int host_context_set(void *value)
{
    context = value;
    return OS_OK;
}

static const os_pal_t host_pal = {
    .thread_context_get = host_context_get,
    .thread_context_set = host_context_set
};

const os_pal_t *os_pal_default(void)
{
    return &host_pal;
}

void app_main(void)
{
    os_lua_rt_t *runtime = os_rt_create(&host_pal, NULL, 0);
    if (runtime != NULL) {
        (void)os_rt_configure_native(runtime, NULL, false, 0);
        (void)os_rt_start(runtime, "demo");
        (void)os_rt_destroy(runtime);
    }
}
