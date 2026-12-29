#include "start_page.h"

#include <string.h>

#include "opencode_answers.h"
#include "opencode_models.h"
#include "page_news.h"
#include "page_reply.h"
#include "recent_models.h"
#include "spisor/allocation.h"
#include "start_model.h"

#define ENTER_KEY "enter"
#define AGAIN_KEY "r"
#define ANOTHER_ROW "another"
#define START_ROW "start"
#define AGAIN_ROW "again"
#define BACK_ROW "back"

/** What is known of the model OpenCode is to start with, for free_facts. */
typedef struct start_facts {
    default_model model;
    char *agent;
    cJSON *recent;
    spisor_program_answer agents;
    spisor_program_answer listed;
    /** `listed` without the models of the user's providers that these no longer offer; NULL while that is not known. */
    cJSON *offered;
    /** Why the user's settings cannot be read, NULL where they can. */
    cJSON *unread;
} start_facts;

static void free_facts(start_facts *facts) {
    free_default_model(&facts->model);
    spisor_memory_release(facts->agent);
    cJSON_Delete(facts->recent);
    spisor_program_free_answer(&facts->agents);
    spisor_program_free_answer(&facts->listed);
    cJSON_Delete(facts->offered);
    cJSON_Delete(facts->unread);
}

/* What is known. */

static int read_settings(const start_page *page, start_facts *facts) {
    const char *home = page->models->home;
    int is_read = read_default_model(home, &facts->model, &facts->unread) &&
                  read_default_agent(home, &facts->agent, &facts->unread);
    facts->recent = recent_models(page->opencode.environment);
    return (is_read || facts->unread != NULL) && facts->recent != NULL;
}

/** @implNote One command after the other, since the first may be what starts OpenCode's service. */
static int bring_answers(start_page *page, start_facts *facts) {
    return page_question_bring(&page->agents, &page->opencode, &OPENCODE_AGENTS, &facts->agents) &&
           (page_question_is_over(&facts->agents)
                ? page_question_bring(&page->list, &page->opencode, &OPENCODE_MODELS, &facts->listed)
                : page_question_look(&page->list, &facts->listed));
}

/** Fills *facts for free_facts, whatever comes back; 0 when memory runs out. */
static int bring_facts(start_page *page, start_facts *facts) {
    int is_settled = 0;
    memset(facts, 0, sizeof *facts);
    if (!read_settings(page, facts) || !bring_answers(page, facts)) {
        return 0;
    }
    if (facts->listed.state != SPISOR_PROGRAM_ANSWERED) {
        return 1;
    }
    facts->offered = models_page_still_offered(page->models, facts->listed.value, &is_settled);
    int is_whole = facts->offered != NULL;
    if (!is_settled) {
        cJSON_Delete(facts->offered);
        facts->offered = NULL;
    }
    return is_whole;
}

/** Why nobody can tell whether the model is there, NULL where one can or an answer is still to come. */
static const cJSON *reason_of(const start_facts *facts) {
    return facts->unread != NULL                                  ? facts->unread
           : facts->agents.state == SPISOR_PROGRAM_ASKING_FAILED ? facts->agents.refusal
           : facts->listed.state == SPISOR_PROGRAM_ASKING_FAILED ? facts->listed.refusal
                                                                  : NULL;
}

/** What a session begins with where OpenCode has offered on offer. */
static start_model model_among(const start_facts *facts, const cJSON *offered) {
    const start_choice choice = {facts->agents.value, facts->agent, facts->model.name, facts->recent, offered};
    return find_start_model(&choice);
}

/* What is told. */

static void tell_text(const start_page *page, const char *text, uint32_t role) {
    page->writer->text(page->writer->context, text, role);
}

/** Tells the count parts as one text; 0 when memory runs out. */
static int tell_parts(const start_page *page, const char *const *parts, size_t count, uint32_t role) {
    char *text = spisor_joined_text(parts, count);
    if (text != NULL) {
        tell_text(page, text, role);
    }
    spisor_memory_release(text);
    return text != NULL;
}

static void tell_asking(const start_page *page) {
    static const page_reply REPLIES[] = {{BACK_ROW, "Go back"}, {START_ROW, "Start OpenCode without waiting"}};
    tell_text(page, "Looking whether the model OpenCode starts with is still there. It starts by itself then.",
              TERMINAL_ROLE_TEXT_MUTED);
    tell_replies(page->writer, REPLIES, sizeof REPLIES / sizeof *REPLIES);
}

static void tell_unknown(const start_page *page, const cJSON *reason) {
    static const page_reply REPLIES[] = {{AGAIN_ROW, "Look again"}, {START_ROW, "Start OpenCode anyway"}, {BACK_ROW, "Go back"}};
    tell_refusal(page->writer, reason, TERMINAL_ROLE_WARNING_TEXT);
    tell_text(page, "So nobody can say whether the model OpenCode starts with is still there. It may take another one.",
              TERMINAL_ROLE_TEXT);
    tell_replies(page->writer, REPLIES, sizeof REPLIES / sizeof *REPLIES);
}

static int tell_gone_model(const start_page *page, const start_model *start) {
    const char *of_user[] = {start->gone, ", which OpenCode was to start with, is not offered any more."};
    const char *of_agent[] = {start->gone, ", the model of the agent ", start->agent, ", is not offered any more."};
    return start->agent == NULL ? tell_parts(page, of_user, 2, TERMINAL_ROLE_WARNING_TEXT)
                                : tell_parts(page, of_agent, 4, TERMINAL_ROLE_WARNING_TEXT);
}

/** Tells what a start comes to when OpenCode decides, taken being what it picks from its own list, NULL for nothing. */
static int tell_outcome(const start_page *page, const char *gone, const char *taken) {
    const char *parts[] = {"OpenCode would start with ", taken, " instead."};
    if (taken == NULL) {
        tell_text(page, "OpenCode has no other model on offer. Sign in to a service or add a provider first.", TERMINAL_ROLE_TEXT);
        return 1;
    }
    if (taken == gone) {
        tell_text(page, "OpenCode still lists it and would start with it, but what is sent to it is refused.", TERMINAL_ROLE_TEXT);
        return 1;
    }
    return tell_parts(page, parts, 3, TERMINAL_ROLE_TEXT);
}

/** @implNote The model of an agent stands in the agent's own settings, which the page `models` does not change. */
static int tell_gone(const start_page *page, const start_model *start, const char *taken) {
    static const page_reply OF_USER[] = {
        {ANOTHER_ROW, "Choose another model"}, {START_ROW, "Let OpenCode decide"}, {BACK_ROW, "Go back"}};
    static const page_reply OF_AGENT[] = {{BACK_ROW, "Go back"}, {START_ROW, "Let OpenCode decide"}};
    if (!tell_gone_model(page, start) || !tell_outcome(page, start->gone, taken)) {
        return 0;
    }
    if (start->agent != NULL) {
        tell_text(page, "To choose another one, change it in the settings of that agent.", TERMINAL_ROLE_TEXT);
        tell_replies(page->writer, OF_AGENT, sizeof OF_AGENT / sizeof *OF_AGENT);
    } else {
        tell_replies(page->writer, OF_USER, sizeof OF_USER / sizeof *OF_USER);
    }
    return 1;
}

static int start_now(start_page *page) {
    static const char *const NO_WORDS[] = {NULL};
    return wish_start(page->wish, NO_WORDS, 0);
}

static int start_or_ask(start_page *page, const start_facts *facts) {
    start_model start = model_among(facts, facts->offered);
    if (start.gone != NULL) {
        return tell_gone(page, &start, model_among(facts, facts->listed.value).taken);
    }
    tell_text(page, "Starting OpenCode.", TERMINAL_ROLE_TEXT_MUTED);
    return start_now(page);
}

static int tell_facts(start_page *page, const start_facts *facts) {
    const cJSON *reason = reason_of(facts);
    if (reason != NULL) {
        tell_unknown(page, reason);
        return 1;
    }
    if (facts->agents.state == SPISOR_PROGRAM_ANSWERED && facts->offered != NULL) {
        return start_or_ask(page, facts);
    }
    tell_asking(page);
    return 1;
}

static spisor_status tell(void *context, const char *name) {
    start_page *page = context;
    start_facts facts;
    if (strcmp(name, START_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    page->writer->title(page->writer->context, "Start OpenCode", "");
    if (page->opencode.binary == NULL) {
        tell_text(page, "OpenCode's command line was not found. Install it, and open a new terminal.", TERMINAL_ROLE_WARNING_TEXT);
        return SPISOR_OK;
    }
    page->writer->key(page->writer->context, AGAIN_KEY, "look again");
    int is_whole = bring_facts(page, &facts) && tell_facts(page, &facts);
    free_facts(&facts);
    return is_whole ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

/* The keys. */

static void look_again(start_page *page) {
    page_question_again(&page->agents);
    page_question_again(&page->list);
}

static spisor_status take_reply(start_page *page, const char *row) {
    if (strcmp(row, START_ROW) == 0) {
        return start_now(page) ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
    }
    if (strcmp(row, ANOTHER_ROW) == 0) {
        return page->writer->go(page->writer->context, MODELS_PAGE);
    }
    if (strcmp(row, AGAIN_ROW) == 0) {
        look_again(page);
    }
    return strcmp(row, BACK_ROW) == 0 ? page->writer->back(page->writer->context) : SPISOR_OK;
}

static spisor_status chosen(void *context, const char *name, const char *row, const char *key) {
    start_page *page = context;
    if (strcmp(name, START_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    if (strcmp(key, AGAIN_KEY) == 0) {
        look_again(page);
    }
    return strcmp(key, ENTER_KEY) == 0 ? take_reply(page, row) : SPISOR_OK;
}

static spisor_status filled(void *context, const char *name, const char *field, const char *value) {
    (void)context, (void)name, (void)field, (void)value;
    return SPISOR_MALFORMED;
}

static spisor_status left(void *context, const char *name) {
    start_page *page = context;
    (void)name;
    page_question_leave(&page->agents);
    page_question_leave(&page->list);
    return SPISOR_OK;
}

static spisor_status draw(void *context, const char *name, const char *area, uint32_t columns, uint32_t lines) {
    (void)context, (void)name, (void)area, (void)columns, (void)lines;
    return SPISOR_OK;
}

static void take_answer(void *context) {
    const start_page *page = context;
    page->writer->changed(page->writer->context);
}

void start_page_start(start_page *page, models_page *models, start_wish *wish, const char *binary, const cJSON *environment) {
    memset(page, 0, sizeof *page);
    page->models = models;
    page->wish = wish;
    page->opencode = (spisor_program_asked_place){binary, environment, NULL, page, take_answer};
    page->program = (terminal_program){(uint32_t)sizeof page->program, page, tell, chosen, filled, left, draw};
}

void start_page_end(start_page *page) {
    page_question_end(&page->agents);
    page_question_end(&page->list);
}
