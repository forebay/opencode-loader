#ifndef SIGN_INS_PAGE_H
#define SIGN_INS_PAGE_H

/**
 * @file
 * The page `sign-ins`: where the user is signed in with OpenCode, and which account of a service it uses; and
 * `sign-ins/sign-out`, which asks before one goes.
 */

#include "page_news.h"
#include "page_question.h"
#include "terminal/pages.h"

#define SIGN_INS_PAGE "sign-ins"

typedef enum sign_in_change { SIGN_IN_USED, SIGN_IN_ENDED, SIGN_IN_CHANGE_COUNT } sign_in_change;

typedef struct sign_ins_page {
    const terminal_writer *writer;
    terminal_program program;
    spisor_program_asked_place opencode;
    page_question list;
    /** By sign_in_change, NULL until its first one. */
    spisor_program_asker *changes[SIGN_IN_CHANGE_COUNT];
    sign_in_change running;
    /** The label and the service of the account that is being changed, NULL while none is. */
    char *wanted;
    /** The sign-in the user is asked about, NULL for none. */
    cJSON *asked_about;
    page_news news;
} sign_ins_page;

/** Makes page's program; binary, OpenCode's command line or NULL for none, and environment live until sign_ins_page_end. */
void sign_ins_page_start(sign_ins_page *page, const char *binary, const cJSON *environment);

/** Whether OpenCode is changing an account. */
int sign_ins_page_is_changing(const sign_ins_page *page);

/** Ends page, a change the user has not been told of as page_change_finish does. */
void sign_ins_page_end(sign_ins_page *page, unsigned patience_milliseconds);

#endif
