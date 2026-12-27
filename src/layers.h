#ifndef LAYERS_H
#define LAYERS_H

#include "cJSON.h"
#include "program/program.h"

/**
 * @file
 * The layers of OpenCode's session: the providers that run in processes beside it. One thread opens, looks and closes,
 * and a process has one session at a time: a second one is refused.
 */

/** Layers that are open, held by this process until they are closed. */
typedef struct opencode_layers opencode_layers;

/** What a wait that could be ended is for: layers that open, or ones that leave. */
typedef enum opencode_wait { OPENCODE_OPENING, OPENCODE_LEAVING } opencode_wait;

/** How an opening ended: a stop is one that asks_to_stop asked for, and no refusal. */
typedef enum opencode_opening { OPENCODE_OPENED, OPENCODE_STOPPED, OPENCODE_REFUSED } opencode_opening;

/**
 * What the layers ask and tell, with the context given back, both from any thread until they are closed. asks_to_stop
 * says whether such a wait is to end now; it is asked at least every 100 ms and only reads. say gets what a layer warns
 * of and what the user can do about it, NULL for nothing, each without a line end.
 */
typedef struct opencode_listener {
    void *context;
    int (*asks_to_stop)(void *context, opencode_wait wait);
    void (*say)(void *context, const char *text, const char *fix);
} opencode_listener;

/**
 * Forms the session or joins it. OPENED sets *layers, closed with opencode_close_layers; REFUSED sets *refusal, NULL
 * when memory ran out. After any other answer than OPENED this process holds no layer: one that somebody else holds
 * stays, and one that still saves something ends in its own time. listener is copied.
 */
opencode_opening opencode_open_layers(spisor_program *program, const opencode_listener *listener,
                                      opencode_layers **layers, cJSON **refusal);

/** Has the layers stay for as long as process runs too, however this one ends. */
void opencode_hold_layers_for(opencode_layers *layers, double process);

/**
 * {<language>: <run>} of every layer that serves now, freed by the caller; NULL when it cannot be told. The number is
 * raised when the layer was started anew or has another address since the last look, and says nothing outside of these
 * layers. A look only reads and returns at once: its caller waits for every end between two of them, so one that hangs
 * hides them all.
 */
cJSON *opencode_look_at_layers(opencode_layers *layers);

/** Lets the layers go and waits for the ones that leave, unless asks_to_stop ends that wait. */
void opencode_close_layers(opencode_layers *layers);

#endif
