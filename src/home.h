#ifndef HOME_H
#define HOME_H

#include "program/program.h"

#define OPENCODE_HOME_PLACE_COUNT 4

/**
 * Where OpenCode's folder is, the one with its settings and plugins, for spisor_program_find_home.
 *
 * @implNote OpenCode takes a relative XDG_CONFIG_HOME as it is, against the XDG rules, so its folder is another one in
 * each folder it is started in, and 2.6.7 loads no plugin below one. It is refused, as the others are.
 */
extern const spisor_program_home_place OPENCODE_HOME_PLACES[OPENCODE_HOME_PLACE_COUNT];

/**
 * Whether OpenCode is there: its command line or its desktop app on the PATH of program, or in home something that is
 * not this loader's own, as the desktop app writes there, which may be on no PATH. 1 with *is_there set; 0 with
 * *refusal set, or with it NULL when memory runs out.
 */
int opencode_look(spisor_program *program, const char *home, int *is_there, cJSON **refusal);

/**
 * Which files of the loader and its login plugins from before spisor lie in home, as a line for the user with what to
 * do about them; freed. NULL when there are none, and NULL with *out_of_memory set when memory runs out.
 */
char *opencode_earlier_files(const char *home, int *out_of_memory);

#endif
