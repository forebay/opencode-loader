#ifndef LEFT_WRITE_H
#define LEFT_WRITE_H

/** @file What a write of the settings leaves beside them when its program is ended meanwhile. */

#include "config_files.h"

#if defined(_WIN32)
#include <process.h>
#define current_process _getpid
#else
#include <unistd.h>
#define current_process getpid
#endif

/** An id no system gives. */
#define ENDED_PROCESS 0x7ffffffdUL

/** Leaves one beside the file called base, begun by process, and puts its name in name. */
static inline void leave_write(char *name, size_t size, const char *base, unsigned long process) {
    CHECK((size_t)snprintf(name, size, "%s.%08lx%08lx.tmp", base, process, 7UL) < size);
    write_file(name, "{\"key\": \"");
}

#endif
