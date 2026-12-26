#ifndef FIND_COMMAND_H
#define FIND_COMMAND_H

#include "program/program.h"

/** What the PATH has under the name of OpenCode's command, each the first of its kind and NULL for none. */
typedef struct opencode_command {
    /** The command line. */
    char *path;
    /** The desktop app, when it comes before the command line or without one. Its Linux package takes the same name. */
    char *desktop_app;
} opencode_command;

/**
 * Looks for the command line on the PATH of program, past the desktop app, and starts neither. 1 with *found filled,
 * also when there is nothing; 0 with *refusal set, or with it NULL when memory runs out. opencode_free_command frees
 * *found either way.
 */
int opencode_find_command(spisor_program *program, opencode_command *found, cJSON **refusal);

void opencode_free_command(opencode_command *found);

#endif
