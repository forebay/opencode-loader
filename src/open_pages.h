#ifndef OPEN_PAGES_H
#define OPEN_PAGES_H

#include "program/program.h"

/** Starts OpenCode with the count words; the exit code. */
typedef int (*opencode_starter)(spisor_program *program, int count, const char *const *words);

/**
 * Shows page, one of `oc`'s own or of "shared_pages.h", in this terminal until the user leaves it, has OpenCode start from it
 * or a signal ends it; the exit code, that of start where OpenCode started and that of unseen where nobody would see a page.
 */
int opencode_show_page(spisor_program *program, const char *page, opencode_starter start,
                       int (*unseen)(spisor_program *program));

#endif
