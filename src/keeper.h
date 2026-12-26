#ifndef KEEPER_H
#define KEEPER_H

#include "program/program.h"

/**
 * @file
 * `session --for <process id>`, which OpenCode's entry starts: the layers beside OpenCode, held for that process
 * until it or this one's input ends, even while they open, or a signal asks for their end. It writes the line `ready`
 * once they are open, then `changed` each time one serves that did not, or serves at another address.
 */

/** Whether there is something to keep for what follows the word; otherwise 0 with the exit code in *code, told. */
int opencode_may_keep(int count, char **arguments, int *code);

/** Keeps them, given what opencode_may_keep found right; the exit code. */
int opencode_keep(spisor_program *program, int count, char **arguments);

#endif
