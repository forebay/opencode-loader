#include "open_pages.h"

#include "cli/output.h"
#include "cli/words.h"
#include "opencode.h"
#include "program/pages.h"
#include "shared_pages.h"

int opencode_show_page(spisor_program *program, const char *page) {
    shared_pages pages = {.loader = program};
    const spisor_program_shown_pages shown = {LOADER_COMMAND, page, &pages,
                                              shared_pages_prepare, shared_pages_open, shared_pages_close};
    spisor_program_pages_ending ending;
    cJSON *refusal = NULL;
    spisor_program_pages_outcome outcome = spisor_program_show_pages(program, &shown, &ending, &refusal);
    return outcome == SPISOR_PROGRAM_PAGES_SHOWN    ? ending.code
           : outcome == SPISOR_PROGRAM_PAGES_FAILED ? cli_refuse_printably(refusal)
                                                    : cli_misuse("loader shows pages, which needs a terminal that can be "
                                                                 "drawn on and a library that draws");
}
