#ifndef START_PAGE_H
#define START_PAGE_H

/**
 * @file
 * The page `start`: it starts OpenCode as soon as the model that was wanted is seen to be there, and asks where it is gone or
 * where that cannot be told.
 */

#include "models_page.h"
#include "page_question.h"
#include "start_wish.h"
#include "terminal/pages.h"

#define START_PAGE "start"

typedef struct start_page {
    const terminal_writer *writer;
    terminal_program program;
    spisor_program_asked_place opencode;
    page_question agents;
    page_question list;
    /** The page that knows OpenCode's folder, and what the user's providers offer. */
    models_page *models;
    start_wish *wish;
} start_page;

/** Makes page's program; binary, NULL for none, environment, models and wish live until start_page_end. */
void start_page_start(start_page *page, models_page *models, start_wish *wish, const char *binary, const cJSON *environment);

void start_page_end(start_page *page);

#endif
