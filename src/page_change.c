#include "page_change.h"

#include <stdio.h>

#include "cli/output.h"
#include "opencode.h"
#include "page_news.h"
#include "page_question.h"
#include "spisor/allocation.h"

int page_change_runs(spisor_program_asker *change) {
    spisor_program_answer came;
    if (change == NULL) {
        return 0;
    }
    if (!spisor_program_look_at_answer(change, &came)) {
        return 1;
    }
    int is_running = came.state == SPISOR_PROGRAM_ASKING;
    spisor_program_free_answer(&came);
    return is_running;
}

int page_change_can_name(const char *id) {
    return id[0] != '\0' && id[0] != '-';
}

static void say_line(const char *text) {
    char *printable = text == NULL ? NULL : cli_printable(text);
    fprintf(stderr, LOADER_COMMAND ": %s\n", printable == NULL ? "memory ran out, so look at the list again" : printable);
    spisor_memory_release(printable);
}

static void say_what_came(spisor_program_asker *change, const char *done) {
    spisor_program_answer came;
    if (!spisor_program_look_at_answer(change, &came)) {
        say_line(NULL);
        return;
    }
    char *failure = came.state == SPISOR_PROGRAM_ANSWERED ? NULL : refusal_said(came.refusal);
    say_line(came.state == SPISOR_PROGRAM_ANSWERED ? done : failure);
    spisor_memory_release(failure);
    spisor_program_free_answer(&came);
}

void page_change_finish(spisor_program_asker *change, page_change_words words, unsigned patience_milliseconds) {
    int is_over = spisor_program_wait_for_asker(change, 0);
    if (!is_over && patience_milliseconds > 0) {
        const char *parts[] = {words.doing, " is not done yet. " LOADER_COMMAND " waits for OpenCode."};
        char *waits = words.doing == NULL ? NULL : spisor_joined_text(parts, 2);
        say_line(waits);
        spisor_memory_release(waits);
        is_over = spisor_program_wait_for_asker(change, patience_milliseconds);
    }
    if (is_over) {
        say_what_came(change, words.done);
    } else {
        spisor_program_stop_asker(change);
        say_line("It was not done in time, and OpenCode goes on with it by itself. Look at the list again to see how it is.");
    }
    spisor_memory_release(words.doing);
    spisor_memory_release(words.done);
}
