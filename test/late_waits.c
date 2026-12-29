#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#undef spisor_program_wait_for_asker
#include "program/asker.h"

#include <stdlib.h>

#include "pause.h"

int wait_late_for_asker(spisor_program_asker *asker, unsigned milliseconds);

/**
 * spisor_program_wait_for_asker on a system that wakes who waits later than asked, by as many milliseconds as WAKES_LATE_BY
 * says.
 */
int wait_late_for_asker(spisor_program_asker *asker, unsigned milliseconds) {
    const char *late = getenv("WAKES_LATE_BY");
    int is_over = spisor_program_wait_for_asker(asker, milliseconds);
    if (!is_over && late != NULL) {
        runtime_pause_milliseconds(strtol(late, NULL, 10));
    }
    return is_over;
}
