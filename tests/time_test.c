#include "os_time.h"

#include <stdio.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); return 1; \
} } while (0)

int main(void)
{
    CHECK(!os_time_plausible((time_t)0));
    CHECK(!os_time_plausible(OS_TIME_MIN_VALID - 1));
    CHECK(os_time_plausible(OS_TIME_MIN_VALID));
    CHECK(os_time_plausible((time_t)1767225600));
    printf("time threshold checks passed\n");
    return 0;
}
