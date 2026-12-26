#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "layers.h"

#include <stdio.h>
#include <stdlib.h>

#include "cli/refusal.h"
#include "folder_path.h"
#include "pause.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

/**
 * @file
 * Layers of no provider, for the test of the keeper. What they do stands in files of `<state>/stand-in`: how they open
 * in `opens`, `wait` or `refuse`; what serves in `serving`; and in `leaving` how many milliseconds they take to leave.
 * They write what was asked of them into `asked`.
 */

#define STEP_MILLISECONDS 20

struct opencode_layers {
    char *folder;
    opencode_stop_question asks_to_stop;
    void *context;
};

static void note(const opencode_layers *layers, const char *text) {
    char *path = path_in(layers->folder, "asked");
    FILE *file = fopen(path, "ab");
    if (file != NULL) {
        fprintf(file, "%s\n", text);
        fclose(file);
    }
    spisor_memory_release(path);
}

/** The text of the file, freed, empty when there is none. */
static char *told(const opencode_layers *layers, const char *name) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *path = path_in(layers->folder, name);
    char *text = (char *)spisor_read_file_reporting(path, &length, &outcome);
    spisor_memory_release(path);
    return text == NULL ? spisor_memory_duplicate_text("") : text;
}

static void leave(opencode_layers *layers) {
    char *leaving = told(layers, "leaving");
    int left = atoi(leaving);
    while (left > 0 && !layers->asks_to_stop(layers->context, OPENCODE_LEAVING)) {
        runtime_pause_milliseconds(STEP_MILLISECONDS);
        left -= STEP_MILLISECONDS;
    }
    note(layers, left > 0 ? "left at once" : "left in their time");
    spisor_memory_release(leaving);
    spisor_memory_release(layers->folder);
    spisor_memory_release(layers);
}

static void await_a_stop(const opencode_layers *layers) {
    note(layers, "opening");
    while (!layers->asks_to_stop(layers->context, OPENCODE_OPENING)) {
        runtime_pause_milliseconds(STEP_MILLISECONDS);
    }
}

int opencode_open_layers(spisor_program *program, opencode_stop_question asks_to_stop, void *context,
                         opencode_layers **layers, cJSON **refusal) {
    static const char *const REFUSED = "the stand-in opens nothing";
    opencode_layers *made = spisor_memory_allocate_zeroed(1, sizeof *made);
    made->folder = path_in(spisor_program_state(program), "stand-in");
    made->asks_to_stop = asks_to_stop;
    made->context = context;
    char *opens = told(made, "opens");
    int waits = opens[0] == 'w';
    int refuses = opens[0] == 'r';
    spisor_memory_release(opens);
    if (waits) {
        await_a_stop(made);
    }
    if (waits || refuses) {
        *refusal = cli_refusal(&REFUSED, 1, "ask it for less");
        leave(made);
        return 0;
    }
    note(made, "opened");
    *layers = made;
    return 1;
}

void opencode_hold_layers_for(opencode_layers *layers, double process) {
    char text[64];
    snprintf(text, sizeof text, "held for %.0f", process);
    note(layers, text);
}

cJSON *opencode_look_at_layers(opencode_layers *layers) {
    char *serving = told(layers, "serving");
    cJSON *runs = cJSON_Parse(serving);
    spisor_memory_release(serving);
    return runs;
}

void opencode_close_layers(opencode_layers *layers) {
    leave(layers);
}
