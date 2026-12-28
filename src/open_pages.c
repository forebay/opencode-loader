#include "open_pages.h"

#include <string.h>

#include "cli/output.h"
#include "cli/terminal_question.h"
#include "cli/words.h"
#include "service_refusal.h"
#include "shared_pages.h"
#include "spisor/definition.h"
#include "terminal/pages.h"

#define DRAWING_REVISION 1
#define SIGNAL_CODE 128

static int is_drawable(const cJSON *environment) {
    const char *kind = spisor_program_variable(environment, "TERM");
    return cli_terminal_attached() && (kind == NULL || strcmp(kind, "dumb") != 0);
}

static int refuse_unseen(void) {
    return cli_misuse("loader shows pages, which needs a terminal that can be drawn on and a library that draws");
}

/** Runs the opened terminal to its end; 0 with *refusal set. */
static int run_terminal(const terminal_pages *drawing, terminal_opened *terminal, int *code, cJSON **refusal) {
    terminal_ending ending = SPISOR_INIT(terminal_ending);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = drawing->run(drawing->context, terminal, &ending, &why);
    *refusal = status == SPISOR_OK ? NULL : service_refusal(status, &why);
    drawing->release_refusal(drawing->context, &why);
    *code = ending.reason == TERMINAL_REASON_SIGNAL ? SIGNAL_CODE + (int)ending.signal : (int)ending.code;
    return status == SPISOR_OK;
}

/** Opens the terminal at page and runs it, the pages being found; 0 with *refusal set. */
static int show(const terminal_pages *drawing, shared_pages *pages, const char *page, int *code, cJSON **refusal) {
    terminal_options options = SPISOR_INIT(terminal_options);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    const terminal_writer *writer = NULL;
    terminal_opened *terminal = NULL;
    options.name = "oc";
    options.page = page;
    spisor_status status = drawing->open(drawing->context, &options, &pages->program, &terminal, &writer, &why);
    *refusal = status == SPISOR_OK ? NULL : service_refusal(status, &why);
    drawing->release_refusal(drawing->context, &why);
    if (status != SPISOR_OK) {
        return 0;
    }
    int is_shown = shared_pages_open(pages, writer, refusal) && run_terminal(drawing, terminal, code, refusal);
    shared_pages_close(pages);
    drawing->close(drawing->context, terminal);
    return is_shown;
}

int opencode_show_page(spisor_program *program, const char *page) {
    shared_pages pages;
    cJSON *refusal = NULL;
    int code = 0;
    if (!is_drawable(spisor_program_environment(program))) {
        return refuse_unseen();
    }
    const terminal_pages *drawing = spisor_program_pages(program, "terminal.pages.0", DRAWING_REVISION, &refusal);
    if (drawing == NULL && refusal == NULL) {
        return refuse_unseen();
    }
    int is_shown = drawing != NULL && shared_pages_find(&pages, program, &refusal) && show(drawing, &pages, page, &code, &refusal);
    return is_shown ? code : cli_refuse_printably(refusal);
}
