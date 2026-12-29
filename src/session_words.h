#ifndef SESSION_WORDS_H
#define SESSION_WORDS_H

/** @file How the home page and that of the sessions name a session of OPENCODE_SESSIONS. */

#include "cJSON.h"

const char *session_title(const cJSON *session);

#define SESSION_AGE_SIZE 48

/** Writes how long ago session was used last, in the largest unit that fills: `18 minutes ago`, or `at an unknown time`. */
void session_age(char text[SESSION_AGE_SIZE], const cJSON *session);

#endif
