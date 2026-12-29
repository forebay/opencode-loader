#include "sign_ins_page.h"

#include <string.h>

#include "cli/run_command.h"
#include "opencode.h"
#include "page_change.h"
#include "sign_ins.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

#define USE_KEY "enter"
#define SIGN_IN_ROW "sign-in"
#define AGAIN_KEY "r"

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

/** Tells sign_in, with the key that uses it where it is a saved account OpenCode does not use; 0 when memory runs out. */
static int tell_sign_in(const terminal_writer *writer, const cJSON *sign_in) {
    static const terminal_key USE = {USE_KEY, "use this account"};
    int is_used = is_true(sign_in, "isUsed");
    int is_offered = !is_used && can_name_account(sign_in);
    char *id = is_offered ? row_of(sign_in) : NULL;
    const terminal_cell cells[] = {{text_of(sign_in, "label"), TERMINAL_ROLE_TEXT},
                                   {method_of(sign_in), TERMINAL_ROLE_TEXT},
                                   {is_used ? "in use" : "", TERMINAL_ROLE_TEXT}};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = id;
    row.label = text_of(sign_in, "name");
    row.cells = cells;
    row.cell_count = sizeof cells / sizeof *cells;
    row.keys = &USE;
    row.key_count = is_offered ? 1 : 0;
    if (is_offered && id == NULL) {
        return 0;
    }
    writer->row(writer->context, &row);
    spisor_memory_release(id);
    return 1;
}

/** Tells the row that adds a sign-in. */
static void tell_way_in(const terminal_writer *writer) {
    static const terminal_key SIGN_IN = {USE_KEY, "sign in"};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = SIGN_IN_ROW;
    row.label = "Sign in to a provider";
    row.about = "OpenCode asks here in the terminal which one and how. You are back on this page once it is done.";
    row.keys = &SIGN_IN;
    row.key_count = 1;
    writer->row(writer->context, &row);
}

static int tell_list(const terminal_writer *writer, const cJSON *sign_ins) {
    const cJSON *sign_in;
    int is_whole = 1;
    if (cJSON_GetArraySize(sign_ins) == 0) {
        writer->text(writer->context,
                     "You are signed in to none. Only OpenCode's own providers need it, not those of forebay.",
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

static int is_switching(const sign_ins_page *page) {
    return page->wanted != NULL;
}

static void forget_wanted(sign_ins_page *page) {
    spisor_memory_release(page->wanted);
    page->wanted = NULL;
}

static char *switched_said(const sign_ins_page *page) {
    return joined("OpenCode uses ", page->wanted, " from its next request on, in windows that are open too.");
}

/** Takes what came of a switch that ended, after which the list is another one; 0 when memory runs out. */
static int take_change(sign_ins_page *page) {
    spisor_program_answer came;
    if (!is_switching(page)) {
        return 1;
    }
    if (!spisor_program_look_at_answer(page->change, &came)) {
        return 0;
    }
    int is_over = came.state != SPISOR_PROGRAM_ASKING;
    if (came.state == SPISOR_PROGRAM_ANSWERED) {
        take_news(&page->news, switched_said(page), TERMINAL_ROLE_TEXT);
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

static int tell_switching(const sign_ins_page *page) {
    char *said = is_switching(page) ? joined("Switching to ", page->wanted, ".") : NULL;
    if (said != NULL) {
        page->writer->status(page->writer->context, said, TERMINAL_ROLE_TEXT_MUTED);
    }
    spisor_memory_release(said);
    return said != NULL || !is_switching(page);
}

static int tell_sign_ins(sign_ins_page *page) {
    spisor_program_answer known;
    if (!take_change(page) || !page_question_bring(&page->list, &page->opencode, &OPENCODE_SIGN_INS, &known)) {
        return 0;
    }
    page->writer->key(page->writer->context, AGAIN_KEY, "look again");
    int is_whole = tell_known(page->writer, &known) && tell_switching(page);
    spisor_program_free_answer(&known);
    tell_news(&page->news, page->writer);
    return is_whole;
}

static spisor_status tell(void *context, const char *name) {
    sign_ins_page *page = context;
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

/** Has OpenCode use the account of sign_in; 0 when memory runs out. */
static int switch_to(sign_ins_page *page, const cJSON *sign_in) {
    cJSON *words = sign_in_words(sign_in);
    char *wanted = joined(text_of(sign_in, "label"), " for ", text_of(sign_in, "name"));
    if (page->change == NULL) {
        page->change = spisor_program_open_asker(&page->opencode, &OPENCODE_ACCOUNT_SWITCH);
    }
    int is_ready = words != NULL && wanted != NULL && page->change != NULL;
    if (is_ready) {
        page->wanted = wanted;
        spisor_program_ask(page->change, words);
    } else {
        spisor_memory_release(wanted);
    }
    cJSON_Delete(words);
    return is_ready;
}

/** Uses the account called row where the list still has it, as it may have come anew since; 0 when memory runs out. */
static int use_account(sign_ins_page *page, const char *row) {
    spisor_program_answer known;
    const cJSON *sign_in;
    int is_done = 1;
    if (is_switching(page)) {
        return 1;
    }
    if (!page_question_bring(&page->list, &page->opencode, &OPENCODE_SIGN_INS, &known)) {
        return 0;
    }
    cJSON_ArrayForEach(sign_in, page_question_value(&known)) {
        char *id = can_name_account(sign_in) && !is_true(sign_in, "isUsed") ? row_of(sign_in) : NULL;
        if (id != NULL && strcmp(id, row) == 0) {
            is_done = switch_to(page, sign_in);
        }
        spisor_memory_release(id);
    }
    spisor_program_free_answer(&known);
    return is_done;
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
    if (strcmp(name, SIGN_INS_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    forget_news(&page->news);
    if (strcmp(key, AGAIN_KEY) == 0) {
        page_question_again(&page->list);
    } else if (strcmp(key, USE_KEY) == 0) {
        is_done = strcmp(row, SIGN_IN_ROW) == 0 ? add_sign_in(page) : use_account(page, row);
    }
    return is_done ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

static spisor_status filled(void *context, const char *name, const char *field, const char *value) {
    (void)context, (void)name, (void)field, (void)value;
    return SPISOR_MALFORMED;
}

static spisor_status left(void *context, const char *name) {
    sign_ins_page *page = context;
    (void)name;
    page_question_leave(&page->list);
    forget_news(&page->news);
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
    return page_change_runs(page->change);
}

void sign_ins_page_end(sign_ins_page *page, unsigned patience_milliseconds) {
    if (is_switching(page)) {
        page_change_words words = {joined("Switching to ", page->wanted, ""), switched_said(page)};
        page_change_finish(page->change, words, patience_milliseconds);
    }
    spisor_program_close_asker(page->change);
    page_question_end(&page->list);
    forget_wanted(page);
    forget_news(&page->news);
}
