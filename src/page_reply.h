#ifndef PAGE_REPLY_H
#define PAGE_REPLY_H

#include <stddef.h>

#include "terminal/pages.h"

/** @file The replies of a page that asks the user something, each a row taken by Enter. */

/** What a reply is known by in the page and what the user reads. */
typedef struct page_reply {
    const char *row;
    const char *label;
} page_reply;

/** Has writer tell the count replies; the first is where the cursor stands, so it is the one that changes nothing. */
void tell_replies(const terminal_writer *writer, const page_reply *replies, size_t count);

#endif
