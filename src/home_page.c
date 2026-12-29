#include "home_page.h"

#include <stdio.h>
#include <string.h>

#include "default_model.h"
#include "models_page.h"
#include "opencode.h"
#include "opencode_answers.h"
#include "page_news.h"
#include "session_words.h"
#include "sessions_page.h"
#include "shared_pages.h"
#include "sign_ins.h"
#include "sign_ins_page.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"
#include "start_page.h"

#define ENTER_KEY "enter"
#define AGAIN_KEY "r"
#define CONTINUE_ROW "continue"
#define WORDS_SIZE 128

static const spisor_program_question *const QUESTIONS[HOME_QUESTION_COUNT] = {
    [HOME_SERVICE] = &OPENCODE_SERVICE,   [HOME_SESSIONS] = &OPENCODE_SESSIONS, [HOME_USAGE] = &OPENCODE_USAGE,
    [HOME_SIGN_INS] = &OPENCODE_SIGN_INS, [HOME_AGENTS] = &OPENCODE_AGENTS,
};

/** What is known when the page is told. */
typedef spisor_program_answer home_answers[HOME_QUESTION_COUNT];

/** What OpenCode starts with, or in `unread` why its settings do not tell. */
typedef struct home_start {
    default_model model;
    char *unread;
} home_start;

static double number_of(const cJSON *object, const char *name) {
    return cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(object, name));
}

/* What is asked, and when. */

/**
 * Whether index may be asked now. The state of the service comes first, so that it is told as it was found, then one
 * command that starts it, and the others once it runs.
 */
static int is_due(const home_answers known, home_question index) {
    return index == HOME_SERVICE || (page_question_is_over(&known[HOME_SERVICE]) &&
                                     (index == HOME_SESSIONS || page_question_is_over(&known[HOME_SESSIONS])));
}

static void free_answers(home_answers known, int count) {
    for (int index = 0; index < count; index++) {
        spisor_program_free_answer(&known[index]);
    }
}

static void ask_anew(home_page *page) {
    for (int index = 0; index < HOME_QUESTION_COUNT; index++) {
        page_question_again(&page->questions[index]);
    }
    page->is_service_told_anew = 0;
}

static void look_at_changes(home_page *page) {
    int is_changing = page->is_changing != NULL && page->is_changing(page->changing);
    if (page->was_changing && !is_changing) {
        ask_anew(page);
    }
    page->was_changing = is_changing;
}

/** Has the service told anew once a command that starts it is over. */
static void look_at_started_service(home_page *page, const home_answers known) {
    if (!page->is_service_told_anew && page->questions[HOME_SESSIONS].is_asked && page_question_is_over(&known[HOME_SESSIONS])) {
        page->is_service_told_anew = 1;
        page_question_again(&page->questions[HOME_SERVICE]);
    }
}

/** Asks what is due and copies what is known for free_answers; 0 with nothing to free when memory runs out. */
static int bring_answers(home_page *page, home_answers known) {
    look_at_changes(page);
    for (int index = 0; index < HOME_QUESTION_COUNT; index++) {
        page_question *question = &page->questions[index];
        int is_brought = question->is_asked || is_due(known, index)
                             ? page_question_bring(question, &page->opencode, QUESTIONS[index], &known[index])
                             : page_question_look(question, &known[index]);
        if (!is_brought) {
            free_answers(known, index);
            return 0;
        }
    }
    look_at_started_service(page, known);
    return 1;
}

/* What is said of each. */

static const char *service_said(const cJSON *service, char text[WORDS_SIZE]) {
    if (cJSON_IsNull(service)) {
        return "not running";
    }
    snprintf(text, WORDS_SIZE, "running at %.80s, shared by all windows", service->valuestring);
    return text;
}

static const char *plural(double count) {
    return count == 1 ? "" : "s";
}

/** Writes count tokens in the largest unit they fill. */
static void tokens_said(char *text, size_t size, double count) {
    if (count >= 1e6) {
        snprintf(text, size, "%.1f M", count / 1e6);
    } else if (count >= 1e3) {
        snprintf(text, size, "%.1f k", count / 1e3);
    } else {
        snprintf(text, size, "%.0f", count);
    }
}

static const char *usage_said(const cJSON *usage, char text[WORDS_SIZE]) {
    char tokens[32];
    double sessions = number_of(usage, "sessions");
    double cost = number_of(usage, "cost");
    int is_below_a_cent = cost > 0 && cost < 0.01;
    tokens_said(tokens, sizeof tokens, number_of(usage, "tokens"));
    snprintf(text, WORDS_SIZE, "%.0f session%s, %s tokens, %s$%.2f as OpenCode counts it", sessions, plural(sessions), tokens,
             is_below_a_cent ? "under " : "", is_below_a_cent ? 0.01 : cost);
    return text;
}

static const char *sessions_said(const cJSON *sessions, char text[WORDS_SIZE]) {
    int count = cJSON_GetArraySize(sessions);
    snprintf(text, WORDS_SIZE, "%s%d for this folder", count >= OPENCODE_MOST_SESSIONS ? "at least " : "", count);
    return text;
}

static const char *sign_ins_said(const cJSON *sign_ins, char text[WORDS_SIZE]) {
    int count = cJSON_GetArraySize(sign_ins);
    snprintf(text, WORDS_SIZE, "%d sign-in%s", count, plural(count));
    return text;
}

/* The rows. */

/** Tells a row whose Enter does what does says; id NULL for one the cursor is never on. */
static void tell_row_that(const terminal_writer *writer, const char *id, const char *label, terminal_cell cell,
                          const char *about, const char *does) {
    const terminal_key take = {ENTER_KEY, does};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = id;
    row.label = label;
    row.cells = &cell;
    row.cell_count = 1;
    row.about = about;
    row.keys = &take;
    row.key_count = id == NULL ? 0 : 1;
    writer->row(writer->context, &row);
}

static void tell_row(const terminal_writer *writer, const char *id, const char *label, terminal_cell cell, const char *about) {
    tell_row_that(writer, id, label, cell, about, "open");
}

/**
 * Tells what say makes of the answer there is, or that there is none; id is the page the row opens, NULL for none. Why
 * there is none is told with a row the cursor can be on, for any other by tell_reasons.
 */
static void tell_answer(const terminal_writer *writer, const char *id, const char *label, const spisor_program_answer *known,
                        const char *(*say)(const cJSON *value, char text[WORDS_SIZE])) {
    char text[WORDS_SIZE];
    const cJSON *value = page_question_value(known);
    int has_failed = known->state == SPISOR_PROGRAM_ASKING_FAILED;
    const char *said = value != NULL ? say(value, text) : has_failed ? "OpenCode did not answer" : "asking";
    char *about = has_failed && id != NULL ? refusal_said(known->refusal) : NULL;
    uint32_t role = has_failed ? TERMINAL_ROLE_WARNING_TEXT : value == NULL ? TERMINAL_ROLE_TEXT_MUTED : TERMINAL_ROLE_TEXT;
    tell_row(writer, id, label, (terminal_cell){said, role}, about);
    spisor_memory_release(about);
}

/** Reads what OpenCode starts with, anew each time, for free_start; 0 with nothing to free when memory runs out. */
static int read_start(const home_page *page, home_start *start) {
    cJSON *refusal = NULL;
    memset(start, 0, sizeof *start);
    int is_read = read_default_model(page->home, &start->model, &refusal);
    start->unread = is_read || refusal == NULL ? NULL : refusal_said(refusal);
    cJSON_Delete(refusal);
    return is_read || start->unread != NULL;
}

static void free_start(home_start *start) {
    spisor_memory_release(start->unread);
    free_default_model(&start->model);
}

/** Tells, above the rows, what is wrong with those the cursor is never on. */
static void tell_reasons(const terminal_writer *writer, const home_answers known, const home_start *start) {
    static const home_question TOLD[] = {HOME_SERVICE, HOME_USAGE};
    for (size_t index = 0; index < sizeof TOLD / sizeof *TOLD; index++) {
        if (known[TOLD[index]].state == SPISOR_PROGRAM_ASKING_FAILED) {
            tell_refusal(writer, known[TOLD[index]].refusal, TERMINAL_ROLE_WARNING_TEXT);
        }
    }
    if (start->unread != NULL) {
        writer->text(writer->context, start->unread, TERMINAL_ROLE_WARNING_TEXT);
    }
}

static void tell_start(const terminal_writer *writer, const home_start *start) {
    const char *name = start->model.name;
    terminal_cell cell = {name == NULL ? "OpenCode picks the model" : name, TERMINAL_ROLE_TEXT};
    if (start->unread != NULL) {
        cell = (terminal_cell){"its settings could not be read", TERMINAL_ROLE_WARNING_TEXT};
    }
    tell_row_that(writer, START_PAGE, "Start", cell, "A project's own settings may name another model.", "start");
}

/** Tells the session that was used last, nothing where there is none; 0 when memory runs out. */
static int tell_continue(const terminal_writer *writer, const cJSON *sessions) {
    const cJSON *last = cJSON_GetArrayItem(sessions, 0);
    char age[SESSION_AGE_SIZE];
    if (last == NULL) {
        return 1;
    }
    session_age(age, last);
    const char *parts[] = {"\"", session_title(last), "\", ", age};
    char *said = spisor_joined_text(parts, 4);
    if (said == NULL) {
        return 0;
    }
    tell_row_that(writer, CONTINUE_ROW, "Continue", (terminal_cell){said, TERMINAL_ROLE_TEXT}, NULL, "go on with it");
    spisor_memory_release(said);
    return 1;
}

static void tell_column(const terminal_writer *writer, const char *label) {
    terminal_column column = SPISOR_INIT(terminal_column);
    column.label = label;
    writer->column(writer->context, &column);
}

static const char *own_model(const cJSON *agent) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(agent, "model"));
}

static int has_own_models(const cJSON *agents) {
    const cJSON *agent;
    cJSON_ArrayForEach(agent, agents) {
        if (own_model(agent) != NULL) {
            return 1;
        }
    }
    return 0;
}

static void tell_agent(const terminal_writer *writer, const cJSON *agent) {
    const char *model = own_model(agent);
    const char *name = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(agent, "name"));
    if (model != NULL) {
        tell_row(writer, NULL, name, (terminal_cell){model, TERMINAL_ROLE_TEXT}, NULL);
    }
}

static void tell_agents(const terminal_writer *writer, const spisor_program_answer *known) {
    const cJSON *agents = page_question_value(known);
    const cJSON *agent;
    int has_failed = known->state == SPISOR_PROGRAM_ASKING_FAILED;
    if (!has_own_models(agents) && !has_failed) {
        return;
    }
    writer->heading(writer->context, "Agents with a model of their own");
    if (has_failed) {
        tell_refusal(writer, known->refusal, TERMINAL_ROLE_WARNING_TEXT);
    }
    tell_column(writer, "Agent");
    tell_column(writer, "Model");
    cJSON_ArrayForEach(agent, agents) {
        tell_agent(writer, agent);
    }
}

static void tell_columns(const terminal_writer *writer) {
    tell_column(writer, "OpenCode");
    tell_column(writer, "How it stands");
}

/** Tells how OpenCode stands; 0 when memory runs out. */
static int tell_opencode(const home_page *page, const home_answers known) {
    const terminal_writer *writer = page->writer;
    home_start start;
    if (!read_start(page, &start)) {
        return 0;
    }
    tell_reasons(writer, known, &start);
    tell_columns(writer);
    tell_answer(writer, NULL, "Background service", &known[HOME_SERVICE], service_said);
    tell_answer(writer, NULL, "Last 7 days", &known[HOME_USAGE], usage_said);
    tell_start(writer, &start);
    free_start(&start);
    int is_whole = tell_continue(writer, page_question_value(&known[HOME_SESSIONS]));
    tell_answer(writer, SESSIONS_PAGE, "Sessions", &known[HOME_SESSIONS], sessions_said);
    tell_answer(writer, SIGN_INS_PAGE, "Sign-ins", &known[HOME_SIGN_INS], sign_ins_said);
    return is_whole;
}

static int tell_known(const home_page *page, const home_answers known) {
    const terminal_writer *writer = page->writer;
    int is_there = page->opencode.binary != NULL;
    int is_whole = !is_there || tell_opencode(page, known);
    if (!is_there) {
        tell_columns(writer);
    }
    tell_row(writer, MODELS_PAGE, "Models", (terminal_cell){"what OpenCode starts with", TERMINAL_ROLE_TEXT_MUTED}, NULL);
    tell_row(writer, PROVIDER_PAGES "providers", "Providers", (terminal_cell){"yours, for every program", TERMINAL_ROLE_TEXT_MUTED},
             NULL);
    tell_row(writer, PLUGIN_PAGES "plugins", "Plugins", (terminal_cell){"those of spisor", TERMINAL_ROLE_TEXT_MUTED}, NULL);
    tell_agents(writer, &known[HOME_AGENTS]);
    return is_whole;
}

static spisor_status tell(void *context, const char *name) {
    home_page *page = context;
    home_answers known = {{0}};
    if (strcmp(name, HOME_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    page->writer->title(page->writer->context, "OpenCode", "");
    page->writer->key(page->writer->context, AGAIN_KEY, "look again");
    if (page->opencode.binary == NULL) {
        page->writer->text(page->writer->context, "OpenCode's command line was not found. Install it, and open a new terminal.",
                           TERMINAL_ROLE_WARNING_TEXT);
    } else if (!bring_answers(page, known)) {
        return SPISOR_OUT_OF_MEMORY;
    }
    int is_whole = tell_known(page, known);
    free_answers(known, HOME_QUESTION_COUNT);
    return is_whole ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

/** Has OpenCode go on with the session that was used last; 0 when memory runs out. */
static int continue_last(home_page *page) {
    spisor_program_answer known;
    if (!page_question_look(&page->questions[HOME_SESSIONS], &known)) {
        return 0;
    }
    const cJSON *last = cJSON_GetArrayItem(page_question_value(&known), 0);
    int is_whole = last == NULL ||
                   wish_session(page->wish, cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(last, "id")));
    spisor_program_free_answer(&known);
    return is_whole;
}

static spisor_status chosen(void *context, const char *name, const char *row, const char *key) {
    home_page *page = context;
    if (strcmp(name, HOME_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    if (strcmp(key, AGAIN_KEY) == 0) {
        ask_anew(page);
    }
    if (strcmp(key, ENTER_KEY) != 0) {
        return SPISOR_OK;
    }
    if (strcmp(row, CONTINUE_ROW) == 0) {
        return continue_last(page) ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
    }
    ask_anew(page);
    return page->writer->go(page->writer->context, row);
}

static spisor_status filled(void *context, const char *name, const char *field, const char *value) {
    (void)context, (void)name, (void)field, (void)value;
    return SPISOR_MALFORMED;
}

static spisor_status left(void *context, const char *name) {
    home_page *page = context;
    (void)name;
    for (int index = 0; index < HOME_QUESTION_COUNT; index++) {
        page_question_leave(&page->questions[index]);
    }
    page->is_service_told_anew = 0;
    return SPISOR_OK;
}

static spisor_status draw(void *context, const char *name, const char *area, uint32_t columns, uint32_t lines) {
    (void)context, (void)name, (void)area, (void)columns, (void)lines;
    return SPISOR_OK;
}

static void take_answer(void *context) {
    const home_page *page = context;
    page->writer->changed(page->writer->context);
}

void home_page_start(home_page *page, start_wish *wish, const char *binary, const cJSON *environment, const char *home) {
    memset(page, 0, sizeof *page);
    page->wish = wish;
    page->home = home;
    page->opencode = (spisor_program_asked_place){binary, environment, NULL, page, take_answer};
    page->program = (terminal_program){(uint32_t)sizeof page->program, page, tell, chosen, filled, left, draw};
}

void home_page_end(home_page *page) {
    for (int index = 0; index < HOME_QUESTION_COUNT; index++) {
        page_question_end(&page->questions[index]);
    }
}
