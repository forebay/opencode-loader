#ifndef CLOCK_H
#define CLOCK_H

#include <stdint.h>
#include <time.h>

/** Milliseconds since 1970. */
static inline int64_t now_milliseconds(void) {
    struct timespec now;
    timespec_get(&now, TIME_UTC);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

#endif
