#ifndef PAGE_QUESTION_H
#define PAGE_QUESTION_H

#include "program/asker.h"

/** @file One question of a page to OpenCode, asked when the page opens and when the user wants it anew. */

typedef struct page_question {
    spisor_program_asker *asker;
    /** Whether it was asked since the page was left last, or since it was to be asked anew. */
    int is_asked;
} page_question;

/**
 * Asks, unless it was, and copies what is known into *known for spisor_program_free_answer; 0 with nothing to free when
 * memory runs out. place and asked, which every call names again, live until page_question_end.
 */
int page_question_bring(page_question *question, const spisor_program_asked_place *place,
                        const spisor_program_question *asked, spisor_program_answer *known);

/** page_question_bring that asks nothing. */
int page_question_look(page_question *question, spisor_program_answer *known);

/** Whether an answer came, or none will. */
int page_question_is_over(const spisor_program_answer *known);

/** Has the next page_question_bring ask anew, or a later one where the question still runs, whose answer is of before. */
void page_question_again(page_question *question);

/** For a page that is left: ends the question where it is still asked. */
void page_question_leave(page_question *question);

void page_question_end(page_question *question);

/** The answer there is, also an earlier one while it is asked again or that failed; NULL for none. */
const cJSON *page_question_value(const spisor_program_answer *known);

#endif
