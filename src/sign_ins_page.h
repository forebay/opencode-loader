#ifndef SIGN_INS_PAGE_H
#define SIGN_INS_PAGE_H

/** @file The page `sign-ins`: where the user is signed in with OpenCode, and which account of a service it uses. */

#include "page_news.h"
#include "page_question.h"
#include "terminal/pages.h"

#define SIGN_INS_PAGE "sign-ins"

typedef struct sign_ins_page {
    const terminal_writer *writer;
    terminal_program program;
    spisor_program_asked_place opencode;
    page_question list;
    spisor_program_asker *change;
    /** The name and the label of the account being switched to, NULL while none is. */
    char *wanted;
    page_news news;
} sign_ins_page;

/** Makes page's program; binary, OpenCode's command line or NULL for none, and environment live until sign_ins_page_end. */
void sign_ins_page_start(sign_ins_page *page, const char *binary, const cJSON *environment);

/** Whether OpenCode is switching to another account. */
int sign_ins_page_is_changing(const sign_ins_page *page);

/** Ends page, a switch the user has not been told of as page_change_finish does. */
void sign_ins_page_end(sign_ins_page *page, unsigned patience_milliseconds);

#endif
