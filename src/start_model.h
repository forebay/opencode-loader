#ifndef START_MODEL_H
#define START_MODEL_H

#include "cJSON.h"

/**
 * @file
 * The model a new session of OpenCode begins with, and whether the one the user would expect is gone.
 *
 * @implNote OpenCode 2.5.1 and 2.6.7 take the first of these that they still offer and pass over the others without a
 * word: the own model of the agent they start with, `model` of the settings, the models used last, the first on offer.
 */

/** What decides: each NULL for none. */
typedef struct start_choice {
    /** The answer of OPENCODE_AGENTS. */
    const cJSON *agents;
    /** `default_agent` of the settings, an agent's id. */
    const char *agent;
    /** `model` of the settings, `<provider>/<model>` with `#<variant>` behind it where one is named. */
    const char *model;
    /** The models used last, texts as `model`, the last one first. */
    const cJSON *recent;
    /** Every model on offer, texts as `model`. */
    const cJSON *offered;
} start_choice;

/** Texts of the choice it was made of. */
typedef struct start_model {
    /** The model that was wanted and is not on offer, NULL where the wanted one is or none was. */
    const char *gone;
    /** The name of the agent whose own model `gone` is, NULL where it is the user's. */
    const char *agent;
    /** What OpenCode takes, NULL where nothing is on offer. */
    const char *taken;
} start_model;

start_model find_start_model(const start_choice *choice);

#endif
