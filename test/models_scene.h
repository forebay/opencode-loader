#ifndef MODELS_SCENE_H
#define MODELS_SCENE_H

#include "models_page.h"

#include "check.h"
#include "config_files.h"
#include "opencode.h"
#include "page_book.h"
#include "spisor/definition.h"

/**
 * @file
 * The page `models` over stand-ins: `ui` names the front door, `config` answers one setting, and the pages of the providers
 * offer what the test says and pick the model it names.
 */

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

static inline spisor_status resolve(void *context, const runtime_places_resolve_argument *argument, runtime_places_answer *answer,
                             spisor_refusal *refusal) {
    (void)context, (void)argument, (void)answer, (void)refusal;
    return SPISOR_OK;
}

static inline void release_places(void *context, runtime_places_answer *answer) {
    (void)context, (void)answer;
}

static inline void release_refusal(void *context, spisor_refusal *refusal) {
    (void)context, (void)refusal;
}

static inline spisor_status session(void *context, const runtime_ui_session_argument *argument, runtime_ui_session_answer *answer,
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

static inline void release_session(void *context, runtime_ui_session_answer *answer) {
    (void)context, (void)answer;
}

static inline spisor_status get(void *context, const runtime_config_plugin *plugin, const runtime_config_get_argument *argument,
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

static inline void release_tree(void *context, spisor_value_tree *tree) {
    (void)context, (void)tree;
}

static inline spisor_status offers(void *context, forebay_pages_handle *pages, forebay_pages_offers_answer *answer,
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

static inline void release_offers(void *context, forebay_pages_offers_answer *answer) {
    (void)context, (void)answer;
}

/* The pages of the providers, of which one key picks the model of the test. */

static inline spisor_status tell_pick(void *context, const char *page) {
    static const terminal_key KEY = {"enter", "choose"};
    terminal_row row = SPISOR_INIT(terminal_row);
    (void)context, (void)page;
    row.id = "picked";
    row.label = "the model of the test";
    row.keys = &KEY;
    row.key_count = 1;
    return stand_in.page->writer->row(stand_in.page->writer->context, &row);
}

static inline spisor_status choose_pick(void *context, const char *page, const char *row, const char *key) {
    const forebay_pages_chooser *chooser = &stand_in.page->chooser;
    const forebay_pages_choice choice = {
        sizeof choice, page + strlen(PROVIDER_PAGES "pick/"), stand_in.picked, "Stone One", "plum", "one"};
    (void)context, (void)row, (void)key;
    stand_in.taken = chooser->chosen(chooser->context, &choice);
    return stand_in.taken == SPISOR_OK ? stand_in.page->writer->back(stand_in.page->writer->context) : SPISOR_OK;
}

static inline spisor_status leave_pick(void *context, const char *page) {
    (void)context, (void)page;
    return SPISOR_OK;
}

static inline spisor_status take_key(void *context, const char *key, const char *label) {
    (void)context, (void)key, (void)label;
    return SPISOR_OK;
}

static inline void start_scene(scene *at, const char *settings) {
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
    CHECK(spisor_program_add_page_part(&at->shared.table, (spisor_program_page_part){MODELS_PAGE, &at->page.program}));
    at->book.program = &at->shared.table.program;
}

static inline void end_scene(scene *at) {
    book_end(&at->book);
    models_page_end(&at->page);
    cJSON_Delete(at->environment);
}

#endif
