#ifndef LAUNCH_H
#define LAUNCH_H

#include "program/program.h"

/**
 * Runs OpenCode at binary with the count words in this terminal, with the user's providers beside it wherever the words
 * start a session here; the exit code. Where the providers cannot be there nothing starts, so that no prompt goes to a
 * service the user did not choose.
 */
int opencode_launch(spisor_program *program, const char *binary, int count, const char *const *words);

/** Prints refusal, freed, NULL for memory that ran out, with the way to start OpenCode without any of this; the exit code. */
int opencode_refuse_start(cJSON *refusal);

#endif
