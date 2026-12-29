#ifndef PAGE_NEWS_H
#define PAGE_NEWS_H

#include <stdint.h>

#include "cJSON.h"
#include "terminal/pages.h"

/** @file What a page says of its last key, and how it tells a refusal, a {message, fix}. */

typedef struct page_news {
    /** NULL for nothing to say. */
    char *text;
    /** Its terminal_role. */
    uint32_t role;
} page_news;

void forget_news(page_news *news);

/** Has news be text, freed with it; NULL, for memory that ran out, is no news. */
void take_news(page_news *news, char *text, uint32_t role);

/** Has writer say what there is to say. */
void tell_news(const page_news *news, const terminal_writer *writer);

/** The message and the fix of refusal as two sentences, freed; NULL when memory runs out, as for a refusal that is NULL. */
char *refusal_said(const cJSON *refusal);

/** Writes refusal as a line of the page, NULL standing for memory that ran out. */
void tell_refusal(const terminal_writer *writer, const cJSON *refusal, uint32_t role);

#endif
