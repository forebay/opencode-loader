#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "opencode_models_page.h"

#include "allocation.h"
#include "allocation_failure.h"
#include "config_files.h"
#include "page_book.h"
#include "program/page_table.h"
#include "spisor/definition.h"
#include "spisor/json_allocation.h"
#include "settled_question.h"

/** @file The page `opencode-models` over a stand-in for OpenCode, reached from the page `models`, which sets the model. */

#define OUTPUT "models.out"
#define OFFERED "cloud/big-coder\ncloud/vendor/small\r\nplum/stone\n"

typedef struct scene {
    shared_pages shared;
    models_page models;
    opencode_models_page page;
    page_book book;
    cJSON *environment;
} scene;

static scene now;

static spisor_status session(void *context, const runtime_ui_session_argument *argument, runtime_ui_session_answer *answer,
                             spisor_refusal *refusal) {
    (void)context, (void)argument, (void)answer, (void)refusal;
    return SPISOR_OK;
}

static void release_session(void *context, runtime_ui_session_answer *answer) {
    (void)context, (void)answer;
}

static spisor_status resolve(void *context, const runtime_places_resolve_argument *argument, runtime_places_answer *answer,
                             spisor_refusal *refusal) {
    (void)context, (void)argument, (void)answer, (void)refusal;
    return SPISOR_OK;
}

static void release_places(void *context, runtime_places_answer *answer) {
    (void)context, (void)answer;
}

static void release_refusal(void *context, spisor_refusal *refusal) {
    (void)context, (void)refusal;
}

static spisor_status offers(void *context, forebay_pages_handle *pages, forebay_pages_offers_answer *answer,
                            spisor_refusal *refusal) {
    (void)context, (void)pages, (void)answer, (void)refusal;
    return SPISOR_OK;
}

static void release_offers(void *context, forebay_pages_offers_answer *answer) {
    (void)context, (void)answer;
}

static spisor_status take_key(void *context, const char *key, const char *label) {
    (void)context, (void)key, (void)label;
    return SPISOR_OK;
}

static void remove_told(const char *name) {
    char path[1024];
    path_of(path, sizeof path, name);
    remove(path);
}

/** Begins with OpenCode offering offered and settings in the user's file. */
static void start_scene(const char *offered, const char *settings) {
    static const runtime_places_definition PLACES = {sizeof PLACES, NULL, resolve, release_places, release_refusal};
    static runtime_config_definition config;
    static runtime_ui_definition ui;
    static forebay_pages_definition providers;
    ui.session = session;
    ui.release_session_answer = release_session;
    ui.release_refusal = release_refusal;
    providers.offers = offers;
    providers.release_offers_answer = release_offers;
    providers.release_refusal = release_refusal;
    begin(NULL, settings);
    remove_told("calls");
    remove_told("models.code");
    remove_told("models.err");
    write_file(OUTPUT, offered);
    memset(&now, 0, sizeof now);
    now.environment = cJSON_CreateObject();
    cJSON_AddStringToObject(now.environment, "TOLD_APPLICATION_FOLDER", SCRATCH_PATH);
    now.shared.environment = now.environment;
    now.shared.ui = &ui;
    now.shared.places = &PLACES;
    now.shared.provider_service = &providers;
    models_page_start(&now.models, &now.shared, &config, SCRATCH_PATH);
    opencode_models_page_start(&now.page, &now.models, OPENCODE_PATH, now.environment);
    book_start(&now.book);
    now.book.writer.key = take_key;
    now.models.writer = now.page.writer = &now.book.writer;
    spisor_program_start_page_table(&now.shared.table);
    CHECK(spisor_program_add_page_part(&now.shared.table, (spisor_program_page_part){MODELS_PAGE, &now.models.program}));
    CHECK(spisor_program_add_page_part(&now.shared.table, (spisor_program_page_part){OPENCODE_MODELS_PAGE, &now.page.program}));
    now.book.program = &now.shared.table.program;
}

static void end_scene(void) {
    settle_question(&now.page.list);
    book_end(&now.book);
    opencode_models_page_end(&now.page);
    models_page_end(&now.models);
    cJSON_Delete(now.environment);
}

static void open_list(void) {
    book_open(&now.book, MODELS_PAGE);
    book_press(&now.book, "default", "o");
    check_text(book_page(&now.book), OPENCODE_MODELS_PAGE, "the list");
    book_wait(&now.book);
}

static void a_model_opencode_offers_is_what_it_starts_with(void) {
    start_scene(OFFERED, "{\n  // mine\n  \"theme\": \"x\"\n}\n");
    book_open(&now.book, MODELS_PAGE);
    expect_file("calls", NULL, "nothing asks OpenCode before its list is opened");
    open_list();
    book_expect(&now.book, "search Search the models\nheading cloud\nrow big-coder\nrow vendor/small\nheading plum\nrow stone\n");
    book_choose(&now.book, "cloud/vendor/small");
    check_text(book_page(&now.book), MODELS_PAGE, "back on the page");
    book_expect(&now.book, "| cloud/vendor/small |");
    expect_file(SECOND, "{\n  // mine\n  \"theme\": \"x\",\n  \"model\": \"cloud/vendor/small\"\n}\n", "the comment stays");
    expect_file("calls", "models\n", "what OpenCode was asked");
    end_scene();
}

static void what_opencode_would_read_otherwise_is_not_taken(void) {
    start_scene("cloud/big#1\n", "{}");
    open_list();
    book_choose(&now.book, "cloud/big#1");
    check_text(book_page(&now.book), MODELS_PAGE, "back, where it says why");
    book_expect(&now.book, "status OpenCode cannot start with cloud/big#1, since it takes what stands behind # for a variant.");
    expect_file(SECOND, "{}", "nothing was written");
    end_scene();
}

static void only_names_are_told(void) {
    start_scene("a new version is out: see https://x/y\n\n/none\nnone/\ncloud/one", "{}");
    open_list();
    book_expect(&now.book, "heading cloud\nrow one\n");
    CHECK(now.book.id_count == 1);
    end_scene();
}

static void expect_unknown_form(const char *output) {
    start_scene(output, "{}");
    open_list();
    book_expect(&now.book, "text opencode models answered in a form oc does not know.");
    book_expect_not(&now.book, "Sign in to a service first");
    CHECK(now.book.id_count == 0);
    end_scene();
}

static void what_names_no_model_is_told_as_unknown(void) {
    expect_unknown_form("https://opencode.ai/news\n");
    expect_unknown_form("id: cloud/big\nid: cloud/small\n");
    start_scene("https://opencode.ai/news\ncloud/one\ncloud/one\n", "{}");
    open_list();
    book_expect(&now.book, "heading cloud\nrow one\n");
    CHECK(now.book.id_count == 1);
    end_scene();
}

static void no_model_and_a_failure_are_told(void) {
    start_scene("", "{}");
    open_list();
    book_expect(&now.book, "text OpenCode offers no model here. Sign in to a service first.");
    write_file(OUTPUT, OFFERED);
    CHECK(now.page.program.chosen(&now.page, OPENCODE_MODELS_PAGE, "", "r") == SPISOR_OK);
    book_tell(&now.book);
    book_wait(&now.book);
    book_expect(&now.book, "row stone");
    write_file("models.err", "the port is taken\n");
    write_file("models.code", "1");
    book_press(&now.book, "plum/stone", "r");
    book_wait(&now.book);
    book_expect(&now.book, "text opencode models failed: the port is taken. Run `opencode models`");
    book_expect(&now.book, "row stone");
    end_scene();
}

static void without_opencode_nothing_is_asked(void) {
    start_scene(OFFERED, "{}");
    now.page.opencode.binary = NULL;
    book_open(&now.book, OPENCODE_MODELS_PAGE);
    book_expect(&now.book, "text OpenCode's command line was not found");
    expect_file("calls", NULL, "nobody was asked");
    end_scene();
}

static void memory_that_runs_out_is_told(allocation_failure_mode mode) {
    start_scene(OFFERED, "{}");
    open_list();
    spisor_status status = SPISOR_OUT_OF_MEMORY;
    for (uint64_t attempt = 1; status != SPISOR_OK && attempt < 2000; attempt++) {
        int64_t blocks = spisor_memory_live_blocks();
        now.book.sheet[0] = '\0';
        now.book.id_count = 0;
        now.book.keys[0] = '\0';
        fail_allocation(mode, attempt);
        status = now.page.program.tell(&now.page, OPENCODE_MODELS_PAGE);
        fail_allocation(mode, 0);
        CHECK(status == SPISOR_OUT_OF_MEMORY || (status == SPISOR_OK && strstr(now.book.sheet, "row stone") != NULL));
        CHECK(spisor_memory_live_blocks() == blocks);
    }
    CHECK(status == SPISOR_OK);
    end_scene();
}

int main(void) {
    spisor_json_use_library_allocator();
    int64_t blocks = spisor_memory_live_blocks();
    a_model_opencode_offers_is_what_it_starts_with();
    what_opencode_would_read_otherwise_is_not_taken();
    only_names_are_told();
    what_names_no_model_is_told_as_unknown();
    no_model_and_a_failure_are_told();
    without_opencode_nothing_is_asked();
    memory_that_runs_out_is_told(FAIL_ONE_ALLOCATION);
    memory_that_runs_out_is_told(FAIL_EVERY_LATER_ALLOCATION);
    CHECK(spisor_memory_live_blocks() == blocks);
    return check_summary("opencode_models_page_test");
}
