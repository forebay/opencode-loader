#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "models_page.h"

#include "allocation_failure.h"
#include "left_write.h"
#include "opencode.h"
#include "page_book.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_allocation.h"

/**
 * @file
 * The page `models` over stand-ins: `ui` names the front door, `config` answers one setting, and the pages of the providers
 * offer what the test says and pick the model it names.
 */

#define PICK PROVIDER_PAGES "pick/default"
#define NO_MEMORY_SAID "Memory ran out."

typedef struct scene {
    shared_pages shared;
    models_page page;
    page_book book;
    cJSON *environment;
} scene;

/** What the stand-ins answer. */
static struct {
    int has_front_door;
    int is_read;
    int has_said;
    const char *picked;
    /** What the setting of the front door says, NULL to refuse it. */
    const char *provider;
    int is_switch;
    spisor_status taken;
    models_page *page;
} stand_in;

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

static spisor_status session(void *context, const runtime_ui_session_argument *argument, runtime_ui_session_answer *answer,
                             spisor_refusal *refusal) {
    static const runtime_config_plugin FRONT = {.size = sizeof FRONT, .plugin = FRONT_DOOR_PLUGIN};
    static const runtime_ui_session_plugin PLUGINS[] = {{.id = "another", .config = NULL},
                                                        {.id = FRONT_DOOR_PLUGIN, .config = &FRONT}};
    (void)context, (void)refusal;
    check_text(argument->loader, LOADER_ID, "whose plugins are asked for");
    answer->plugins = PLUGINS;
    answer->plugin_count = stand_in.has_front_door ? 2 : 1;
    return SPISOR_OK;
}

static void release_session(void *context, runtime_ui_session_answer *answer) {
    (void)context, (void)answer;
}

static spisor_status get(void *context, const runtime_config_plugin *plugin, const runtime_config_get_argument *argument,
                         spisor_value_tree *value, spisor_refusal *refusal) {
    (void)context;
    check_text(plugin->plugin, FRONT_DOOR_PLUGIN, "whose setting is read");
    check_text(argument->key, "opencode.providerId", "which one");
    if (stand_in.provider == NULL) {
        refusal->detail = "the setting is kept from you";
        refusal->fix = "ask for it";
        return SPISOR_REFUSED;
    }
    value->root.kind = stand_in.is_switch ? SPISOR_VALUE_BOOLEAN : SPISOR_VALUE_TEXT;
    value->root.text = stand_in.provider;
    return SPISOR_OK;
}

static void release_tree(void *context, spisor_value_tree *tree) {
    (void)context, (void)tree;
}

static spisor_status offers(void *context, forebay_pages_handle *pages, forebay_pages_offers_answer *answer,
                            spisor_refusal *refusal) {
    static const forebay_pages_model MODELS[] = {{"plum:one", "Stone One", "one"}};
    static forebay_pages_provider providers[1];
    (void)context, (void)pages, (void)refusal;
    providers[0] = (forebay_pages_provider){"plum", (uint32_t)stand_in.has_said, MODELS, stand_in.has_said ? 1 : 0};
    answer->is_read = (uint32_t)stand_in.is_read;
    answer->providers = providers;
    answer->provider_count = stand_in.is_read ? 1 : 0;
    return SPISOR_OK;
}

static void release_offers(void *context, forebay_pages_offers_answer *answer) {
    (void)context, (void)answer;
}

/* The pages of the providers, of which one key picks the model of the test. */

static spisor_status tell_pick(void *context, const char *page) {
    static const terminal_key KEY = {"enter", "choose"};
    terminal_row row = SPISOR_INIT(terminal_row);
    (void)context, (void)page;
    row.id = "picked";
    row.label = "the model of the test";
    row.keys = &KEY;
    row.key_count = 1;
    return stand_in.page->writer->row(stand_in.page->writer->context, &row);
}

static spisor_status choose_pick(void *context, const char *page, const char *row, const char *key) {
    const forebay_pages_chooser *chooser = &stand_in.page->chooser;
    const forebay_pages_choice choice = {
        sizeof choice, page + strlen(PROVIDER_PAGES "pick/"), stand_in.picked, "Stone One", "plum", "one"};
    (void)context, (void)row, (void)key;
    stand_in.taken = chooser->chosen(chooser->context, &choice);
    return stand_in.taken == SPISOR_OK ? stand_in.page->writer->back(stand_in.page->writer->context) : SPISOR_OK;
}

static spisor_status leave_pick(void *context, const char *page) {
    (void)context, (void)page;
    return SPISOR_OK;
}

static spisor_status take_key(void *context, const char *key, const char *label) {
    (void)context, (void)key, (void)label;
    return SPISOR_OK;
}

static void start_scene(scene *at, const char *settings) {
    static const runtime_places_definition PLACES = {sizeof PLACES, NULL, resolve, release_places, release_refusal};
    static const terminal_program PICKING = {sizeof PICKING, NULL, tell_pick, choose_pick, NULL, leave_pick, NULL};
    static runtime_ui_definition ui;
    static runtime_config_definition config;
    static forebay_pages_definition providers;
    ui.session = session;
    ui.release_session_answer = release_session;
    config.get = get;
    config.release_tree = release_tree;
    providers.offers = offers;
    providers.release_offers_answer = release_offers;
    providers.release_refusal = release_refusal;
    memset(&stand_in, 0, sizeof stand_in);
    stand_in.has_front_door = stand_in.is_read = stand_in.has_said = 1;
    stand_in.picked = "plum:one";
    stand_in.provider = "forebay";
    stand_in.page = &at->page;
    begin(NULL, settings);
    memset(at, 0, sizeof *at);
    at->environment = cJSON_CreateObject();
    at->shared.environment = at->environment;
    at->shared.ui = &ui;
    at->shared.places = &PLACES;
    at->shared.provider_service = &providers;
    models_page_start(&at->page, &at->shared, &config, SCRATCH_PATH);
    book_start(&at->book);
    at->book.writer.key = take_key;
    at->page.writer = &at->book.writer;
    spisor_program_start_page_table(&at->shared.table);
    CHECK(spisor_program_add_page_part(&at->shared.table, (spisor_program_page_part){PROVIDER_PAGES, &PICKING}));
    CHECK(spisor_program_add_page_part(&at->shared.table, (spisor_program_page_part){"", &at->page.program}));
    at->book.program = &at->shared.table.program;
}

static void end_scene(scene *at) {
    book_end(&at->book);
    models_page_end(&at->page);
    cJSON_Delete(at->environment);
}

static scene now;

static void a_picked_model_is_what_opencode_starts_with(void) {
    start_scene(&now, "{\n  // mine\n  \"theme\": \"x\"\n}\n");
    book_open(&now.book, MODELS_PAGE);
    book_expect(&now.book, "row OpenCode starts with | OpenCode decides |");
    book_expect_keys(&now.book, "default", "enter choose from your providers, o choose from OpenCode's");
    book_choose(&now.book, "default");
    check_text(book_page(&now.book), PICK, "the list of all models");
    book_choose(&now.book, "picked");
    CHECK(stand_in.taken == SPISOR_OK);
    check_text(book_page(&now.book), MODELS_PAGE, "back on the page");
    book_expect(&now.book, "row OpenCode starts with | forebay/plum:one | Stone One |");
    expect_file(SECOND, "{\n  // mine\n  \"theme\": \"x\",\n  \"model\": \"forebay/plum:one\"\n}\n", "the comment stays");
    book_expect_keys(&now.book, "default", "enter choose from your providers, o choose from OpenCode's, d let OpenCode decide");
    book_press(&now.book, "default", "d");
    book_expect(&now.book, "| OpenCode decides |");
    expect_file(SECOND, "{\n  // mine\n  \"theme\": \"x\"\n}\n", "as it was before");
    end_scene(&now);
}

static void expect_standing(const char *settings, const char *said) {
    begin(NULL, settings);
    book_tell(&now.book);
    book_expect(&now.book, said);
}

static void it_says_how_the_model_stands(void) {
    start_scene(&now, "{\"model\": \"forebay/plum:gone\"}");
    book_open(&now.book, MODELS_PAGE);
    book_expect(&now.book, "| forebay/plum:gone | not offered any more |");
    expect_standing("{\"model\": \"forebay/one\"}", "| forebay/one | Stone One |");
    expect_standing("{\"model\": \"openrouter/stone\"}", "| openrouter/stone | not of your providers here |");
    expect_standing("{\"model\": \"forebayx/one\"}", "| forebayx/one | not of your providers here |");
    stand_in.has_said = 0;
    expect_standing("{\"model\": \"forebay/plum:gone\"}", "| forebay/plum:gone | asking |");
    stand_in.is_read = 0;
    expect_standing("{\"model\": \"forebay/plum:gone\"}", "| forebay/plum:gone | asking |");
    CHECK(now.page.chooser.changed(now.page.chooser.context) == SPISOR_OK);
    CHECK(book_take_change(&now.book));
    end_scene(&now);
}

static void what_changed_meanwhile_is_not_overwritten(void) {
    start_scene(&now, "{\"model\": \"a/one\"}");
    book_open(&now.book, MODELS_PAGE);
    book_choose(&now.book, "default");
    write_file(SECOND, "{\"model\": \"b/two\"}");
    book_choose(&now.book, "picked");
    book_expect(&now.book, "| b/two |");
    book_expect(&now.book, "status Your settings were changed from elsewhere meanwhile, so nothing was changed here.");
    expect_file(SECOND, "{\"model\": \"b/two\"}", "as the other wrote it");
    end_scene(&now);
}

static void settings_that_cannot_be_read_are_left(void) {
    start_scene(&now, "{\"model\": ");
    book_open(&now.book, MODELS_PAGE);
    book_expect(&now.book, "opencode.jsonc cannot be read from line 1 on: it is no JSON. Mend it in an editor.");
    book_expect_not(&now.book, "OpenCode starts with");
    write_file(SECOND, "{\"model\": \"a/one\"}");
    book_choose(&now.book, "again");
    book_expect(&now.book, "| a/one |");
    end_scene(&now);
}

static void without_the_front_door_nothing_is_picked(void) {
    start_scene(&now, NULL);
    stand_in.has_front_door = 0;
    book_open(&now.book, MODELS_PAGE);
    book_expect(&now.book, "text opencode-proxy does not run here");
    book_choose(&now.book, "default");
    check_text(book_page(&now.book), MODELS_PAGE, "it stays");
    book_expect(&now.book, "status opencode-proxy does not run here");
    end_scene(&now);
}

static void an_id_opencode_would_read_otherwise_is_not_taken(void) {
    start_scene(&now, NULL);
    stand_in.picked = "plum:one#high";
    book_open(&now.book, MODELS_PAGE);
    book_choose(&now.book, "default");
    book_choose(&now.book, "picked");
    check_text(book_page(&now.book), MODELS_PAGE, "back, where it says why");
    book_expect(&now.book, "status OpenCode cannot start with forebay/plum:one#high, since it takes what stands behind # for a variant.");
    expect_file(SECOND, NULL, "nothing was written");
    book_escape(&now.book);
    book_open(&now.book, MODELS_PAGE);
    book_expect_not(&now.book, "OpenCode cannot start with");
    end_scene(&now);
}

static void expect_unnameable(const char *provider) {
    start_scene(&now, "{}");
    stand_in.provider = provider;
    book_open(&now.book, MODELS_PAGE);
    book_expect(&now.book, provider);
    book_expect(&now.book, "OpenCode can start with no model of a provider with / or # in its name. Name it otherwise");
    book_choose(&now.book, "default");
    check_text(book_page(&now.book), MODELS_PAGE, "no list is opened");
    book_expect(&now.book, "status the setting opencode.providerId of opencode-proxy is ");
    end_scene(&now);
}

static void a_provider_opencode_would_read_otherwise_is_told(void) {
    expect_unnameable("fore/bay");
    expect_unnameable("fore#bay");
}

static void the_provider_is_read_again(void) {
    start_scene(&now, "{\"model\": \"other/one\"}");
    book_open(&now.book, MODELS_PAGE);
    book_expect(&now.book, "| other/one | not of your providers here |");
    stand_in.provider = "other";
    book_tell(&now.book);
    book_expect(&now.book, "| other/one | not of your providers here |");
    book_press(&now.book, "default", "r");
    book_expect(&now.book, "| other/one | Stone One |");
    stand_in.provider = "third";
    book_choose(&now.book, "default");
    book_escape(&now.book);
    book_expect(&now.book, "| other/one | not of your providers here |");
    end_scene(&now);
}

static void a_setting_that_is_refused_is_told(void) {
    start_scene(&now, NULL);
    stand_in.provider = NULL;
    book_open(&now.book, MODELS_PAGE);
    book_expect(&now.book, "the setting is kept from you. Ask for it.");
    stand_in.provider = "forebay";
    book_press(&now.book, "default", "r");
    book_expect_not(&now.book, "kept from you");
    end_scene(&now);
}

static void a_setting_that_is_no_text_is_told(void) {
    start_scene(&now, NULL);
    stand_in.is_switch = 1;
    book_open(&now.book, MODELS_PAGE);
    book_expect(&now.book, "the setting opencode.providerId of opencode-proxy is no text. Set it under");
    end_scene(&now);
}

static void the_answer_to_another_question_is_not_taken(void) {
    const forebay_pages_choice choice = {sizeof choice, "another", "plum:one", "Stone One", "plum", "one"};
    start_scene(&now, NULL);
    book_open(&now.book, MODELS_PAGE);
    CHECK(now.page.chooser.chosen(&now.page, &choice) == SPISOR_REFUSED);
    expect_file(SECOND, NULL, "nothing was written");
    end_scene(&now);
}

static void what_an_ended_write_left_goes_when_the_page_opens(void) {
    char left[128];
    start_scene(&now, "{}");
    leave_write(left, sizeof left, SECOND, ENDED_PROCESS);
    book_open(&now.book, MODELS_PAGE);
    expect_file(left, NULL, "gone");
    leave_write(left, sizeof left, SECOND, ENDED_PROCESS);
    book_tell(&now.book);
    expect_file(left, "{\"key\": \"", "not with every reading");
    book_escape(&now.book);
    book_open(&now.book, MODELS_PAGE);
    expect_file(left, NULL, "when it opens again");
    end_scene(&now);
}

static spisor_status tell_failing(allocation_failure_mode mode, uint64_t attempt) {
    now.book.sheet[0] = '\0';
    now.book.id_count = 0;
    now.book.keys[0] = '\0';
    fail_allocation(mode, attempt);
    spisor_status status = now.page.program.tell(&now.page, MODELS_PAGE);
    fail_allocation(mode, 0);
    return status;
}

/** Whether the page told is whole, or says of itself that memory ran out. */
static int is_told_honestly(spisor_status status) {
    return status == SPISOR_OUT_OF_MEMORY || strstr(now.book.sheet, "| forebay/one | Stone One |") != NULL ||
           strstr(now.book.sheet, NO_MEMORY_SAID) != NULL;
}

static void memory_that_runs_out_is_told(allocation_failure_mode mode) {
    spisor_status status = SPISOR_OUT_OF_MEMORY;
    for (uint64_t attempt = 1; status != SPISOR_OK && attempt < 2000; attempt++) {
        start_scene(&now, "{\"model\": \"forebay/one\"}");
        status = tell_failing(mode, attempt);
        CHECK(is_told_honestly(status));
        end_scene(&now);
    }
    CHECK(status == SPISOR_OK);
}

static void memory_that_runs_out_loses_no_model(allocation_failure_mode mode) {
    spisor_status status = SPISOR_OUT_OF_MEMORY;
    for (uint64_t attempt = 1; status != SPISOR_OK && attempt < 2000; attempt++) {
        const forebay_pages_choice choice = {sizeof choice, "default", "plum:one", "Stone One", "plum", "one"};
        start_scene(&now, "{\"model\": \"a/one\"}");
        CHECK(tell_failing(mode, 0) == SPISOR_OK);
        fail_allocation(mode, attempt);
        status = now.page.chooser.chosen(&now.page, &choice);
        fail_allocation(mode, 0);
        expect_file(SECOND, status == SPISOR_OK ? "{\"model\": \"forebay/plum:one\"}" : "{\"model\": \"a/one\"}",
                        "memory ran out");
        end_scene(&now);
    }
    CHECK(status == SPISOR_OK);
}

int main(void) {
    spisor_json_use_library_allocator();
    a_picked_model_is_what_opencode_starts_with();
    it_says_how_the_model_stands();
    what_changed_meanwhile_is_not_overwritten();
    settings_that_cannot_be_read_are_left();
    without_the_front_door_nothing_is_picked();
    an_id_opencode_would_read_otherwise_is_not_taken();
    a_provider_opencode_would_read_otherwise_is_told();
    the_provider_is_read_again();
    a_setting_that_is_refused_is_told();
    a_setting_that_is_no_text_is_told();
    the_answer_to_another_question_is_not_taken();
    what_an_ended_write_left_goes_when_the_page_opens();
    in_every_failure_mode(memory_that_runs_out_is_told);
    in_every_failure_mode(memory_that_runs_out_loses_no_model);
    return check_summary("models_page_test");
}
