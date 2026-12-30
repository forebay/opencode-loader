#ifndef OPENCODE_MODELS_H
#define OPENCODE_MODELS_H

#include "program/asker.h"

/**
 * Asks for every model OpenCode offers in the folder the user is in, an array of names, `<provider>/<model>`, by provider.
 *
 * @implNote OpenCode has no JSON for this: it writes a name a line, and nothing at all where it offers none.
 */
extern const spisor_program_question OPENCODE_MODELS;

#endif
