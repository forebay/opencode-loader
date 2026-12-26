#ifndef LAYERS_H
#define LAYERS_H

#include "cJSON.h"
#include "program/program.h"

/**
 * @file
 * The layers of OpenCode's session: the providers that run in processes beside it. One thread opens, asks and closes.
 */

/** Layers that are open, held by this process until they are closed. */
typedef struct opencode_layers opencode_layers;

/** What a wait that could be ended is for: layers that open, or ones that leave. */
typedef enum opencode_wait { OPENCODE_OPENING, OPENCODE_LEAVING } opencode_wait;

/** Whether such a wait is to end now. It is asked from any thread, at least every 100 ms, and only reads. */
typedef int (*opencode_stop_question)(void *context, opencode_wait wait);

/**
 * Forms the session or joins it: 1 with *layers, closed with opencode_close_layers. 0 when it could not or a wait was
 * ended, what had formed then being gone, with *refusal set or NULL when memory ran out. context stays the caller's
 * until the layers are closed.
 */
int opencode_open_layers(spisor_program *program, opencode_stop_question asks_to_stop, void *context,
                         opencode_layers **layers, cJSON **refusal);

/** Has the layers stay for as long as process runs too, however this one ends. */
void opencode_hold_layers_for(opencode_layers *layers, double process);

/**
 * {<language>: <run>} of every layer that serves now, freed by the caller: the number is another one after each start
 * of the layer and at each other address. NULL when it cannot be told.
 */
cJSON *opencode_look_at_layers(opencode_layers *layers);

/** Lets the layers go and waits for the ones that leave. */
void opencode_close_layers(opencode_layers *layers);

#endif
