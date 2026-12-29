#ifndef LAYERS_H
#define LAYERS_H

#include "program/layers.h"

/**
 * @file
 * The layers of OpenCode's session: the providers that run in processes beside it. One thread opens, looks and closes,
 * and a process has one session at a time: a second one is refused.
 */

/** Layers that are open, held by this process until they are closed. */
typedef struct spisor_program_layers opencode_layers;

/** How the plugin that brings the providers' models into OpenCode stands. */
typedef enum opencode_front_door {
    OPENCODE_FRONT_DOOR_ON,
    /** The user switched it off. */
    OPENCODE_FRONT_DOOR_OFF,
    OPENCODE_FRONT_DOOR_NOT_INSTALLED,
    OPENCODE_FRONT_DOOR_UNKNOWN
} opencode_front_door;

/**
 * Forms the session or joins it, as spisor_program_layers_open does and answers; `is_kept` is 1 for an OpenCode this
 * process does not start. caller is copied.
 */
spisor_program_layers_outcome opencode_open_layers(spisor_program *program, int is_kept, const runtime_layers_caller *caller,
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

/**
 * @implNote The front door runs inside OpenCode, so no layer says that it is there: what counts is whether the user has it
 * switched on and it is installed.
 */
opencode_front_door opencode_look_for_front_door(opencode_layers *layers);

/** Lets the layers go and waits for the ones that leave, unless the caller asks to end that wait. */
void opencode_close_layers(opencode_layers *layers);

#endif
