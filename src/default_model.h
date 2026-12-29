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

/** The model as `<provider>/<model>`, with `#<variant>` behind it where one is named; NULL when none is set. */
typedef struct default_model {
    char *name;
} default_model;

/** Reads it from home, OpenCode's folder; 0 with *refusal set, or with it NULL when memory runs out. */
int read_default_model(const char *home, default_model *model, cJSON **refusal);

void free_default_model(default_model *model);

typedef enum default_model_change {
    DEFAULT_MODEL_CHANGED,
    /** The files say something else by now than the user saw, so nothing was written. */
    DEFAULT_MODEL_OVERTAKEN,
    DEFAULT_MODEL_REFUSED
} default_model_change;

/**
 * Sets it to wanted, NULL to have OpenCode decide, where it still is seen, what the user was shown for it, NULL for none.
 * Every other byte of the files stays, comments among them. REFUSED as read_default_model. A change another program makes
 * in the last moment before the file is replaced is lost.
 */
default_model_change change_default_model(const char *home, const char *seen, const char *wanted, cJSON **refusal);

#endif
