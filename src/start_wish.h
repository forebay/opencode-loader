#ifndef START_WISH_H
#define START_WISH_H

#include "cJSON.h"

/** @file What OpenCode is to be started with once the pages are closed, since it takes the terminal they are drawn in. */

typedef struct start_wish {
    /** Ends the pages. */
    void (*leave)(void *context);
    void *context;
    /** The words OpenCode is started with, freed by who opened the pages; NULL while nothing is to start. */
    cJSON *words;
} start_wish;

/** Ends the pages for a start with the count words, unless one is wished for already; 0 when memory runs out. */
int wish_start(start_wish *wish, const char *const *words, int count);

/** wish_start that goes on with the session called id, or with the last one where OpenCode would not take id for one. */
int wish_session(start_wish *wish, const char *id);

#endif
