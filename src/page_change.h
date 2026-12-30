#ifndef PAGE_CHANGE_H
#define PAGE_CHANGE_H

#include "program/asker.h"

/** @file A change that a page has OpenCode make, an asker of a question that changes something. */

/** What such a change is called in the terminal, both freed by page_change_finish and NULL when memory ran out. */
typedef struct page_change_words {
    /** `Deleting "a title"`. */
    char *doing;
    /** What is said once it is done, one sentence. */
    char *done;
} page_change_words;

/** Whether OpenCode is at work on change, NULL for one that was never asked. */
int page_change_runs(spisor_program_asker *change);

/** Whether id, told by OpenCode, can be handed to its command: it would read one that begins with `-` as an option. */
int page_change_can_name(const char *id);

/**
 * For a run that ends with change not told of yet, once the terminal is free: waits up to patience_milliseconds, lets go what
 * still runs then, and prints on standard error what is waited for and what came of it.
 */
void page_change_finish(spisor_program_asker *change, page_change_words words, unsigned patience_milliseconds);

#endif
