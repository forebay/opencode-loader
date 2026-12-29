#ifndef START_WORDS_H
#define START_WORDS_H

/** @file What the words typed for OpenCode start, as OpenCode 2.5.1 and 2.6.7 read them. */

typedef enum start_kind {
    /** Something that sends no prompt from here, as `auth list` or `--help`. */
    START_NO_SESSION,
    /** Sessions on a server the user names, which has its own providers. */
    START_ELSEWHERE,
    /** Sessions in a server of its own, or one the words settle. */
    START_AS_TYPED,
    /** Sessions which would share the background service unless told otherwise. */
    START_IN_THE_SERVICE
} start_kind;

typedef struct start_words {
    start_kind kind;
    /** For START_IN_THE_SERVICE the place among the words for OPENCODE_OWN_SERVICE. */
    int own_service_at;
} start_words;

/** Has a window of OpenCode run with a server of its own, which ends with it. */
#define OPENCODE_OWN_SERVICE "--standalone"

start_words read_start_words(int count, const char *const *words);

#endif
