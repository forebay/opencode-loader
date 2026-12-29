#include "open_pages.h"

#include "cli/output.h"
#include "cli/words.h"
#include "find_command.h"
#include "home.h"
#include "models_page.h"
#include "opencode.h"
#include "opencode_models_page.h"
#include "program/pages.h"
#include "shared_pages.h"
#include "sign_ins_page.h"
#include "spisor/allocation.h"

/** One time the pages are open: those every loader has, and `oc`'s own. */
typedef struct pages_run {
    shared_pages shared;
    models_page models;
    opencode_models_page offered;
    sign_ins_page sign_ins;
    opencode_command opencode;
    char *home;
} pages_run;

static const terminal_program *prepare(void *context, cJSON **refusal) {
    pages_run *run = context;
    spisor_program *program = run->shared.loader;
    *refusal = NULL;
    const runtime_config_definition *config = spisor_program_service(program, "config", 1, refusal);
    const terminal_program *told = config == NULL ? NULL : shared_pages_prepare(&run->shared, refusal);
    if (told != NULL) {
        run->home = spisor_program_find_home(program, OPENCODE_HOME_PLACES, OPENCODE_HOME_PLACE_COUNT, refusal);
        models_page_start(&run->models, &run->shared, config, run->home);
        run->shared.chooser = &run->models.chooser;
    }
    int is_found = run->home != NULL && opencode_find_command(program, &run->opencode, refusal);
    opencode_models_page_start(&run->offered, &run->models, run->opencode.path, run->shared.environment);
    sign_ins_page_start(&run->sign_ins, run->opencode.path, run->shared.environment);
    return is_found ? told : NULL;
}

static int open_in(void *context, const terminal_writer *writer, cJSON **refusal) {
    pages_run *run = context;
    run->models.writer = writer;
    run->offered.writer = writer;
    run->sign_ins.writer = writer;
    return shared_pages_open(&run->shared, writer, refusal) &&
           spisor_program_add_page_part(&run->shared.table, (spisor_program_page_part){MODELS_PAGE, &run->models.program}) &&
           spisor_program_add_page_part(&run->shared.table,
                                        (spisor_program_page_part){OPENCODE_MODELS_PAGE, &run->offered.program}) &&
           spisor_program_add_page_part(&run->shared.table, (spisor_program_page_part){SIGN_INS_PAGE, &run->sign_ins.program});
}

static void end_run(void *context, int is_signalled) {
    pages_run *run = context;
    shared_pages_close(&run->shared, is_signalled);
    models_page_end(&run->models);
    opencode_models_page_end(&run->offered);
    sign_ins_page_end(&run->sign_ins);
    opencode_free_command(&run->opencode);
    spisor_memory_release(run->home);
}

int opencode_show_page(spisor_program *program, const char *page) {
    pages_run run = {.shared = {.loader = program}};
    const spisor_program_shown_pages shown = {LOADER_COMMAND, page, &run, prepare, open_in, end_run};
    spisor_program_pages_ending ending;
    cJSON *refusal = NULL;
    spisor_program_pages_outcome outcome = spisor_program_show_pages(program, &shown, &ending, &refusal);
    return outcome == SPISOR_PROGRAM_PAGES_SHOWN    ? ending.code
           : outcome == SPISOR_PROGRAM_PAGES_FAILED ? cli_refuse_printably(refusal)
                                                    : cli_misuse("loader shows pages, which needs a terminal that can be "
                                                                 "drawn on and a library that draws");
}
