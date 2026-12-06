#ifndef OS_TIME_H
#define OS_TIME_H

#include <time.h>

/* Earliest wall-clock instant accepted for certificate validation (2020-01-01).
   A device that boots without a network time source reports 1970 and would
   reject every certificate, so HTTPS is refused until this threshold is passed. */
#define OS_TIME_MIN_VALID ((time_t)1577836800)

static inline int os_time_plausible(time_t value)
{
    return value >= OS_TIME_MIN_VALID;
}

#endif
