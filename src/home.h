#ifndef HOME_H
#define HOME_H

#include "cJSON.h"

/**
 * The folder OpenCode reads its settings and plugins from in environment, {<name>: <value>}: HUB_OPENCODE_DIR, else
 * OPENCODE_CONFIG_DIR, else `opencode` in an absolute XDG_CONFIG_HOME, else ~/.config/opencode. Freed; NULL with
 * *refusal set for a relative path in one of the first two or when nothing names the user's home, and NULL with it NULL
 * when memory runs out.
 */
char *opencode_home(const cJSON *environment, cJSON **refusal);

/**
 * Whether OpenCode is there: its command on the PATH of environment, or home, which its desktop app makes too and
 * which has no command. 0 with *out_of_memory set when memory runs out.
 */
int opencode_is_there(const cJSON *environment, const char *home, int *out_of_memory);

/**
 * Which files of the loader and its login plugins from before spisor lie in home, as a line for the user with what to
 * do about them; freed. NULL when there are none, and NULL with *out_of_memory set when memory runs out.
 */
char *opencode_earlier_files(const char *home, int *out_of_memory);

#endif
