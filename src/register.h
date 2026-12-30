#ifndef REGISTER_H
#define REGISTER_H

#include "program/program.h"

/**
 * Registers the loader with its entry in OpenCode: whole for an install, which is told when OpenCode is not there, and
 * at any other start what is left of it. 0 with *refusal set, or with it NULL when memory runs out.
 */
int opencode_register(spisor_program *program, cJSON **refusal);

/**
 * Sees to it that an OpenCode started in environment has the entry as this version writes it, without which it knows none
 * of the user's providers, and writes one that is gone; 0 as opencode_register, also for one that somebody changed, which
 * stays, and where that OpenCode would read another folder than the one the entry is written to.
 */
int opencode_mend_entry(spisor_program *program, const cJSON *environment, cJSON **refusal);

#endif
