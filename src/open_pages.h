#ifndef OPEN_PAGES_H
#define OPEN_PAGES_H

#include "program/program.h"

/**
 * Shows page, MODELS_PAGE or one of "shared_pages.h", in this terminal until the user leaves it or a signal ends it; the
 * exit code. Where no page can be shown it says why.
 */
int opencode_show_page(spisor_program *program, const char *page);

#endif
