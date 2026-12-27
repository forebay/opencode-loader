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
#include "thread.h"

/**
 * @file
 * Layers of no provider, for the test of the keeper. What they do stands in files of `<state>/stand-in`: how they
 * open in `opens`, `wait`, `refuse` or, once a wait was asked for its end, `break`; what serves in `serving`; and in
 * `leaving` how many milliseconds they take to leave. They write what was asked of them into `asked` and a byte for
 * each look, as it begins, into `looks`, and warn once as they open and once from a thread of their own.
 */

#define STEP_MILLISECONDS 20

struct opencode_layers {
    char *folder;
    opencode_listener listener;
    runtime_thread watch;
};

static void add_to(const opencode_layers *layers, const char *name, const char *text) {
    char *path = path_in(layers->folder, name);
    FILE *file = fopen(path, "ab");
    if (file != NULL) {
        fputs(text, file);
        fclose(file);
    }
    spisor_memory_release(path);
}

static void note(const opencode_layers *layers, const char *text) {
    add_to(layers, "asked", text);
    add_to(layers, "asked", "\n");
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
    while (left > 0 && !layers->listener.asks_to_stop(layers->listener.context, OPENCODE_LEAVING)) {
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
    while (!layers->listener.asks_to_stop(layers->listener.context, OPENCODE_OPENING)) {
        runtime_pause_milliseconds(STEP_MILLISECONDS);
    }
}

static void warn_from_the_watch(void *argument) {
    const opencode_layers *layers = argument;
    layers->listener.say(layers->listener.context, "a layer warns while it runs", "look at the layer");
}

static opencode_opening leave_with(opencode_layers *layers, opencode_opening answer, cJSON **refusal) {
    static const char *const REFUSED = "the stand-in opens nothing";
    *refusal = answer == OPENCODE_REFUSED ? cli_refusal(&REFUSED, 1, "ask it for less") : NULL;
    leave(layers);
    return answer;
}

opencode_opening opencode_open_layers(spisor_program *program, const opencode_listener *listener,
                                      opencode_layers **layers, cJSON **refusal) {
    opencode_layers *made = spisor_memory_allocate_zeroed(1, sizeof *made);
    made->folder = path_in(spisor_program_state(program), "stand-in");
    made->listener = *listener;
    char *opens = told(made, "opens");
    char how = opens[0];
    spisor_memory_release(opens);
    if (how == 'w' || how == 'b') {
        await_a_stop(made);
    }
    if (how != 0) {
        return leave_with(made, how == 'w' ? OPENCODE_STOPPED : OPENCODE_REFUSED, refusal);
    }
    listener->say(listener->context, "a layer warns as it opens", NULL);
    note(made, "opened");
    *layers = made;
    return runtime_thread_start(&made->watch, warn_from_the_watch, made) ? OPENCODE_OPENED
                                                                        : leave_with(made, OPENCODE_REFUSED, refusal);
}

void opencode_hold_layers_for(opencode_layers *layers, double process) {
    char text[64];
    snprintf(text, sizeof text, "held for %.0f", process);
    note(layers, text);
}

cJSON *opencode_look_at_layers(opencode_layers *layers) {
    add_to(layers, "looks", ".");
    char *serving = told(layers, "serving");
    cJSON *runs = cJSON_Parse(serving);
    spisor_memory_release(serving);
    return runs;
}

void opencode_close_layers(opencode_layers *layers) {
    runtime_thread_join(&layers->watch);
    leave(layers);
}
