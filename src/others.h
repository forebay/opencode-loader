#ifndef OTHERS_H
#define OTHERS_H

#include "spisor/file.h"

/**
 * Whether home holds anything but what this loader has there itself, its settings and its entry, which stay or come
 * without an OpenCode: PRESENT, also when a folder cannot be read, MISSING or OUT_OF_MEMORY.
 */
spisor_file_presence opencode_find_others(const char *home);

#endif
