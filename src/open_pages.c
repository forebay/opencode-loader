#include "open_pages.h"

#include "cli/output.h"
#include "cli/words.h"
#include "clock.h"
#include "find_command.h"
#include "home.h"
#include "home_page.h"
#include "models_page.h"
#include "opencode.h"
#include "opencode_models_page.h"
#include "program/pages.h"
#include "sessions_page.h"
#include "shared_pages.h"
#include "sign_ins_page.h"
#include "spisor/allocation.h"
#include "start_page.h"

/** How long the changes that run may still take together once the pages are closed. */
#define CHANGE_PATIENCE_MILLISECONDS 60000

/** One time the pages are open: those every loader has, and `oc`'s own. */
typedef struct pages_run {
    shared_pages shared;
    home_page first;
    start_page start;
    models_page models;
    opencode_models_page offered;
    sign_ins_page sign_ins;
    sessions_page sessions;
    opencode_command opencode;
    char *home;
    start_wish wish;
} pages_run;

static int is_changing(void *context) {
    const pages_run *run = context;
    return sessions_page_is_changing(&run->sessions) || sign_ins_page_is_changing(&run->sign_ins);
}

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
    sessions_page_start(&run->sessions, &run->wish, run->opencode.path, run->shared.environment);
    start_page_start(&run->start, &run->models, &run->wish, run->opencode.path, run->shared.environment);
    home_page_start(&run->first, &run->wish, run->opencode.path, run->shared.environment, run->home);
    run->first.is_changing = is_changing;
    run->first.changing = run;
    return is_found ? told : NULL;
}

static int open_in(void *context, const terminal_writer *writer, cJSON **refusal) {
    pages_run *run = context;
    run->models.writer = writer;
    run->offered.writer = writer;
    run->sign_ins.writer = writer;
    run->sessions.writer = writer;
    run->start.writer = writer;
    run->first.writer = writer;
    return shared_pages_open(&run->shared, writer, refusal) &&
           spisor_program_add_page_part(&run->shared.table, (spisor_program_page_part){MODELS_PAGE, &run->models.program}) &&
           spisor_program_add_page_part(&run->shared.table,
                                        (spisor_program_page_part){OPENCODE_MODELS_PAGE, &run->offered.program}) &&
           spisor_program_add_page_part(&run->shared.table, (spisor_program_page_part){SIGN_INS_PAGE, &run->sign_ins.program}) &&
           spisor_program_add_page_part(&run->shared.table, (spisor_program_page_part){SESSIONS_PAGE, &run->sessions.program}) &&
           spisor_program_add_page_part(&run->shared.table, (spisor_program_page_part){START_PAGE, &run->start.program}) &&
           spisor_program_add_page_part(&run->shared.table, (spisor_program_page_part){HOME_PAGE, &run->first.program});
}

/** What is left of the patience the changes share, until being its end; never more than all, however the clock is set. */
static unsigned patience_until(int64_t until) {
    int64_t left = until - now_milliseconds();
    return left <= 0 ? 0 : left < CHANGE_PATIENCE_MILLISECONDS ? (unsigned)left : CHANGE_PATIENCE_MILLISECONDS;
}

static void end_run(void *context, int is_signalled) {
    pages_run *run = context;
    int64_t until = now_milliseconds() + (is_signalled ? 0 : CHANGE_PATIENCE_MILLISECONDS);
    shared_pages_close(&run->shared, is_signalled);
    models_page_end(&run->models);
    opencode_models_page_end(&run->offered);
    sign_ins_page_end(&run->sign_ins, patience_until(until));
    sessions_page_end(&run->sessions, patience_until(until));
    start_page_end(&run->start);
    home_page_end(&run->first);
    opencode_free_command(&run->opencode);
    spisor_memory_release(run->home);
}

static void leave_pages(void *context) {
    spisor_program_leave_pages(context, 0);
}

/** Starts OpenCode as words say, which are freed; the exit code. */
static int start_wished(spisor_program *program, opencode_starter start, cJSON *words) {
    const cJSON *word;
    size_t count = 0;
    const char **texts = spisor_memory_allocate_zeroed((size_t)cJSON_GetArraySize(words) + 1, sizeof *texts);
    cJSON_ArrayForEach(word, words) {
        if (texts != NULL) {
            texts[count++] = word->valuestring;
        }
    }
    int code = texts == NULL ? cli_refuse(NULL) : start(program, (int)count, texts);
    spisor_memory_release((void *)texts);
    cJSON_Delete(words);
    return code;
}

int opencode_show_page(spisor_program *program, const char *page, opencode_starter start,
                       int (*unseen)(spisor_program *program)) {
    pages_run run = {.shared = {.loader = program}, .wish = {leave_pages, program, NULL}};
    const spisor_program_shown_pages shown = {LOADER_COMMAND, page, &run, prepare, open_in, end_run};
    spisor_program_pages_ending ending;
    cJSON *refusal = NULL;
    spisor_program_pages_outcome outcome = spisor_program_show_pages(program, &shown, &ending, &refusal);
    if (outcome == SPISOR_PROGRAM_PAGES_SHOWN && ending.is_asked && run.wish.words != NULL) {
        return start_wished(program, start, run.wish.words);
    }
    cJSON_Delete(run.wish.words);
    return outcome == SPISOR_PROGRAM_PAGES_SHOWN    ? ending.code
           : outcome == SPISOR_PROGRAM_PAGES_FAILED ? cli_refuse_printably(refusal)
                                                    : unseen(program);
}
