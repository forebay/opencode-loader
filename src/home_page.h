#ifndef HOME_PAGE_H
#define HOME_PAGE_H

/** @file The page `home`: how OpenCode stands, and the way to every other page. */

#include "page_question.h"
#include "start_wish.h"
#include "terminal/pages.h"

#define HOME_PAGE "home"

typedef enum home_question {
    HOME_SERVICE,
    HOME_SESSIONS,
    HOME_USAGE,
    HOME_SIGN_INS,
    HOME_AGENTS,
    HOME_QUESTION_COUNT
} home_question;

typedef struct home_page {
    const terminal_writer *writer;
    terminal_program program;
    spisor_program_asked_place opencode;
    /** OpenCode's folder. */
    const char *home;
    page_question questions[HOME_QUESTION_COUNT];
    /** Whether another page has OpenCode change something, NULL for never; once it no longer does all is asked anew. */
    int (*is_changing)(void *context);
    void *changing;
    int was_changing;
    /** Whether the service was asked for once more after a command that starts it. */
    int is_service_told_anew;
    start_wish *wish;
} home_page;

/** Makes page's program; wish, binary, NULL for none, environment and home live until home_page_end. */
void home_page_start(home_page *page, start_wish *wish, const char *binary, const cJSON *environment, const char *home);

void home_page_end(home_page *page);

#endif
