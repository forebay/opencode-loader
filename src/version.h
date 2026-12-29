#ifndef VERSION_H
#define VERSION_H

#include "program/asker.h"

/** The oldest OpenCode this loader works with: those before it know neither a server of a window's own nor its entry. */
#define OPENCODE_OLDEST_VERSION "2.5.1"

/** Asks OpenCode for its version, a text such as 2.6.7, or null where it tells none, as one does that was built from source. */
extern const spisor_program_question OPENCODE_VERSION;

/** Whether version, as OPENCODE_VERSION answers it, is older than OPENCODE_OLDEST_VERSION. */
int opencode_is_too_old(const char *version);

#endif
