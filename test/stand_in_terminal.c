#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "spisor/definition.h"
#include "stand_in_terminal.h"
#include "terminal/pages.h"

/**
 * @file
 * `terminal.pages.0` without a terminal: it presses the keys of `pages.keys`, a line `<row> <key>` for each, and then Esc
 * until the pages are left. `pages.log` tells each page with the ids of its rows. With `pages.refuses` it does not open.
 *
 * @implNote It is loaded beside the loader, which has an allocator and a cJSON of its own, so it shares no code with it.
 */

#define SIGNALS_VARIABLE "FAKE_APPLICATION_SIGNALS"
#define MOST_PAGES 8
#define NAME_SIZE 128

struct terminal_opened {
    const terminal_program *program;
    terminal_writer writer;
    char pages[MOST_PAGES][NAME_SIZE];
    int depth;
    int is_asked;
    uint32_t code;
    FILE *log;
};

static terminal_opened only;

static FILE *signal_file(const char *name, const char *mode) {
    char path[2048];
    const char *folder = getenv(SIGNALS_VARIABLE);
    snprintf(path, sizeof path, "%s/%s", folder == NULL ? "no-signals" : folder, name);
    return fopen(path, mode);
}

static spisor_status changed(void *context) {
    (void)context;
    return SPISOR_OK;
}

static spisor_status go(void *context, const char *page) {
    (void)context;
    snprintf(only.pages[only.depth < MOST_PAGES ? only.depth++ : MOST_PAGES - 1], NAME_SIZE, "%s", page);
    return SPISOR_OK;
}

static spisor_status back(void *context) {
    (void)context;
    only.depth--;
    return only.program->left(only.program->context, only.pages[only.depth]);
}

static spisor_status hand_over(void *context) {
    (void)context;
    return SPISOR_OK;
}

static spisor_status take_text(void *context, const char *text) {
    (void)context, (void)text;
    return SPISOR_OK;
}

static spisor_status await_key(void *context, const char *words) {
    (void)context, (void)words;
    return SPISOR_OK;
}

static spisor_status take_two(void *context, const char *one, const char *other) {
    (void)context, (void)one, (void)other;
    return SPISOR_OK;
}

static spisor_status take_text_in_role(void *context, const char *text, uint32_t role) {
    (void)context, (void)text, (void)role;
    return SPISOR_OK;
}

static spisor_status column(void *context, const terminal_column *told) {
    (void)context, (void)told;
    return SPISOR_OK;
}

static spisor_status row(void *context, const terminal_row *told) {
    (void)context;
    if (told->id != NULL) {
        fprintf(only.log, " %s", told->id);
    }
    return SPISOR_OK;
}

static spisor_status open_only(void *context, const terminal_options *options, const terminal_program *program,
                               terminal_opened **terminal, const terminal_writer **writer, spisor_refusal *refusal) {
    FILE *refuses = signal_file("pages.refuses", "rb");
    (void)context;
    if (refuses != NULL) {
        fclose(refuses);
        refusal->detail = "the terminal is of no kind that can be drawn on";
        refusal->fix = "use another terminal";
        return SPISOR_REFUSED;
    }
    memset(&only, 0, sizeof only);
    only.program = program;
    only.log = signal_file("pages.log", "wb");
    only.writer = (terminal_writer){.size = sizeof only.writer, .context = &only, .changed = changed, .go = go, .back = back,
                                    .hand_over = hand_over, .await_key = await_key, .title = take_two, .text = take_text_in_role, .heading = take_text,
                                    .column = column, .row = row, .search = take_text, .status = take_text_in_role,
                                    .key = take_two, .stand = take_text};
    go(&only, options->page);
    *terminal = &only;
    *writer = &only.writer;
    return only.log == NULL ? SPISOR_REFUSED : SPISOR_OK;
}

static spisor_status tell(void) {
    const char *page = only.pages[only.depth - 1];
    fprintf(only.log, "%s:", page);
    spisor_status status = only.program->tell(only.program->context, page);
    fprintf(only.log, "\n");
    return status;
}

/** Presses the next key of keys, or Esc behind the last. */
static spisor_status press(FILE *keys) {
    char row_id[NAME_SIZE];
    char key[NAME_SIZE];
    if (keys == NULL || fscanf(keys, "%127s %127s", row_id, key) != 2) {
        return back(&only);
    }
    return only.program->chosen(only.program->context, only.pages[only.depth - 1], row_id, key);
}

static spisor_status run(void *context, terminal_opened *terminal, terminal_ending *ending, spisor_refusal *refusal) {
    FILE *keys = signal_file("pages.keys", "rb");
    spisor_status status = SPISOR_OK;
    (void)context, (void)terminal, (void)refusal;
    while (status == SPISOR_OK && only.depth > 0 && !only.is_asked) {
        status = tell();
        status = status == SPISOR_OK ? press(keys) : status;
    }
    ending->reason = only.is_asked ? TERMINAL_REASON_ASKED : TERMINAL_REASON_LEFT;
    ending->code = only.code;
    if (keys != NULL) {
        fclose(keys);
    }
    return status;
}

static spisor_status leave(void *context, terminal_opened *terminal, uint32_t code) {
    (void)context, (void)terminal;
    only.is_asked = 1;
    only.code = code;
    return SPISOR_OK;
}

static void close_only(void *context, terminal_opened *terminal) {
    (void)context, (void)terminal;
    fprintf(only.log, "closed\n");
    fclose(only.log);
}

static void release_refusal(void *context, spisor_refusal *refusal) {
    (void)context;
    refusal->detail = NULL;
    refusal->fix = NULL;
}

static const terminal_pages TABLE = {sizeof(terminal_pages), NULL, open_only, run, leave, close_only, release_refusal};

const void *terminal_pages_table(void) {
    return &TABLE;
}
