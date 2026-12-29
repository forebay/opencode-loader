#ifndef SESSIONS_PAGE_H
#define SESSIONS_PAGE_H

/** @file The page `sessions`: those OpenCode has for this project, and `sessions/delete`, which asks before one goes. */

#include "page_news.h"
#include "page_question.h"
#include "terminal/pages.h"

#define SESSIONS_PAGE "sessions"

typedef struct sessions_page {
    const terminal_writer *writer;
    terminal_program program;
    spisor_program_asked_place opencode;
    page_question list;
    spisor_program_asker *deletion;
    /** The session the user is asked about, NULL for none. */
    cJSON *asked_about;
    /** The one being deleted, NULL for none. */
    cJSON *going;
    page_news news;
} sessions_page;

/** Makes page's program; binary, NULL for none, and environment live until sessions_page_end. */
void sessions_page_start(sessions_page *page, const char *binary, const cJSON *environment);

/** Waits some seconds for a deletion that runs. */
void sessions_page_end(sessions_page *page);

#endif
