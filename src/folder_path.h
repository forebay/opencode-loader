#ifndef FOLDER_PATH_H
#define FOLDER_PATH_H

#include "spisor/path.h"

#if defined(_WIN32)
#define IS_WINDOWS 1
#else
#define IS_WINDOWS 0
#endif

/** The path of name in folder, freed with spisor_memory_release; NULL when memory runs out. */
static inline char *path_in(const char *folder, const char *name) {
    const char *segments[2] = {folder, name};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

#endif
