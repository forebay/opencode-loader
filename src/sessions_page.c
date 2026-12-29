#include "sessions_page.h"

#include <string.h>

#include "opencode_answers.h"
#include "page_change.h"
#include "page_reply.h"
#include "session_words.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

#define DELETE_PAGE SESSIONS_PAGE "/delete"
#define ENTER_KEY "enter"
#define AGAIN_KEY "r"
#define DELETE_KEY "d"
#define LABEL "label"
#define KEEP_ROW "keep"
#define DELETE_ROW "delete"

static const char *id_of(const cJSON *session) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(session, "id"));
}

/** What the user was asked about session with, a copy ask_about made. */
static const char *label_of(const cJSON *session) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(session, LABEL));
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

/** Tells session, one of sessions; 0 when memory runs out. */
static int tell_session(const terminal_writer *writer, const cJSON *session, const cJSON *sessions) {
    static const terminal_key KEYS[] = {{ENTER_KEY, "go on with it"}, {DELETE_KEY, "delete"}};
    char *label = session_label(session, sessions);
    char age[SESSION_AGE_SIZE];
    session_age(age, session);
    const terminal_cell cell = {age, TERMINAL_ROLE_TEXT_MUTED};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = page_change_can_name(id_of(session)) ? id_of(session) : NULL;
    row.label = label;
    row.cells = &cell;
    row.cell_count = 1;
    row.keys = KEYS;
    row.key_count = row.id == NULL ? 0 : 2;
    if (label != NULL) {
        writer->row(writer->context, &row);
    }
    spisor_memory_release(label);
    return label != NULL;
}

/** Tells sessions; 0 when memory runs out. */
static int tell_sessions(const terminal_writer *writer, const cJSON *sessions) {
    const cJSON *session;
    int is_whole = 1;
    int count = cJSON_GetArraySize(sessions);
    if (count == 0) {
        writer->text(writer->context, "OpenCode has no session for this folder.", TERMINAL_ROLE_TEXT_MUTED);
        return 1;
    }
    if (count >= OPENCODE_MOST_SESSIONS) {
        writer->text(writer->context, "These are the newest ones. OpenCode lists no more at once.", TERMINAL_ROLE_TEXT_MUTED);
    }
    writer->search(writer->context, "Search the sessions");
    tell_column(writer, "Session");
    tell_column(writer, "Last used");
    cJSON_ArrayForEach(session, sessions) {
        is_whole = is_whole && tell_session(writer, session, sessions);
    }
    return is_whole;
}

static char *deleted_said(const sessions_page *page) {
    return joined("Deleted \"", label_of(page->going), "\".");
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
    char *said = page->going == NULL ? NULL : joined("Deleting \"", label_of(page->going), "\".");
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
    int is_whole = sessions == NULL || tell_sessions(writer, sessions);
    spisor_program_free_answer(&known);
    tell_news(&page->news, writer);
    return is_whole && tell_going(page);
}

/* The question before one goes. */

static int tell_question(const sessions_page *page) {
    static const page_reply REPLIES[] = {{KEEP_ROW, "Keep it"}, {DELETE_ROW, "Delete it"}};
    const terminal_writer *writer = page->writer;
    writer->title(writer->context, "Delete a session", "");
    if (page->asked_about == NULL) {
        writer->text(writer->context, "No session was picked.", TERMINAL_ROLE_TEXT_MUTED);
        return 1;
    }
    char age[SESSION_AGE_SIZE];
    session_age(age, page->asked_about);
    const char *parts[] = {"Delete \"", label_of(page->asked_about), "\", last used ", age, "?"};
    char *question = spisor_joined_text(parts, sizeof parts / sizeof *parts);
    if (question == NULL) {
        return 0;
    }
    writer->text(writer->context, question, TERMINAL_ROLE_TEXT);
    writer->text(writer->context, "OpenCode deletes it for good, with the sessions it started.", TERMINAL_ROLE_WARNING_TEXT);
    writer->text(writer->context, "It may be open in another window, which OpenCode does not say.", TERMINAL_ROLE_WARNING_TEXT);
    tell_replies(writer, REPLIES, sizeof REPLIES / sizeof *REPLIES);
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

/** Remembers session, one of sessions, as the one the user is asked about; 0 when memory runs out. */
static int remember(sessions_page *page, const cJSON *session, const cJSON *sessions) {
    char *label = session_label(session, sessions);
    cJSON *copy = label == NULL ? NULL : cJSON_Duplicate(session, 1);
    int is_whole = copy != NULL && cJSON_AddStringToObject(copy, LABEL, label) != NULL;
    spisor_memory_release(label);
    forget_session(&page->asked_about);
    if (!is_whole) {
        cJSON_Delete(copy);
        return 0;
    }
    page->asked_about = copy;
    return 1;
}

/** Asks about the session called id where the list still has it; 0 when memory runs out. */
static int ask_about(sessions_page *page, const char *id) {
    spisor_program_answer known;
    const cJSON *session;
    int is_whole = 1;
    if (page->going != NULL || !page_change_can_name(id)) {
        return 1;
    }
    if (!page_question_look(&page->list, &known)) {
        return 0;
    }
    cJSON_ArrayForEach(session, page_question_value(&known)) {
        if (strcmp(id_of(session), id) == 0) {
            is_whole = remember(page, session, page_question_value(&known));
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

/** Has OpenCode go on with the session called id, unless it is being deleted; 0 when memory runs out. */
static int go_on_with(sessions_page *page, const char *id) {
    int is_going = page->going != NULL && strcmp(id_of(page->going), id) == 0;
    return is_going || !page_change_can_name(id) || wish_session(page->wish, id);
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
    int is_whole = strcmp(key, ENTER_KEY) == 0    ? go_on_with(page, row)
                   : strcmp(key, DELETE_KEY) == 0 ? ask_about(page, row)
                                                  : 1;
    return is_whole ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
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

void sessions_page_start(sessions_page *page, start_wish *wish, const char *binary, const cJSON *environment) {
    memset(page, 0, sizeof *page);
    page->wish = wish;
    page->opencode = (spisor_program_asked_place){binary, environment, NULL, page, take_answer};
    page->program = (terminal_program){(uint32_t)sizeof page->program, page, tell, chosen, filled, left, draw};
}

int sessions_page_is_changing(const sessions_page *page) {
    return page_change_runs(page->deletion);
}

void sessions_page_end(sessions_page *page, unsigned patience_milliseconds) {
    if (page->going != NULL) {
        page_change_words words = {joined("Deleting \"", label_of(page->going), "\""), deleted_said(page)};
        page_change_finish(page->deletion, words, patience_milliseconds);
    }
    spisor_program_close_asker(page->deletion);
    page_question_end(&page->list);
    forget_session(&page->asked_about);
    forget_session(&page->going);
    forget_news(&page->news);
}
