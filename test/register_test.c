#include "host_fixture.h"
#include "old_starter.h"

#include "active_set.h"
#include "run_records.h"

/**
 * @file
 * The program as an install meets it: stored from a catalog with the real runtime, started to register itself, and
 * started again by its command. OpenCode is a program of the kit that does nothing.
 */

#define LOADER "opencode-loader"
#define FRONT_DOOR "opencode-proxy"
#define NATIVE_VERSION "2.0.0"
#define OLD_VERSION "1.15.1"
#define ENTRY ".config/opencode/plugins/spisor-opencode-loader.js"
#define EARLIER_FILE ".config/opencode/plugin/plugin-updater.js"
#define CLOSING "close every OpenCode window and run `opencode service stop`"

static char *whole_text(const char *path) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *text = (char *)spisor_read_file_reporting(path, &length, &outcome);
    CHECK(text != NULL);
    return text;
}

/** What the loader's own host.json says beside its id, version and label, as the fixture takes it: without braces. */
static char *manifest_members(void) {
    static const char *const NAMED[] = {"id", "version", "label"};
    char *text = whole_text(LOADER_MANIFEST_PATH);
    cJSON *manifest = cJSON_Parse(text);
    check_text(runtime_json_text(manifest, "id"), LOADER, "the id");
    check_text(runtime_json_text(manifest, "version"), NATIVE_VERSION, "the version");
    for (size_t index = 0; index < sizeof NAMED / sizeof *NAMED; index++) {
        cJSON_DeleteItemFromObjectCaseSensitive(manifest, NAMED[index]);
    }
    char *printed = cJSON_PrintUnformatted(manifest);
    char *members = copy_text(printed + 1);
    members[strlen(members) - 1] = 0;
    cJSON_free(printed);
    cJSON_Delete(manifest);
    spisor_memory_release(text);
    return members;
}

static void list_loader_program(install_base *base, const char *version) {
    char core[256];
    char *members = manifest_members();
    snprintf(core, sizeof core, "%s/%s", runtime_platform_key(), WEIVEL_CORE_NAME);
    list_native_program(base, LOADER, version, "OpenCode", LOADER_PATH, members);
    list_platform_copy(base, cJSON_GetObjectItemCaseSensitive(base->items, LOADER), LOADER, version, core,
                       WEIVEL_CORE_PATH);
    spisor_memory_release(members);
}

static void list_runtime(install_base *base) {
    char *declaration = whole_text(RUNTIME_DECLARATION_PATH);
    cJSON *item = catalog_item(base, "runtime", "library", NULL, "1.0.0");
    list_file(base, item, "runtime", "1.0.0", "library.json", declaration, 1);
    list_platform_copy(base, item, "runtime", "1.0.0", RUNTIME_BINARY_NAME, RUNTIME_PATH);
    spisor_memory_release(declaration);
}

static void start_opencode_world(host_world *world, const char *label) {
    start_world_at(world, "register", label);
    expect_scratch_places(world);
    list_native_spisor_host(&world->base, "1.0.0");
    list_runtime(&world->base);
    list_language_host(&world->base, "fixture-one", "native", "1.0.0",
                       "{\"entry\": \"program\", \"runtime\": \"native\"}");
    list_hinted_library(&world->base);
    list_plugin(&world->base, FRONT_DOOR, "1.0.0", "fixture-one");
    list_loader_program(&world->base, NATIVE_VERSION);
    write_catalog(&world->base);
}

static void put_opencode(const host_world *world) {
    char *path = runtime_joined(world->bin, "opencode" EXECUTABLE_ENDING);
    copy_file(FAKE_APPLICATION_PATH, path);
    spisor_memory_release(path);
}

/** Expects an install with the loader to end with code, saying said when that is not NULL. */
static void expect_install(host_world *world, int code, const char *said, const char *label) {
    char *index = index_path_of(&world->base);
    const char *arguments[] = {"install", "--catalog", index, "--host", LOADER, NULL};
    program run;
    int answered = world_run(world, &run, arguments, NULL);
    if (answered != code || (said != NULL && strstr(run.err, said) == NULL)) {
        fprintf(stderr, "%s: install answered %d, expected %d and \"%s\":\n%s\n%s\n", label, answered, code,
                said == NULL ? "" : said, run.out, run.err);
        check_failures++;
    }
    program_free(&run);
    spisor_memory_release(index);
}

static void expect_registered(const host_world *world, const char *version, const char *label) {
    cJSON *registration = registration_in(world, LOADER);
    char *home = runtime_joined(world->base.user, ".config/opencode");
    check_text(runtime_json_text(registration, "version"), version, label);
    check_text(runtime_json_text(registration, "home"), home, label);
    CHECK(cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(registration, "requiresCommand")));
    spisor_memory_release(home);
    cJSON_Delete(registration);
}

/** Expects the entry to name this world's starter, which only the program itself could have filled in. */
static void expect_entry(const host_world *world, const char *label) {
    char *text = text_in(world->base.user, ENTRY);
    char *starter = starter_path_of(world);
    cJSON *given = text == NULL ? NULL : cJSON_Parse(text + strlen("const GIVEN = "));
    check_text(runtime_json_text(given, "boot"), starter, label);
    check_text(runtime_json_text(given, "loaderId"), LOADER, label);
    CHECK(text != NULL && strstr(text, "[LOADER_ID, \"session\", \"--for\"") != NULL);
    cJSON_Delete(given);
    spisor_memory_release(starter);
    spisor_memory_release(text);
}

static int run_command(host_world *world, program *run, const char *word) {
    const char *arguments[] = {LOADER, word, NULL};
    return run_starter(world, run, arguments);
}

static void an_install_has_it_register_itself_and_write_its_entry(void) {
    host_world world;
    program run;
    start_opencode_world(&world, "registers");
    put_opencode(&world);
    expect_install(&world, 0, NULL, "the first install");
    expect_registered(&world, NATIVE_VERSION, "after the install");
    expect_entry(&world, "after the install");
    CHECK(run_command(&world, &run, "open") == 0);
    check_text(run.err, "", "its command says nothing");
    program_free(&run);
    finish_world(&world);
}

static void a_missing_opencode_is_told_and_nothing_is_written(void) {
    host_world world;
    start_opencode_world(&world, "missing");
    expect_install(&world, 0, "OpenCode was not found", "without OpenCode");
    CHECK(!exists_in(world.base.user, ".config"));
    put_opencode(&world);
    expect_install(&world, 0, NULL, "once it is there");
    expect_registered(&world, NATIVE_VERSION, "once it is there");
    expect_entry(&world, "once it is there");
    finish_world(&world);
}

static void files_from_before_spisor_are_named_and_stay(void) {
    host_world world;
    start_opencode_world(&world, "earlier");
    write_in(world.base.user, EARLIER_FILE, "an earlier plugin");
    expect_install(&world, 0, "plugin-updater.js", "with a file from before");
    char *kept = text_in(world.base.user, EARLIER_FILE);
    check_text(kept, "an earlier plugin", "the file from before");
    expect_entry(&world, "beside a file from before");
    spisor_memory_release(kept);
    finish_world(&world);
}

/** Lists the loader as the last release has it, its standard.json as its host.json. */
static void list_loader_that_was_data(install_base *base) {
    char *text = whole_text(STANDARD_PATH);
    cJSON *manifest = cJSON_Parse(text);
    cJSON_AddStringToObject(manifest, "kind", "host");
    cJSON_AddStringToObject(manifest, "id", LOADER);
    cJSON_AddStringToObject(manifest, "version", OLD_VERSION);
    cJSON_AddStringToObject(manifest, "runtime", "native");
    char *printed = cJSON_PrintUnformatted(manifest);
    list_host(base, LOADER, OLD_VERSION, "native", printed);
    cJSON *item = cJSON_GetObjectItemCaseSensitive(base->items, LOADER);
    cJSON_AddItemToObject(item, "application",
                          cJSON_Duplicate(cJSON_GetObjectItemCaseSensitive(manifest, "application"), 1));
    cJSON_free(printed);
    cJSON_Delete(manifest);
    spisor_memory_release(text);
}

static void it_takes_the_place_of_the_loader_that_was_data(void) {
    host_world world;
    start_opencode_world(&world, "over-data");
    put_opencode(&world);
    cJSON *program_item = cJSON_DetachItemFromObjectCaseSensitive(world.base.items, LOADER);
    list_loader_that_was_data(&world.base);
    write_catalog(&world.base);
    char *index = index_path_of(&world.base);
    const char *arguments[] = {"install", "--catalog", index, NULL};
    program run;
    CHECK(world_run(&world, &run, arguments, NULL) == 0);
    program_free(&run);
    char *old = text_in(world.base.user, ENTRY);
    CHECK(old != NULL && strstr(old, "const BOOTED_HOST = \"spisor-host\"") != NULL);
    cJSON_ReplaceItemInObjectCaseSensitive(world.base.items, LOADER, program_item);
    write_catalog(&world.base);
    expect_install(&world, 0, NULL, "over the loader that was data");
    expect_registered(&world, NATIVE_VERSION, "over the loader that was data");
    expect_entry(&world, "over the loader that was data");
    CHECK(!exists_in(world.base.user, ENTRY ".yours"));
    CHECK(run_command(&world, &run, "open") == 0);
    program_free(&run);
    spisor_memory_release(old);
    spisor_memory_release(index);
    finish_world(&world);
}

/** What the background service holds as long as it runs: a run of this loader, here this test's own process. */
static void an_install_is_refused_while_the_service_runs(void) {
    host_world world;
    int out_of_memory = 0;
    spisor_prepared_path removal;
    start_opencode_world(&world, "service");
    put_opencode(&world);
    expect_install(&world, 0, NULL, "the first install");
    cJSON *versions = cJSON_CreateObject();
    cJSON_AddStringToObject(versions, LOADER, NATIVE_VERSION);
    char *record = runtime_record_run(world.base.state, LOADER, versions, RUNTIME_DEFAULT_CHECK_MILLISECONDS, &removal,
                                      &out_of_memory);
    CHECK(record != NULL);
    list_loader_program(&world.base, "2.1.0");
    write_catalog(&world.base);
    expect_install(&world, 1, CLOSING, "while the service runs");
    expect_registered(&world, NATIVE_VERSION, "while the service runs");
    CHECK(runtime_remove_run_record(world.base.state, LOADER, record) == SPISOR_OK);
    expect_install(&world, 0, NULL, "once it was stopped");
    expect_registered(&world, "2.1.0", "once it was stopped");
    spisor_release_prepared_path(&removal);
    spisor_memory_release(record);
    cJSON_Delete(versions);
    finish_world(&world);
}

static void what_an_install_did_not_come_to_is_done_by_its_command(void) {
    host_world world;
    program run;
    start_opencode_world(&world, "left");
    put_opencode(&world);
    world.stops_at = "after the switch";
    char *index = index_path_of(&world.base);
    const char *arguments[] = {"install", "--catalog", index, "--host", LOADER, NULL};
    CHECK(world_run(&world, &run, arguments, NULL) != 0);
    program_free(&run);
    world.stops_at = NULL;
    CHECK(!exists_in(world.base.user, ENTRY));
    CHECK(run_command(&world, &run, "open") == 0);
    program_free(&run);
    expect_registered(&world, NATIVE_VERSION, "by its command");
    expect_entry(&world, "by its command");
    spisor_memory_release(index);
    finish_world(&world);
}

static void a_word_it_does_not_know_is_refused(void) {
    host_world world;
    program run;
    start_opencode_world(&world, "word");
    put_opencode(&world);
    expect_install(&world, 0, NULL, "the first install");
    CHECK(run_command(&world, &run, "opne") == 2);
    expect_contains(run.err, "does not know the word \"opne\"", "a word it does not know");
    program_free(&run);
    finish_world(&world);
}

typedef struct program_case {
    const char *name;
    void (*prove)(void);
} program_case;

#define CASE(function) {#function, function}

int main(int count, char **arguments) {
    static const program_case CASES[] = {
        CASE(an_install_has_it_register_itself_and_write_its_entry),
        CASE(a_missing_opencode_is_told_and_nothing_is_written),
        CASE(files_from_before_spisor_are_named_and_stay),
        CASE(it_takes_the_place_of_the_loader_that_was_data),
        CASE(an_install_is_refused_while_the_service_runs),
        CASE(what_an_install_did_not_come_to_is_done_by_its_command),
        CASE(a_word_it_does_not_know_is_refused),
    };
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        if (count < 2 || strcmp(arguments[1], CASES[index].name) == 0) {
            CASES[index].prove();
        }
    }
    return check_summary("register_test");
}
