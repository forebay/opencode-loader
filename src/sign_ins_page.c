#include "sign_ins_page.h"

#include <string.h>

#include "cli/run_command.h"
#include "opencode.h"
#include "page_reply.h"
#include "page_change.h"
#include "sign_ins.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

#define SIGN_OUT_PAGE SIGN_INS_PAGE "/sign-out"
#define ENTER_KEY "enter"
#define SIGN_OUT_KEY "o"
#define SIGN_IN_ROW "sign-in"
#define KEEP_ROW "keep"
#define SIGN_OUT_ROW "sign-out"
#define AGAIN_KEY "r"

/** What OpenCode is asked for a change of an account, and what is said around its name while that runs and once it is done. */
typedef struct change_words {
    const spisor_program_question *question;
    const char *running;
    const char *done;
    const char *done_end;
} change_words;

static const change_words CHANGES[SIGN_IN_CHANGE_COUNT] = {
    [SIGN_IN_USED] = {&OPENCODE_ACCOUNT_SWITCH, "Switching to ", "OpenCode uses ",
                      " from its next request on, in windows that are open too."},
    [SIGN_IN_ENDED] = {&OPENCODE_SIGN_OUT, "Signing out of ", "Signed out of ", "."},
};

static const char *text_of(const cJSON *object, const char *name) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, name));
}

static int is_true(const cJSON *object, const char *name) {
    return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(object, name));
}

static char *joined(const char *first, const char *between, const char *last) {
    const char *parts[] = {first, between, last};
    return spisor_joined_text(parts, 3);
}

/** The account of sign_in as the user is told it, freed; NULL when memory runs out. */
static char *account_said(const cJSON *sign_in) {
    return joined(text_of(sign_in, "label"), " for ", text_of(sign_in, "name"));
}

/** What a row of sign_in is called, freed; NULL when memory runs out. A service has no space in its id. */
static char *row_of(const cJSON *sign_in) {
    return joined(text_of(sign_in, "service"), " ", text_of(sign_in, "account"));
}

/* The page. */

static void tell_columns(const terminal_writer *writer) {
    static const char *const LABELS[] = {"Service", "Account", "Signed in with", "How it stands"};
    for (size_t index = 0; index < sizeof LABELS / sizeof *LABELS; index++) {
        terminal_column column = SPISOR_INIT(terminal_column);
        column.label = LABELS[index];
        writer->column(writer->context, &column);
    }
}

static const char *method_of(const cJSON *sign_in) {
    const char *method = text_of(sign_in, "method");
    return !is_true(sign_in, "isStored")                      ? "a variable of your system"
           : method == NULL                                    ? "OpenCode does not say"
           : strcmp(method, "key") == 0                        ? "an API key"
           : strcmp(method, "oauth") == 0                      ? "the browser"
                                                               : method;
}

/** Tells sign_in, with what can be done with it where it is a saved account; 0 when memory runs out. */
static int tell_sign_in(const terminal_writer *writer, const cJSON *sign_in) {
    static const terminal_key OF_USED[] = {{ENTER_KEY, "sign out"}};
    static const terminal_key OF_OTHER[] = {{ENTER_KEY, "use this account"}, {SIGN_OUT_KEY, "sign out"}};
    int is_used = is_true(sign_in, "isUsed");
    int is_saved = can_name_account(sign_in);
    char *id = is_saved ? row_of(sign_in) : NULL;
    const terminal_cell cells[] = {{text_of(sign_in, "label"), TERMINAL_ROLE_TEXT},
                                   {method_of(sign_in), TERMINAL_ROLE_TEXT},
                                   {is_used ? "in use" : "", TERMINAL_ROLE_TEXT}};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = id;
    row.label = text_of(sign_in, "name");
    row.cells = cells;
    row.cell_count = sizeof cells / sizeof *cells;
    row.keys = is_used ? OF_USED : OF_OTHER;
    row.key_count = !is_saved ? 0 : is_used ? 1 : 2;
    if (is_saved && id == NULL) {
        return 0;
    }
    writer->row(writer->context, &row);
    spisor_memory_release(id);
    return 1;
}

/** Tells the row that adds a sign-in. */
static void tell_way_in(const terminal_writer *writer) {
    static const terminal_key SIGN_IN = {ENTER_KEY, "sign in"};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = SIGN_IN_ROW;
    row.label = "Sign in to a provider";
    row.about = "OpenCode asks here in the terminal which one and how. You are back on this page once it is done.";
    row.keys = &SIGN_IN;
    row.key_count = 1;
    writer->row(writer->context, &row);
}

static int is_any_of_the_system(const cJSON *sign_ins) {
    const cJSON *sign_in;
    cJSON_ArrayForEach(sign_in, sign_ins) {
        if (!is_true(sign_in, "isStored")) {
            return 1;
        }
    }
    return 0;
}

static int tell_list(const terminal_writer *writer, const cJSON *sign_ins) {
    const cJSON *sign_in;
    int is_whole = 1;
    if (cJSON_GetArraySize(sign_ins) == 0) {
        writer->text(writer->context,
                     "You are signed in to none. Only OpenCode's own providers need it, not those of forebay.",
                     TERMINAL_ROLE_TEXT_MUTED);
    }
    if (is_any_of_the_system(sign_ins)) {
        writer->text(writer->context, "OpenCode cannot sign out of a variable of your system. Take it out there for that.",
                     TERMINAL_ROLE_TEXT_MUTED);
    }
    tell_columns(writer);
    cJSON_ArrayForEach(sign_in, sign_ins) {
        is_whole = is_whole && tell_sign_in(writer, sign_in);
    }
    return is_whole;
}

/** Tells the last list there is, and what is wrong with it; 0 when memory runs out. */
static int tell_known(const terminal_writer *writer, const spisor_program_answer *known) {
    const cJSON *sign_ins = page_question_value(known);
    if (known->state == SPISOR_PROGRAM_ASKING_FAILED) {
        tell_refusal(writer, known->refusal, TERMINAL_ROLE_DANGER_TEXT);
    } else if (sign_ins == NULL) {
        writer->text(writer->context, "Asking OpenCode, which starts its background service for this.", TERMINAL_ROLE_TEXT_MUTED);
    }
    if (sign_ins == NULL) {
        tell_columns(writer);
    }
    int is_whole = sign_ins == NULL || tell_list(writer, sign_ins);
    tell_way_in(writer);
    return is_whole;
}

/* What is asked. */

static int is_changing(const sign_ins_page *page) {
    return page->wanted != NULL;
}

static void forget_wanted(sign_ins_page *page) {
    spisor_memory_release(page->wanted);
    page->wanted = NULL;
}

/** Around the account that is changed, freed; NULL when memory runs out. */
static char *done_said(const sign_ins_page *page) {
    return joined(CHANGES[page->running].done, page->wanted, CHANGES[page->running].done_end);
}

/** Takes what came of a change that ended, after which the list is another one; 0 when memory runs out. */
static int take_change(sign_ins_page *page) {
    spisor_program_answer came;
    if (!is_changing(page)) {
        return 1;
    }
    if (!spisor_program_look_at_answer(page->changes[page->running], &came)) {
        return 0;
    }
    int is_over = came.state != SPISOR_PROGRAM_ASKING;
    if (came.state == SPISOR_PROGRAM_ANSWERED) {
        take_news(&page->news, done_said(page), TERMINAL_ROLE_TEXT);
    } else if (is_over) {
        take_news(&page->news, refusal_said(came.refusal), TERMINAL_ROLE_DANGER_TEXT);
    }
    spisor_program_free_answer(&came);
    if (is_over) {
        forget_wanted(page);
        page_question_again(&page->list);
    }
    return !is_over || page->news.text != NULL;
}

static int tell_changing(const sign_ins_page *page) {
    char *said = is_changing(page) ? joined(CHANGES[page->running].running, page->wanted, ".") : NULL;
    if (said != NULL) {
        page->writer->status(page->writer->context, said, TERMINAL_ROLE_TEXT_MUTED);
    }
    spisor_memory_release(said);
    return said != NULL || !is_changing(page);
}

static int tell_sign_ins(sign_ins_page *page) {
    spisor_program_answer known;
    if (!take_change(page) || !page_question_bring(&page->list, &page->opencode, &OPENCODE_SIGN_INS, &known)) {
        return 0;
    }
    page->writer->key(page->writer->context, AGAIN_KEY, "look again");
    int is_whole = tell_known(page->writer, &known) && tell_changing(page);
    spisor_program_free_answer(&known);
    tell_news(&page->news, page->writer);
    return is_whole;
}

/* The question before one goes. */

static int tell_question(const sign_ins_page *page) {
    static const page_reply REPLIES[] = {{KEEP_ROW, "Stay signed in"}, {SIGN_OUT_ROW, "Sign out"}};
    const terminal_writer *writer = page->writer;
    writer->title(writer->context, "Sign out", "");
    if (page->asked_about == NULL) {
        writer->text(writer->context, "No account was picked.", TERMINAL_ROLE_TEXT_MUTED);
        return 1;
    }
    char *account = account_said(page->asked_about);
    char *question = account == NULL ? NULL : joined("Sign out of ", account, "?");
    spisor_memory_release(account);
    if (question == NULL) {
        return 0;
    }
    writer->text(writer->context, question, TERMINAL_ROLE_TEXT);
    writer->text(writer->context, "OpenCode forgets this account. To use it again you have to sign in anew.",
                 TERMINAL_ROLE_WARNING_TEXT);
    tell_replies(writer, REPLIES, sizeof REPLIES / sizeof *REPLIES);
    spisor_memory_release(question);
    return 1;
}

static spisor_status tell(void *context, const char *name) {
    sign_ins_page *page = context;
    if (strcmp(name, SIGN_OUT_PAGE) == 0) {
        return tell_question(page) ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
    }
    if (strcmp(name, SIGN_INS_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    page->writer->title(page->writer->context, "Sign-ins", "");
    if (page->opencode.binary == NULL) {
        page->writer->text(page->writer->context,
                           "OpenCode's command line was not found, and it alone knows your sign-ins. Install it, and open a new terminal.",
                           TERMINAL_ROLE_WARNING_TEXT);
        return SPISOR_OK;
    }
    return tell_sign_ins(page) ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

/* The keys. */

/** Has OpenCode change the account of sign_in; 0 when memory runs out. */
static int start_change(sign_ins_page *page, sign_in_change change, const cJSON *sign_in) {
    cJSON *words = sign_in_words(sign_in);
    char *wanted = account_said(sign_in);
    spisor_program_asker **asker = &page->changes[change];
    if (*asker == NULL) {
        *asker = spisor_program_open_asker(&page->opencode, CHANGES[change].question);
    }
    int is_ready = words != NULL && wanted != NULL && *asker != NULL;
    if (is_ready) {
        page->running = change;
        page->wanted = wanted;
        spisor_program_ask(*asker, words);
    } else {
        spisor_memory_release(wanted);
    }
    cJSON_Delete(words);
    return is_ready;
}

/** Copies the saved account called row into *found, NULL where the list has it no more; 0 when memory runs out. */
static int find_account(sign_ins_page *page, const char *row, cJSON **found) {
    spisor_program_answer known;
    const cJSON *sign_in;
    int is_whole = 1;
    *found = NULL;
    if (!page_question_look(&page->list, &known)) {
        return 0;
    }
    cJSON_ArrayForEach(sign_in, page_question_value(&known)) {
        int is_named = can_name_account(sign_in);
        char *id = is_named ? row_of(sign_in) : NULL;
        int is_it = id != NULL && strcmp(id, row) == 0;
        is_whole = is_whole && (id != NULL || !is_named);
        spisor_memory_release(id);
        if (is_it) {
            *found = cJSON_Duplicate(sign_in, 1);
            is_whole = *found != NULL;
            break;
        }
    }
    spisor_program_free_answer(&known);
    return is_whole;
}

static void forget_asked_about(sign_ins_page *page) {
    cJSON_Delete(page->asked_about);
    page->asked_about = NULL;
}

/** Asks whether to sign out of account, which is taken. */
static void ask_about(sign_ins_page *page, cJSON *account) {
    forget_asked_about(page);
    page->asked_about = account;
    page->writer->go(page->writer->context, SIGN_OUT_PAGE);
}

/** Does what key stands for on the account called row, unless one is being changed; 0 when memory runs out. */
static int take_account(sign_ins_page *page, const char *row, const char *key) {
    cJSON *account = NULL;
    int is_done = is_changing(page) || find_account(page, row, &account);
    if (account == NULL) {
        return is_done;
    }
    if (is_true(account, "isUsed") || strcmp(key, SIGN_OUT_KEY) == 0) {
        ask_about(page, account);
        return 1;
    }
    is_done = start_change(page, SIGN_IN_USED, account);
    cJSON_Delete(account);
    return is_done;
}

static spisor_status reply(sign_ins_page *page, const char *row) {
    int is_sign_out = strcmp(row, SIGN_OUT_ROW) == 0 && page->asked_about != NULL && !is_changing(page);
    if (!is_sign_out && strcmp(row, KEEP_ROW) != 0) {
        return SPISOR_OK;
    }
    return !is_sign_out || start_change(page, SIGN_IN_ENDED, page->asked_about) ? page->writer->back(page->writer->context)
                                                                              : SPISOR_OUT_OF_MEMORY;
}

/**
 * Has OpenCode sign in to a provider, with the terminal handed over to it, so that nothing typed there passes through
 * here; 0 when memory runs out. What came of it is seen in the list, which is asked anew however it ended.
 */
static int add_sign_in(sign_ins_page *page) {
    static const char *const WORDS[] = {"auth", "login"};
    const terminal_writer *writer = page->writer;
    cJSON *words = cJSON_CreateStringArray(WORDS, sizeof WORDS / sizeof *WORDS);
    cJSON *refusal = NULL;
    int exit_code = 0;
    if (words == NULL) {
        return 0;
    }
    if (writer->hand_over(writer->context) != SPISOR_OK) {
        take_news(&page->news, spisor_memory_duplicate_text("The terminal could not be handed over, so nothing was started."),
                  TERMINAL_ROLE_DANGER_TEXT);
    } else if (!cli_run_command(page->opencode.binary, words, page->opencode.environment, NULL, &exit_code, &refusal)) {
        take_news(&page->news, refusal_said(refusal), TERMINAL_ROLE_DANGER_TEXT);
    } else if (exit_code != 0) {
        writer->await_key(writer->context, "Press a key to go back to " LOADER_COMMAND ".");
    }
    cJSON_Delete(refusal);
    cJSON_Delete(words);
    page_question_again(&page->list);
    return 1;
}

static spisor_status chosen(void *context, const char *name, const char *row, const char *key) {
    sign_ins_page *page = context;
    int is_done = 1;
    if (strcmp(name, SIGN_OUT_PAGE) == 0) {
        return strcmp(key, ENTER_KEY) == 0 ? reply(page, row) : SPISOR_OK;
    }
    if (strcmp(name, SIGN_INS_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    forget_news(&page->news);
    if (strcmp(key, AGAIN_KEY) == 0) {
        page_question_again(&page->list);
    } else if (strcmp(row, SIGN_IN_ROW) == 0) {
        is_done = add_sign_in(page);
    } else if (strcmp(key, ENTER_KEY) == 0 || strcmp(key, SIGN_OUT_KEY) == 0) {
        is_done = take_account(page, row, key);
    }
    return is_done ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

static spisor_status filled(void *context, const char *name, const char *field, const char *value) {
    (void)context, (void)name, (void)field, (void)value;
    return SPISOR_MALFORMED;
}

static spisor_status left(void *context, const char *name) {
    sign_ins_page *page = context;
    if (strcmp(name, SIGN_OUT_PAGE) == 0) {
        forget_asked_about(page);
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
    const sign_ins_page *page = context;
    page->writer->changed(page->writer->context);
}

void sign_ins_page_start(sign_ins_page *page, const char *binary, const cJSON *environment) {
    memset(page, 0, sizeof *page);
    page->opencode = (spisor_program_asked_place){binary, environment, NULL, page, take_answer};
    page->program = (terminal_program){(uint32_t)sizeof page->program, page, tell, chosen, filled, left, draw};
}

int sign_ins_page_is_changing(const sign_ins_page *page) {
    return is_changing(page) && page_change_runs(page->changes[page->running]);
}

void sign_ins_page_end(sign_ins_page *page, unsigned patience_milliseconds) {
    if (is_changing(page)) {
        page_change_words words = {joined(CHANGES[page->running].running, page->wanted, ""), done_said(page)};
        page_change_finish(page->changes[page->running], words, patience_milliseconds);
    }
    for (size_t index = 0; index < SIGN_IN_CHANGE_COUNT; index++) {
        spisor_program_close_asker(page->changes[index]);
    }
    page_question_end(&page->list);
    forget_wanted(page);
    forget_asked_about(page);
    forget_news(&page->news);
}
