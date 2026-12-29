#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "models_scene.h"

#include "allocation_failure.h"
#include "spisor/file.h"
#include "spisor/json_allocation.h"
#include "settled_question.h"
#include "start_page.h"

/** @file The page `start` over a stand-in for OpenCode and one for the providers: when it starts, and what it asks before. */

#define AGENTS "debug-agents"
#define MODELS "models"
#define AGENTS_CALL "debug agents\n"
#define MODELS_CALL "models\n"
#define STATE "opencode/model.json"
#define LISTED "cloud/big\ncloud/small\nforebay/plum:one\nforebay/plum:gone\n"
#define PLAIN_AGENT "{\"id\": \"build\", \"name\": \"Build\", \"mode\": \"primary\"}"
#define AGENT_WITH(model) "[{\"id\": \"build\", \"name\": \"Build\", \"mode\": \"primary\", \"model\": " model "}]"
#define REPLIES "row Choose another model\nrow Let OpenCode decide\nrow Go back\n"

typedef struct start_scene_state {
    scene base;
    start_page page;
    start_wish wish;
    int times_left;
} start_scene_state;

static start_scene_state start;

static void leave_pages(void *context) {
    (void)context;
    start.times_left++;
}

static void remove_told(const char *name) {
    static const char *const ENDINGS[] = {".out", ".err", ".code", ".hang", ".started", ".go"};
    char file[64];
    for (size_t index = 0; index < sizeof ENDINGS / sizeof *ENDINGS; index++) {
        snprintf(file, sizeof file, "%s%s", name, ENDINGS[index]);
        remove_file(file);
    }
}

static void begin_start(const char *settings) {
    memset(&start, 0, sizeof start);
    start_scene(&start.base, settings);
    remove_told(AGENTS);
    remove_told(MODELS);
    remove_file("calls");
    remove_file(STATE);
    CHECK(spisor_make_directories(SCRATCH_PATH "/opencode") == SPISOR_OK);
    write_file(AGENTS ".out", "[" PLAIN_AGENT "]");
    write_file(MODELS ".out", LISTED);
    cJSON_AddStringToObject(start.base.environment, "TOLD_APPLICATION_FOLDER", SCRATCH_PATH);
    cJSON_AddStringToObject(start.base.environment, "XDG_STATE_HOME", SCRATCH_PATH);
    start.wish.leave = leave_pages;
    start_page_start(&start.page, &start.base.page, &start.wish, OPENCODE_PATH, start.base.environment);
    start.page.writer = &start.base.book.writer;
    CHECK(spisor_program_add_page_part(&start.base.shared.table, (spisor_program_page_part){START_PAGE, &start.page.program}));
}

static void end_start(void) {
    settle_question(&start.page.agents);
    settle_question(&start.page.list);
    book_end(&start.base.book);
    start_page_end(&start.page);
    cJSON_Delete(start.wish.words);
    end_scene(&start.base);
}

/** Follows the page until it says text, or for as long as book_wait waits for each of a few changes. */
static void wait_until_told(const char *text) {
    for (int change = 0; change < 8 && strstr(start.base.book.sheet, text) == NULL; change++) {
        book_wait(&start.base.book);
    }
    book_expect(&start.base.book, text);
}

static void expect_started(int is_started) {
    CHECK(start.times_left == is_started && (start.wish.words != NULL) == is_started);
    CHECK(cJSON_GetArraySize(start.wish.words) == 0);
}

/** Expects a start over settings to ask nothing. */
static void expect_start(const char *settings, const char *agents, const char *recent) {
    begin_start(settings);
    write_file(AGENTS ".out", agents);
    if (recent != NULL) {
        write_file(STATE, recent);
    }
    book_open(&start.base.book, START_PAGE);
    book_expect(&start.base.book, "text Looking whether the model OpenCode starts with is still there.");
    wait_until_told("text Starting OpenCode.\n");
    expect_started(1);
    expect_file("calls", AGENTS_CALL MODELS_CALL, "one after the other");
    end_start();
}

static void what_is_there_starts_at_once(void) {
    expect_start("{}", "[" PLAIN_AGENT "]", NULL);
    expect_start("{\"model\": \"cloud/big\"}", "[" PLAIN_AGENT "]", NULL);
    expect_start("{\"model\": \"forebay/plum:one#high\"}", "[" PLAIN_AGENT "]", NULL);
    expect_start("{\"model\": \"forebay/one\"}", AGENT_WITH("{\"providerID\": \"cloud\", \"id\": \"small\"}"), NULL);
    expect_start("{}", "[" PLAIN_AGENT "]", "{\"recent\": [{\"providerID\": \"cloud\", \"modelID\": \"small\"}]}");
    expect_start("{}", "[" PLAIN_AGENT "]", "{\"recent\": [{\"odd\": 1}]");
}

/** Expects a start over what is told to ask, saying gone and what OpenCode would do. */
static void expect_question(const char *settings, const char *agents, const char *recent, const char *gone, const char *outcome) {
    begin_start(settings);
    write_file(AGENTS ".out", agents);
    if (recent != NULL) {
        write_file(STATE, recent);
    }
    book_open(&start.base.book, START_PAGE);
    wait_until_told(gone);
    book_expect(&start.base.book, outcome);
    expect_started(0);
}

static void a_model_that_is_gone_is_asked_about(void) {
    expect_question("{\"model\": \"cloud/old\"}", "[" PLAIN_AGENT "]", NULL,
                    "text cloud/old, which OpenCode was to start with, is not offered any more.\n",
                    "text OpenCode would start with cloud/big instead.\n");
    book_expect(&start.base.book, REPLIES);
    book_choose(&start.base.book, "start");
    expect_started(1);
    end_start();
    expect_question("{}", "[" PLAIN_AGENT "]", "{\"recent\": [{\"providerID\": \"cloud\", \"modelID\": \"old\"}]}",
                    "text cloud/old, which OpenCode was to start with, is not offered any more.\n", REPLIES);
    end_start();
}

/** opencode-proxy goes on listing in OpenCode what a provider took back. */
static void a_model_a_provider_took_back_is_asked_about(void) {
    expect_question("{\"model\": \"forebay/plum:gone\"}", "[" PLAIN_AGENT "]", NULL,
                    "text forebay/plum:gone, which OpenCode was to start with, is not offered any more.\n",
                    "text OpenCode still lists it and would start with it, but what is sent to it is refused.\n");
    end_start();
}

static void a_provider_that_has_not_said_is_waited_for(void) {
    begin_start("{\"model\": \"forebay/plum:one\"}");
    stand_in.has_said = 0;
    book_open(&start.base.book, START_PAGE);
    book_wait(&start.base.book);
    book_wait(&start.base.book);
    book_expect(&start.base.book, "text Looking whether");
    expect_started(0);
    stand_in.has_said = 1;
    CHECK(start.base.page.chooser.changed(start.base.page.chooser.context) == SPISOR_OK);
    wait_until_told("text Starting OpenCode.\n");
    expect_started(1);
    end_start();
}

/** The page `models` changes the user's model and not the one of an agent. */
static void the_model_of_an_agent_is_changed_elsewhere(void) {
    expect_question("{\"model\": \"cloud/big\"}", AGENT_WITH("{\"providerID\": \"cloud\", \"id\": \"old\"}"), NULL,
                    "text cloud/old, the model of the agent Build, is not offered any more.\n",
                    "text OpenCode would start with cloud/big instead.\n");
    book_expect(&start.base.book, "row Go back\nrow Let OpenCode decide\n");
    book_expect_not(&start.base.book, "row Choose another");
    end_start();
}

static void a_subagent_starts_no_session(void) {
    expect_start("{\"default_agent\": \"helper\"}",
                 "[" PLAIN_AGENT ", {\"id\": \"helper\", \"mode\": \"subagent\", \"model\": {\"providerID\": \"cloud\", "
                 "\"id\": \"old\"}}]",
                 NULL);
}

static void without_any_model_it_says_what_to_do(void) {
    begin_start("{\"model\": \"cloud/old\"}");
    write_file(MODELS ".out", "");
    book_open(&start.base.book, START_PAGE);
    wait_until_told("text OpenCode has no other model on offer. Sign in to a service or add a provider first.\n");
    end_start();
}

static void another_model_is_chosen_and_then_started_with(void) {
    expect_question("{\"model\": \"cloud/old\"}", "[" PLAIN_AGENT "]", NULL, "text cloud/old", REPLIES);
    book_choose(&start.base.book, "another");
    check_text(book_page(&start.base.book), MODELS_PAGE, "where one is chosen");
    book_choose(&start.base.book, "default");
    book_choose(&start.base.book, "picked");
    expect_started(0);
    book_escape(&start.base.book);
    wait_until_told("text Starting OpenCode.\n");
    expect_started(1);
    end_start();
}

/** Expects a list that cannot be read, or settings, to be told with a way on that is not taken unasked. */
static void expect_unknown(const char *said) {
    book_open(&start.base.book, START_PAGE);
    wait_until_told("text So nobody can say whether the model OpenCode starts with is still there.");
    book_expect(&start.base.book, said);
    book_expect(&start.base.book, "row Look again\nrow Start OpenCode anyway\nrow Go back\n");
    expect_started(0);
}

static void a_list_that_cannot_be_read_is_told(void) {
    begin_start("{\"model\": \"cloud/big\"}");
    write_file(MODELS ".code", "1");
    write_file(MODELS ".err", "no network\n");
    expect_unknown("no network");
    remove_told(MODELS);
    write_file(MODELS ".out", LISTED);
    book_choose(&start.base.book, "again");
    wait_until_told("text Starting OpenCode.\n");
    expect_started(1);
    end_start();
    begin_start("{\"model\": ");
    expect_unknown(SECOND);
    book_choose(&start.base.book, "start");
    expect_started(1);
    end_start();
}

static void nobody_has_to_wait(void) {
    begin_start("{}");
    write_file(AGENTS ".hang", "");
    book_open(&start.base.book, START_PAGE);
    book_expect(&start.base.book, "row Go back\nrow Start OpenCode without waiting\n");
    book_choose(&start.base.book, "start");
    expect_started(1);
    write_file(AGENTS ".go", "");
    end_start();
}

static void without_opencode_nothing_starts(void) {
    begin_start("{}");
    start.page.opencode.binary = NULL;
    book_open(&start.base.book, START_PAGE);
    book_expect(&start.base.book, "text OpenCode's command line was not found.");
    expect_started(0);
    end_start();
}

/** Has the question told with every allocation failing in turn: it says so, keeps nothing and starts nothing. */
static void memory_that_runs_out_starts_nothing(allocation_failure_mode mode) {
    static const char OUTCOME[] = "text OpenCode would start with cloud/big instead.\n";
    expect_question("{\"model\": \"cloud/old\"}", "[" PLAIN_AGENT "]", NULL, "text cloud/old", OUTCOME);
    page_book *book = &start.base.book;
    spisor_status status = SPISOR_OUT_OF_MEMORY;
    for (uint64_t attempt = 1; status != SPISOR_OK && attempt < 3000; attempt++) {
        book->sheet[0] = '\0';
        book->id_count = 0;
        book->keys[0] = '\0';
        fail_allocation(mode, attempt);
        status = book->program->tell(book->program->context, START_PAGE);
        fail_allocation(mode, 0);
        CHECK(status == SPISOR_OUT_OF_MEMORY || status == SPISOR_OK);
        expect_started(0);
    }
    CHECK(status == SPISOR_OK && strstr(book->sheet, OUTCOME) != NULL);
    end_start();
}

int main(void) {
    spisor_json_use_library_allocator();
    int64_t blocks = spisor_memory_live_blocks();
    what_is_there_starts_at_once();
    a_model_that_is_gone_is_asked_about();
    a_model_a_provider_took_back_is_asked_about();
    a_provider_that_has_not_said_is_waited_for();
    the_model_of_an_agent_is_changed_elsewhere();
    a_subagent_starts_no_session();
    without_any_model_it_says_what_to_do();
    another_model_is_chosen_and_then_started_with();
    a_list_that_cannot_be_read_is_told();
    nobody_has_to_wait();
    without_opencode_nothing_starts();
    memory_that_runs_out_starts_nothing(FAIL_ONE_ALLOCATION);
    memory_that_runs_out_starts_nothing(FAIL_EVERY_LATER_ALLOCATION);
    CHECK(spisor_memory_live_blocks() == blocks);
    return check_summary("start_page_test");
}
