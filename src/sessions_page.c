#include "sessions_page.h"

#include <string.h>

#include "opencode_answers.h"
#include "page_change.h"
#include "session_words.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

#define DELETE_PAGE SESSIONS_PAGE "/delete"
#define ENTER_KEY "enter"
#define AGAIN_KEY "r"
#define KEEP_ROW "keep"
#define DELETE_ROW "delete"

static const char *id_of(const cJSON *session) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(session, "id"));
}

static char *joined(const char *first, const char *title, const char *last) {
    const char *parts[] = {first, title, last};
    return spisor_joined_text(parts, 3);
}

static void forget_session(cJSON **session) {
    cJSON_Delete(*session);
    *session = NULL;
}

/* The list. */

static void tell_column(const terminal_writer *writer, const char *label) {
    terminal_column column = SPISOR_INIT(terminal_column);
    column.label = label;
    writer->column(writer->context, &column);
}

static void tell_session(const terminal_writer *writer, const cJSON *session) {
    static const terminal_key DELETE = {ENTER_KEY, "delete"};
    char age[SESSION_AGE_SIZE];
    session_age(age, session);
    const terminal_cell cell = {age, TERMINAL_ROLE_TEXT_MUTED};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = page_change_can_name(id_of(session)) ? id_of(session) : NULL;
    row.label = session_title(session);
    row.cells = &cell;
    row.cell_count = 1;
    row.keys = &DELETE;
    row.key_count = row.id == NULL ? 0 : 1;
    writer->row(writer->context, &row);
}

static void tell_sessions(const terminal_writer *writer, const cJSON *sessions) {
    const cJSON *session;
    int count = cJSON_GetArraySize(sessions);
    if (count == 0) {
        writer->text(writer->context, "OpenCode has no session for this folder.", TERMINAL_ROLE_TEXT_MUTED);
        return;
    }
    if (count >= OPENCODE_MOST_SESSIONS) {
        writer->text(writer->context, "These are the newest ones. OpenCode lists no more at once.", TERMINAL_ROLE_TEXT_MUTED);
    }
    writer->search(writer->context, "Search the sessions");
    tell_column(writer, "Session");
    tell_column(writer, "Last used");
    cJSON_ArrayForEach(session, sessions) {
        tell_session(writer, session);
    }
}

static char *deleted_said(const sessions_page *page) {
    return joined("Deleted \"", session_title(page->going), "\".");
}

/** Takes what came of a deletion that ended, after which the list is another one; 0 when memory runs out. */
static int take_deletion(sessions_page *page) {
    spisor_program_answer came;
    if (page->going == NULL) {
        return 1;
    }
    if (!spisor_program_look_at_answer(page->deletion, &came)) {
        return 0;
    }
    int is_over = page_question_is_over(&came);
    if (came.state == SPISOR_PROGRAM_ANSWERED) {
        take_news(&page->news, deleted_said(page), TERMINAL_ROLE_TEXT);
    } else if (is_over) {
        take_news(&page->news, refusal_said(came.refusal), TERMINAL_ROLE_DANGER_TEXT);
    }
    spisor_program_free_answer(&came);
    if (is_over) {
        forget_session(&page->going);
        page_question_again(&page->list);
    }
    return !is_over || page->news.text != NULL;
}

static int tell_going(const sessions_page *page) {
    char *said = page->going == NULL ? NULL : joined("Deleting \"", session_title(page->going), "\".");
    if (said != NULL) {
        page->writer->status(page->writer->context, said, TERMINAL_ROLE_TEXT_MUTED);
    }
    spisor_memory_release(said);
    return said != NULL || page->going == NULL;
}

static int tell_list(sessions_page *page) {
    const terminal_writer *writer = page->writer;
    spisor_program_answer known;
    writer->title(writer->context, "Sessions", "");
    if (page->opencode.binary == NULL) {
        writer->text(writer->context,
                     "OpenCode's command line was not found, and it alone knows your sessions. Install it, and open a new terminal.",
                     TERMINAL_ROLE_WARNING_TEXT);
        return 1;
    }
    writer->key(writer->context, AGAIN_KEY, "look again");
    if (!take_deletion(page) || !page_question_bring(&page->list, &page->opencode, &OPENCODE_SESSIONS, &known)) {
        return 0;
    }
    const cJSON *sessions = page_question_value(&known);
    if (known.state == SPISOR_PROGRAM_ASKING_FAILED) {
        tell_refusal(writer, known.refusal, TERMINAL_ROLE_DANGER_TEXT);
    } else if (sessions == NULL) {
        writer->text(writer->context, "Asking OpenCode, which starts its background service for this.", TERMINAL_ROLE_TEXT_MUTED);
    }
    if (sessions != NULL) {
        tell_sessions(writer, sessions);
    }
    spisor_program_free_answer(&known);
    tell_news(&page->news, writer);
    return tell_going(page);
}

/* The question before one goes. */

static void tell_reply(const terminal_writer *writer, const char *id, const char *label) {
    static const terminal_key TAKE = {ENTER_KEY, "take this"};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = id;
    row.label = label;
    row.keys = &TAKE;
    row.key_count = 1;
    writer->row(writer->context, &row);
}

static int tell_question(const sessions_page *page) {
    const terminal_writer *writer = page->writer;
    writer->title(writer->context, "Delete a session", "");
    if (page->asked_about == NULL) {
        writer->text(writer->context, "No session was picked.", TERMINAL_ROLE_TEXT_MUTED);
        return 1;
    }
    char age[SESSION_AGE_SIZE];
    session_age(age, page->asked_about);
    const char *parts[] = {"Delete \"", session_title(page->asked_about), "\", last used ", age, "?"};
    char *question = spisor_joined_text(parts, sizeof parts / sizeof *parts);
    if (question == NULL) {
        return 0;
    }
    writer->text(writer->context, question, TERMINAL_ROLE_TEXT);
    writer->text(writer->context, "OpenCode deletes it for good, with the sessions it started.", TERMINAL_ROLE_WARNING_TEXT);
    writer->text(writer->context, "It may be open in another window, which OpenCode does not say.", TERMINAL_ROLE_WARNING_TEXT);
    tell_column(writer, "What to do");
    tell_reply(writer, KEEP_ROW, "Keep it");
    tell_reply(writer, DELETE_ROW, "Delete it");
    spisor_memory_release(question);
    return 1;
}

static spisor_status tell(void *context, const char *name) {
    sessions_page *page = context;
    int is_question = strcmp(name, DELETE_PAGE) == 0;
    if (!is_question && strcmp(name, SESSIONS_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    return (is_question ? tell_question(page) : tell_list(page)) ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

/* The keys. */

/** Asks about the session called id where the list still has it; 0 when memory runs out. */
static int ask_about(sessions_page *page, const char *id) {
    spisor_program_answer known;
    const cJSON *session;
    int is_whole = 1;
    if (page->going != NULL) {
        return 1;
    }
    if (!page_question_look(&page->list, &known)) {
        return 0;
    }
    cJSON_ArrayForEach(session, page_question_value(&known)) {
        if (strcmp(id_of(session), id) == 0) {
            forget_session(&page->asked_about);
            page->asked_about = cJSON_Duplicate(session, 1);
            is_whole = page->asked_about != NULL;
            break;
        }
    }
    spisor_program_free_answer(&known);
    if (session != NULL && is_whole) {
        page->writer->go(page->writer->context, DELETE_PAGE);
    }
    return is_whole;
}

/** Has OpenCode delete the session the user was asked about; 0 when memory runs out. */
static int delete_asked(sessions_page *page) {
    const char *id = id_of(page->asked_about);
    cJSON *words = cJSON_CreateStringArray(&id, 1);
    if (page->deletion == NULL) {
        page->deletion = spisor_program_open_asker(&page->opencode, &OPENCODE_SESSION_DELETION);
    }
    int is_ready = words != NULL && page->deletion != NULL;
    if (is_ready) {
        spisor_program_ask(page->deletion, words);
        page->going = page->asked_about;
        page->asked_about = NULL;
    }
    cJSON_Delete(words);
    return is_ready;
}

static spisor_status reply(sessions_page *page, const char *row) {
    int is_deletion = strcmp(row, DELETE_ROW) == 0 && page->asked_about != NULL && page->going == NULL;
    if (!is_deletion && strcmp(row, KEEP_ROW) != 0) {
        return SPISOR_OK;
    }
    return !is_deletion || delete_asked(page) ? page->writer->back(page->writer->context) : SPISOR_OUT_OF_MEMORY;
}

static spisor_status chosen(void *context, const char *name, const char *row, const char *key) {
    sessions_page *page = context;
    if (strcmp(name, DELETE_PAGE) == 0) {
        return strcmp(key, ENTER_KEY) == 0 ? reply(page, row) : SPISOR_OK;
    }
    if (strcmp(name, SESSIONS_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    forget_news(&page->news);
    if (strcmp(key, AGAIN_KEY) == 0) {
        page_question_again(&page->list);
    }
    return strcmp(key, ENTER_KEY) != 0 || ask_about(page, row) ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

static spisor_status filled(void *context, const char *name, const char *field, const char *value) {
    (void)context, (void)name, (void)field, (void)value;
    return SPISOR_MALFORMED;
}

static spisor_status left(void *context, const char *name) {
    sessions_page *page = context;
    if (strcmp(name, DELETE_PAGE) == 0) {
        forget_session(&page->asked_about);
    } else {
        page_question_leave(&page->list);
        forget_news(&page->news);
    }
    return SPISOR_OK;
}

static spisor_status draw(void *context, const char *name, const char *area, uint32_t columns, uint32_t lines) {
    (void)context, (void)name, (void)area, (void)columns, (void)lines;
    return SPISOR_OK;
}

static void take_answer(void *context) {
    const sessions_page *page = context;
    page->writer->changed(page->writer->context);
}

void sessions_page_start(sessions_page *page, const char *binary, const cJSON *environment) {
    memset(page, 0, sizeof *page);
    page->opencode = (spisor_program_asked_place){binary, environment, NULL, page, take_answer};
    page->program = (terminal_program){(uint32_t)sizeof page->program, page, tell, chosen, filled, left, draw};
}

int sessions_page_is_changing(const sessions_page *page) {
    return page_change_runs(page->deletion);
}

void sessions_page_end(sessions_page *page, unsigned patience_milliseconds) {
    if (page->going != NULL) {
        page_change_words words = {joined("Deleting \"", session_title(page->going), "\""), deleted_said(page)};
        page_change_finish(page->deletion, words, patience_milliseconds);
    }
    spisor_program_close_asker(page->deletion);
    page_question_end(&page->list);
    forget_session(&page->asked_about);
    forget_session(&page->going);
    forget_news(&page->news);
}
