#ifndef DEFAULT_MODEL_H
#define DEFAULT_MODEL_H

/**
 * @file
 * The model OpenCode starts with, `model` in the user's own opencode.json or opencode.jsonc. A project's file may still name
 * another one.
 *
 * @implNote OpenCode 2.5.1 and 2.6.7 read both files of the folder, and what the second says counts over the first.
 */

#include "cJSON.h"
#include "opencode_config.h"

/** The model as `<provider>/<model>`, with `#<variant>` behind it where one is named; NULL when none is set. */
typedef struct default_model {
    char *name;
} default_model;

/** Reads it from home, OpenCode's folder; 0 with *refusal set, or with it NULL when memory runs out. */
int read_default_model(const char *home, default_model *model, cJSON **refusal);

void free_default_model(default_model *model);

/**
 * Reads `default_agent` from home, the id of the agent OpenCode is to start with, freed, NULL for none; 0 as
 * read_default_model. What names none is passed over, since OpenCode itself says so.
 */
int read_default_agent(const char *home, char **agent, cJSON **refusal);

/**
 * Sets it to wanted where it still is seen, what the user was shown for it, NULL for none; OVERTAKEN when it is not. With
 * wanted NULL OpenCode is to decide, so every `model` of both files goes. Every other byte stays, comments among them.
 * REFUSED as read_default_model.
 */
config_change change_default_model(const char *home, const char *seen, const char *wanted, cJSON **refusal);

#endif
