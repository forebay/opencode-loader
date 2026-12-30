#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "keeper.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "cli/output.h"
#include "cli/refusal.h"
#include "cli/stops.h"
#include "layers.h"
#include "need.h"
#include "opencode.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <time.h>
#endif

#define FOR_OPTION "--for"
#define READY_LINE "ready\n"
#define CHANGED_LINE "changed\n"
/** How often it is looked whether the end was asked for, and after how many of those what serves. */
#define STEP_MILLISECONDS 100
#define STEPS_PER_LOOK 10

static void pause_a_step(void) {
#if defined(_WIN32)
    Sleep(STEP_MILLISECONDS);
#else
    nanosleep(&(struct timespec){0, STEP_MILLISECONDS * 1000000L}, NULL);
#endif
}

/** The process id the arguments name whole, 0 for none. */
static double process_named(int count, char **arguments) {
    if (count != 2 || strcmp(arguments[0], FOR_OPTION) != 0) {
        return 0;
    }
    char *end = NULL;
    double id = strtod(arguments[1], &end);
    return end != arguments[1] && *end == 0 && id >= 1 && floor(id) == id ? id : 0;
}

static int refuse_with(int code, const char *message, const char *fix) {
    cJSON *refusal = cli_refusal(&message, 1, fix);
    cli_print_refusal(refusal);
    cJSON_Delete(refusal);
    return code;
}

/** @implNote An input that is over later is the end of the need, but one over from the start would keep nothing. */
int opencode_may_keep(int count, char **arguments, int *code) {
    double application = process_named(count, arguments);
    if (application == 0) {
        *code = refuse_with(CLI_EXIT_MISUSED, "session does not know what to hold the providers for",
                            "give it " FOR_OPTION " and the id of the process they are held for");
        return 0;
    }
    if (!opencode_is_there(application)) {
        *code = CLI_EXIT_DONE;
        return 0;
    }
    if (opencode_is_input_over()) {
        *code = refuse_with(CLI_EXIT_REFUSED,
                            "session holds the providers for as long as its input stays open, and its input is closed",
                            "start it with a pipe as its input and hold that open until they are not needed");
        return 0;
    }
    return 1;
}

static int is_over(void) {
    return cli_stop_code() != 0 || opencode_is_unneeded();
}

/** A layer that leaves keeps its time unless a signal asks, so that the end of OpenCode cuts none of its work off. */
static spisor_status end_wait_when_over(void *context, uint32_t wait) {
    (void)context;
    return cli_stop_code() != 0 || (wait == RUNTIME_LAYERS_WAIT_OPENING && opencode_is_unneeded()) ? SPISOR_REFUSED : SPISOR_OK;
}

/** Says what a layer warns of on standard error, which OpenCode's entry passes on. */
static spisor_status say(void *program, const char *text, const char *fix, uint32_t is_passing) {
    (void)is_passing;
    spisor_program_say(program, text, fix);
    return SPISOR_OK;
}

/** Whether now has a layer that known has not, or has in another run. */
static int is_any_new(const cJSON *known, const cJSON *now) {
    const cJSON *layer;
    cJSON_ArrayForEach(layer, now) {
        const cJSON *before = cJSON_GetObjectItemCaseSensitive(known, layer->string);
        if (before == NULL || before->valuedouble != layer->valuedouble) {
            return 1;
        }
    }
    return 0;
}

/** Says when a layer serves that did not in *known, which is then what serves now. */
static void say_what_changed(opencode_layers *layers, cJSON **known) {
    cJSON *now = opencode_look_at_layers(layers);
    if (now == NULL) {
        return;
    }
    if (is_any_new(*known, now)) {
        cli_write(0, CHANGED_LINE);
    }
    cJSON_Delete(*known);
    *known = now;
}

static void hold(opencode_layers *layers, double application) {
    cJSON *serving = opencode_look_at_layers(layers);
    opencode_hold_layers_for(layers, application);
    cli_write(0, READY_LINE);
    for (int step = 1; !is_over(); step++) {
        pause_a_step();
        if (step % STEPS_PER_LOOK == 0) {
            say_what_changed(layers, &serving);
        }
    }
    cJSON_Delete(serving);
}

int opencode_keep(spisor_program *program, int count, char **arguments) {
    double application = process_named(count, arguments);
    const runtime_layers_caller caller = {sizeof caller, program, say, end_wait_when_over};
    opencode_layers *layers = NULL;
    cJSON *refusal = NULL;
    cli_take_stops();
    cli_outlive_readers();
    if (!opencode_await_input()) {
        return cli_refuse(NULL);
    }
    spisor_program_layers_outcome outcome = opencode_open_layers(program, 1, &caller, &layers, &refusal);
    if (outcome == SPISOR_PROGRAM_LAYERS_FORMED) {
        hold(layers, application);
        opencode_close_layers(layers);
    }
    return outcome == SPISOR_PROGRAM_LAYERS_FAILED ? cli_refuse(refusal) : cli_stop_code();
}
