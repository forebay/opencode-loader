#include "page_question.h"

#include <string.h>

int page_question_bring(page_question *question, const spisor_program_asked_place *place,
                        const spisor_program_question *asked, spisor_program_answer *known) {
    if (question->asker == NULL) {
        question->asker = spisor_program_open_asker(place, asked);
        question->goes_on = asked->goes_on;
    }
    if (question->asker == NULL) {
        return 0;
    }
    if (!question->is_asked) {
        question->is_asked = spisor_program_ask(question->asker, NULL);
    }
    return spisor_program_look_at_answer(question->asker, known);
}

void page_question_again(page_question *question) {
    question->is_asked = 0;
}

void page_question_leave(page_question *question) {
    if (question->asker != NULL && !question->goes_on) {
        spisor_program_leave_asker(question->asker);
    }
    question->is_asked = 0;
}

void page_question_end(page_question *question) {
    spisor_program_close_asker(question->asker);
    question->asker = NULL;
}

const cJSON *page_question_value(const spisor_program_answer *known) {
    return known->value == NULL ? known->earlier : known->value;
}

int page_question_look(page_question *question, spisor_program_answer *known) {
    memset(known, 0, sizeof *known);
    return question->asker == NULL || spisor_program_look_at_answer(question->asker, known);
}

int page_question_is_over(const spisor_program_answer *known) {
    return known->state == SPISOR_PROGRAM_ANSWERED || known->state == SPISOR_PROGRAM_ASKING_FAILED;
}
