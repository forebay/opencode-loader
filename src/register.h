#ifndef REGISTER_H
#define REGISTER_H

#include "program/program.h"

/**
 * Registers the loader with its entry in OpenCode: whole for an install, which is told when OpenCode is not there, and
 * at any other start what is left of it. 0 with *refusal set, or with it NULL when memory runs out.
 */
int opencode_register(spisor_program *program, cJSON **refusal);

#endif
