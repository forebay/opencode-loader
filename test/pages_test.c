#include "loader_world.h"

/**
 * @file
 * `oc loader models`, `plugins`, `providers` and `accounts` as a user starts them, over the real runtime and
 * forebay-library, with a stand-in for the library that draws. It presses the keys it is told and writes down which pages were shown.
 */

#define SUITE "pages"
#define PLUGINS_TOLD "spisor/plugins: plugin/" FRONT_DOOR "\n"
#define NOT_A_KEY "sk-not-a-real-key"

static void forget_signal(const host_world *world, const char *name) {
    char *path = runtime_joined(world->signals, name);
    (void)remove(path);
    spisor_memory_release(path);
}

/** Runs `oc` with the NULL-ended words behind it in a terminal of kind, keys, `<row> <key>` a line, being pressed. */
static void type_command(host_world *world, program *run, const char *const *words, const char *keys, const char *kind) {
    const char *arguments[12] = {LOADER, "open"};
    size_t count = 2;
    for (; *words != NULL && count < 11; words++) {
        arguments[count++] = *words;
    }
    forget_signal(world, "pages.log");
    write_in(world->signals, "pages.keys", keys);
    world->terminal = kind;
    world->terminal_attached = kind != NULL;
    (void)run_starter(world, run, arguments);
}

static void expect_run(const program *run, int code, const char *said, const char *label) {
    if (run->exit_code != code || (said != NULL && strstr(run->err, said) == NULL)) {
        fprintf(stderr, "%s: it answered %d, expected %d and \"%s\": %s\n", label, run->exit_code, code,
                said == NULL ? "" : said, run->err);
        check_failures++;
    }
}

static void expect_told(const host_world *world, const char *expected, const char *label) {
    char *told = text_in(world->signals, "pages.log");
    check_text(told == NULL ? "no page" : told, expected, label);
    spisor_memory_release(told);
}

static void expect_pages(host_world *world, const char *word, const char *keys, const char *expected) {
    const char *words[] = {"loader", word, NULL};
    program run;
    type_command(world, &run, words, keys, "xterm");
    expect_run(&run, 0, NULL, word);
    expect_told(world, expected, word);
    program_free(&run);
}

static void expect_home(host_world *world) {
    static const char *const ALONE[] = {NULL};
    program run;
    type_command(world, &run, ALONE, "", "xterm");
    expect_run(&run, 0, NULL, "oc alone");
    expect_told(world, "home: sessions sign-ins models forebay/providers spisor/plugins\nclosed\n", "oc alone");
    program_free(&run);
}

/** Expects `oc` with the NULL-ended words to end with code and say said, and no page to be shown. */
static void expect_no_page(host_world *world, const char *const *words, const char *kind, int code, const char *said) {
    program run;
    type_command(world, &run, words, "", kind);
    expect_run(&run, code, said, said);
    CHECK(strstr(run.err, NOT_A_KEY) == NULL && strstr(run.out, NOT_A_KEY) == NULL);
    expect_told(world, "no page", said);
    program_free(&run);
}

/** Lists the front door again with the setting that says under which provider OpenCode has its models. */
static void list_front_door_with_settings(install_base *base) {
    static const char *const MANIFEST = "{\"id\": \"" FRONT_DOOR "\", \"version\": \"1.0.0\", \"language\": \"fixture-one\", "
                                        "\"config\": {\"defaults\": {\"opencode\": {\"providerId\": \"forebay\"}}}}";
    list_file(base, catalog_item(base, FRONT_DOOR, "plugin", "fixture-one", "1.0.0"), FRONT_DOOR, "1.0.0", "plugin.json",
              MANIFEST, 0);
    write_catalog(base);
}

static void start_installed_world(host_world *world, const char *label) {
    start_opencode_world(world, SUITE, label, DRAWING_LOADER_PATH);
    list_front_door_with_settings(&world->base);
    put_opencode(world);
    expect_install(world, 0, NULL, label);
}

static void its_words_show_the_shared_pages(void) {
    host_world world;
    start_installed_world(&world, "shown");
    expect_pages(&world, "plugins", "", PLUGINS_TOLD "closed\n");
    expect_pages(&world, "plugins", "plugin/" FRONT_DOOR " enter",
                 PLUGINS_TOLD "spisor/plugin/" FRONT_DOOR ": switch-off\n" PLUGINS_TOLD "closed\n");
    expect_pages(&world, "providers", "", "forebay/providers:\nclosed\n");
    expect_pages(&world, "models", "default enter", "models: default\nforebay/pick/default:\nmodels: default\nclosed\n");
    expect_pages(&world, "accounts", "", "forebay/accounts:\nclosed\n");
    expect_home(&world);
    finish_world(&world);
}

static void where_no_page_can_be_seen_it_says_so(void) {
    static const char *const PLUGINS[] = {"loader", "plugins", NULL};
    host_world world;
    start_installed_world(&world, "unseen");
    expect_no_page(&world, PLUGINS, NULL, 2, "needs a terminal");
    expect_no_page(&world, PLUGINS, "dumb", 2, "needs a terminal");
    write_in(world.signals, "pages.refuses", "");
    expect_no_page(&world, PLUGINS, "xterm", 1, "the terminal is of no kind that can be drawn on");
    finish_world(&world);
}

static void other_words_show_nothing_and_are_not_repeated(void) {
    static const char *const NONE[] = {"loader", NULL};
    static const char *const FOREIGN[] = {"loader", NOT_A_KEY, NULL};
    static const char *const FURTHER[] = {"loader", "plugins", NOT_A_KEY, NULL};
    static const char *const HANDED_OVER[] = {"--", "loader", "plugins", NULL};
    static const char *const ALONE[] = {NULL};
    host_world world;
    start_installed_world(&world, "words");
    expect_no_page(&world, NONE, "xterm", 2, "loader takes sessions, models, sign-ins, providers, accounts, plugins, or action");
    expect_no_page(&world, FOREIGN, "xterm", 2, "loader takes sessions, models, sign-ins, providers, accounts, plugins, or action");
    expect_no_page(&world, FURTHER, "xterm", 2, "loader takes sessions, models, sign-ins, providers, accounts, plugins, or action");
    expect_no_page(&world, HANDED_OVER, "xterm", 1, "cannot start OpenCode yet");
    expect_no_page(&world, ALONE, NULL, 1, "cannot start OpenCode yet");
    finish_world(&world);
}

/** Lists the front door again as a plugin with actions, which the host of its language runs. */
static void list_acting_front_door(install_base *base) {
    static const char *const HOST = "{\"entry\": \"program" EXECUTABLE_ENDING "\", \"runtime\": \"native\"}";
    static const char *const MANIFEST =
        "{\"id\": \"" FRONT_DOOR "\", \"version\": \"1.0.0\", \"language\": \"fixture-one\", \"actions\": {"
        "\"render\": {\"label\": \"Render\", \"inputs\": {\"name\": {\"label\": \"Name\", \"type\": \"text\"}}}, "
        "\"sign-in\": {\"label\": \"Sign in\", \"inputs\": {\"key\": {\"label\": \"Key\", \"type\": \"secret\"}}}, "
        "\"exit-5\": {\"label\": \"Fail\"}}}";
    list_language_host(base, "fixture-one", "native", "1.0.0", HOST);
    cJSON *host = cJSON_GetObjectItemCaseSensitive(base->items, "fixture-one-host");
    cJSON *version = cJSON_GetObjectItemCaseSensitive(cJSON_GetObjectItemCaseSensitive(host, "versions"), "1.0.0");
    cJSON_AddItemToObject(cJSON_GetObjectItemCaseSensitive(version, "files"), "program" EXECUTABLE_ENDING,
                          served_copy(base, "fixture-one-host", "1.0.0", "program" EXECUTABLE_ENDING, LAYER_FIXTURE_PATH));
    list_file(base, catalog_item(base, FRONT_DOOR, "plugin", "fixture-one", "1.0.0"), FRONT_DOOR, "1.0.0", "plugin.json",
              MANIFEST, 0);
    write_catalog(base);
}

/** Expects `oc loader action <front door>` with the NULL-ended words to end with code and to print or say said. */
static void expect_action(host_world *world, const char *const *words, int code, const char *said) {
    program run;
    type_command(world, &run, words, "", NULL);
    expect_run(&run, code, NULL, said);
    if (strstr(run.err, said) == NULL) {
        expect_contains(run.out, said, said);
    }
    CHECK(strstr(run.err, NOT_A_KEY) == NULL && strstr(run.out, NOT_A_KEY) == NULL);
    program_free(&run);
}

static void it_runs_an_action_of_a_plugin(void) {
    static const char *const RENDER[] = {"loader", "action", FRONT_DOOR, "render", "--input", "name=value", NULL};
    static const char *const SHOWN[] = {"loader", "action", FRONT_DOOR, "sign-in", "--input", "key=" NOT_A_KEY, NULL};
    static const char *const FAILING[] = {"loader", "action", FRONT_DOOR, "exit-5", NULL};
    host_world world;
    start_opencode_world(&world, SUITE, "action", DRAWING_LOADER_PATH);
    list_acting_front_door(&world.base);
    put_opencode(&world);
    expect_install(&world, 0, NULL, "action");
    expect_action(&world, RENDER, 0, "{\"name\":\"value\"}");
    expect_action(&world, SHOWN, 1, "is a secret, which a command line would show");
    expect_action(&world, FAILING, 5, "");
    finish_world(&world);
}

int main(void) {
    its_words_show_the_shared_pages();
    where_no_page_can_be_seen_it_says_so();
    other_words_show_nothing_and_are_not_repeated();
    it_runs_an_action_of_a_plugin();
    return check_summary("pages_test");
}
