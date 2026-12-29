#ifndef OPEN_PAGES_H
#define OPEN_PAGES_H

#include "program/program.h"

/**
 * Shows page, one of `oc`'s own or of "shared_pages.h", in this terminal until the user leaves it or a signal ends it; the
 * exit code, that of unseen where nobody would see a page.
 */
int opencode_show_page(spisor_program *program, const char *page, int (*unseen)(spisor_program *program));

#endif
