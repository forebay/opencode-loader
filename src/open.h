#ifndef OPEN_H
#define OPEN_H

#include "program/program.h"

/** Runs what `oc` was typed with, count words: the pages below `loader`, and a refusal for whatever would start OpenCode. */
int opencode_open(spisor_program *program, int count, char **words);

#endif
