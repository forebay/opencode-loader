#ifndef SETTLED_QUESTION_H
#define SETTLED_QUESTION_H

#include "page_question.h"

#define SETTLING_MILLISECONDS 10000

/** Waits for a question before its page is left, since its command goes on then and would write into the next case. */
static inline void settle_question(const page_question *question) {
    if (question->asker != NULL) {
        (void)spisor_program_wait_for_asker(question->asker, SETTLING_MILLISECONDS);
    }
}

#endif
