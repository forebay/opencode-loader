#include "host_fixture.h"
#include "old_starter.h"

#include "active_set.h"
#include "links.h"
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
#define CANNOT_START "cannot start OpenCode yet"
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

static void list_loader_program(install_base *base, const char *version, const char *program_path) {
    char core[256];
    char *members = manifest_members();
    snprintf(core, sizeof core, "%s/%s", runtime_platform_key(), WEIVEL_CORE_NAME);
    list_native_program(base, LOADER, version, "OpenCode", program_path, members);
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
    list_loader_program(&world->base, NATIVE_VERSION, LOADER_PATH);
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

/** Expects the word to end as refused and to say said, which nobody may take for a start of OpenCode. */
static void expect_refused(host_world *world, const char *word, const char *said, const char *label) {
    program run;
    int code = run_command(world, &run, word);
    if (code != 1 || strstr(run.err, said) == NULL || strstr(run.err, "fix: ") == NULL) {
        fprintf(stderr, "%s: %s answered %d, expected 1 and \"%s\": %s\n", label, word, code, said, run.err);
        check_failures++;
    }
    program_free(&run);
}

static void expect_no_start(host_world *world, const char *label) {
    expect_refused(world, "open", CANNOT_START, label);
}

static void an_install_has_it_register_itself_and_write_its_entry(void) {
    host_world world;
    start_opencode_world(&world, "registers");
    put_opencode(&world);
    expect_install(&world, 0, NULL, "the first install");
    expect_registered(&world, NATIVE_VERSION, "after the install");
    expect_entry(&world, "after the install");
    finish_world(&world);
}

static void its_command_and_its_keeper_say_that_they_cannot_run_yet(void) {
    host_world world;
    start_opencode_world(&world, "cannot");
    expect_install(&world, 0, "OpenCode was not found", "without OpenCode");
    expect_no_start(&world, "without OpenCode");
    put_opencode(&world);
    expect_install(&world, 0, NULL, "with OpenCode");
    expect_no_start(&world, "with OpenCode");
    expect_refused(&world, "session", "cannot run the providers beside OpenCode yet", "the keeper");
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

/** What a user has in OpenCode's folder, which no install may touch. */
static const char *const THEIRS[] = {".config/opencode/package.json", ".config/opencode/node_modules/x/index.js",
                                     ".config/opencode/opencode.json", ".config/opencode/config/accounts.json",
                                     ".config/opencode/plugins/mine.js"};
#define THEIRS_COUNT (sizeof THEIRS / sizeof *THEIRS)

static void write_their_files(const host_world *world) {
    for (size_t index = 0; index < THEIRS_COUNT; index++) {
        write_in(world->base.user, THEIRS[index], THEIRS[index]);
    }
}

static void expect_their_files(const host_world *world, const char *label) {
    for (size_t index = 0; index < THEIRS_COUNT; index++) {
        char *text = text_in(world->base.user, THEIRS[index]);
        check_text(text, THEIRS[index], label);
        spisor_memory_release(text);
    }
    CHECK(!exists_in(world->base.user, ENTRY ".yours"));
}

static void expect_old_entry(const host_world *world, const char *label) {
    char *text = text_in(world->base.user, ENTRY);
    if (text == NULL || strstr(text, "const BOOTED_HOST = \"spisor-host\"") == NULL) {
        fprintf(stderr, "%s: the entry is not the one of before\n", label);
        check_failures++;
    }
    spisor_memory_release(text);
}

/** A world with files of the user's and the loader installed as data, whose catalog now lists the program at path. */
static void start_world_over_data(host_world *world, const char *label, const char *program_path) {
    program run;
    start_opencode_world(world, label);
    put_opencode(world);
    write_their_files(world);
    cJSON_DeleteItemFromObjectCaseSensitive(world->base.items, LOADER);
    list_loader_that_was_data(&world->base);
    write_catalog(&world->base);
    char *index = index_path_of(&world->base);
    const char *arguments[] = {"install", "--catalog", index, NULL};
    CHECK(world_run(world, &run, arguments, NULL) == 0);
    program_free(&run);
    spisor_memory_release(index);
    expect_registered(world, OLD_VERSION, label);
    expect_old_entry(world, label);
    cJSON_DeleteItemFromObjectCaseSensitive(world->base.items, LOADER);
    list_loader_program(&world->base, NATIVE_VERSION, program_path);
    write_catalog(&world->base);
}

static void expect_program_installed(const host_world *world, const char *label) {
    expect_registered(world, NATIVE_VERSION, label);
    expect_entry(world, label);
    expect_their_files(world, label);
}

static void it_takes_the_place_of_the_loader_that_was_data(void) {
    host_world world;
    start_world_over_data(&world, "over-data", LOADER_PATH);
    expect_install(&world, 0, NULL, "over the loader that was data");
    expect_program_installed(&world, "over the loader that was data");
    finish_world(&world);
}

/** Where an install over the loader that was data breaks off, and what it leaves until something finishes it. */
typedef struct broken_install {
    const char *step;
    int code;
    const char *registered;
    int has_new_entry;
} broken_install;

static void break_install(host_world *world, const broken_install *broken) {
    world->stops_at = broken->step;
    expect_install(world, broken->code, NULL, broken->step);
    world->stops_at = NULL;
    expect_registered(world, broken->registered, broken->step);
    (broken->has_new_entry ? expect_entry : expect_old_entry)(world, broken->step);
    expect_their_files(world, broken->step);
}

static void one_that_broke_off_over_the_loader_that_was_data_is_finished(void) {
    static const broken_install BROKEN[] = {{"before the switch", 70, OLD_VERSION, 0},
                                            {"after the switch", 70, OLD_VERSION, 0},
                                            {"registered", 1, NATIVE_VERSION, 0},
                                            {"settled", 1, NATIVE_VERSION, 1}};
    for (size_t index = 0; index < sizeof BROKEN / sizeof *BROKEN; index++) {
        for (int by_command = index == 0 ? 0 : 1; by_command >= 0; by_command--) {
            char label[32];
            host_world world;
            snprintf(label, sizeof label, "broken-%d-%d", (int)index, by_command);
            start_world_over_data(&world, label, STOPPED_LOADER_PATH);
            break_install(&world, &BROKEN[index]);
            if (by_command) {
                expect_no_start(&world, BROKEN[index].step);
                expect_program_installed(&world, BROKEN[index].step);
            }
            expect_install(&world, 0, NULL, BROKEN[index].step);
            expect_program_installed(&world, BROKEN[index].step);
            finish_world(&world);
        }
    }
}

/** The tool of the tests in TypeScript, given a folder whose name is not ASCII. */
static void the_tool_writes_the_entry_below_any_name(void) {
    host_world world;
    program run;
    start_opencode_world(&world, "tool");
    char *home = runtime_joined(world.base.user, "m\xC3\xBCller");
    const char *arguments[] = {home, world.base.cache, NULL};
    world_start(&world, &run, ENTRY_FILE_PATH, arguments, NULL, 1);
    CHECK(program_finish(&run, 60000) == 0);
    char *file = runtime_joined(home, "plugins/spisor-opencode-loader.js");
    check_text(run.out, file, "where the tool wrote");
    CHECK(spisor_probe_file(file) == SPISOR_FILE_PRESENT);
    program_free(&run);
    spisor_memory_release(file);
    spisor_memory_release(home);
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
    list_loader_program(&world.base, "2.1.0", LOADER_PATH);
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
    expect_no_start(&world, "after an install that broke off");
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

static void remove_loader(host_world *world, const char *label) {
    const char *arguments[] = {"remove", LOADER, NULL};
    program run;
    if (world_run(world, &run, arguments, NULL) != 0) {
        fprintf(stderr, "%s: remove answered %d: %s\n", label, run.exit_code, run.err);
        check_failures++;
    }
    program_free(&run);
}

static void expect_unregistered(const host_world *world, const char *label) {
    cJSON *registration = registration_in(world, LOADER);
    if (registration != NULL || exists_in(world->base.user, ENTRY)) {
        fprintf(stderr, "%s: the loader or its entry is there\n", label);
        check_failures++;
    }
    cJSON_Delete(registration);
}

static void a_remove_takes_its_entry_and_nothing_of_the_users(void) {
    host_world world;
    start_opencode_world(&world, "removed");
    put_opencode(&world);
    write_their_files(&world);
    expect_install(&world, 0, NULL, "beside files of the user");
    expect_entry(&world, "beside files of the user");
    remove_loader(&world, "beside files of the user");
    expect_unregistered(&world, "once removed");
    expect_their_files(&world, "once removed");
    finish_world(&world);
}

static void remove_opencode(const host_world *world) {
    char *path = runtime_joined(world->bin, "opencode" EXECUTABLE_ENDING);
    CHECK(remove(path) == 0);
    spisor_memory_release(path);
}

/** What the loader itself leaves in OpenCode's folder says nothing of an OpenCode. */
static void its_own_files_are_not_taken_for_opencode(void) {
    host_world world;
    start_opencode_world(&world, "own-files");
    put_opencode(&world);
    expect_install(&world, 0, NULL, "with OpenCode");
    write_in(world.base.user, ".config/opencode/config/settings.json", "{}");
    write_in(world.base.user, ".config/opencode/config/.settings.lock", "");
    remove_loader(&world, "with OpenCode");
    remove_opencode(&world);
    expect_install(&world, 0, "OpenCode was not found", "without OpenCode");
    expect_unregistered(&world, "without OpenCode");
    write_in(world.base.user, ".config/opencode/service.json", "{}");
    expect_install(&world, 0, NULL, "with the desktop app, which has no command");
    expect_registered(&world, NATIVE_VERSION, "with the desktop app");
    expect_entry(&world, "with the desktop app");
    finish_world(&world);
}

/** Expects an install, given value under the variable name unless that is NULL, to refuse the loader and say said. */
static void expect_refused_install(host_world *world, const char *name, const char *value, const char *said) {
    char label[32];
    program run;
    char *index = index_path_of(&world->base);
    const char *arguments[] = {"install", "--catalog", index, "--host", LOADER, NULL};
    snprintf(label, sizeof label, "refused-%d", ++world->runs);
    prepare_program(&run, world->streams, label);
    cJSON *list = strings_of(arguments);
    cJSON *environment = world_environment(world);
    if (name != NULL) {
        cJSON_AddStringToObject(environment, name, value);
    }
    program_start(&run, SPISOR_HOST_PATH, list, environment, world->base.root, 1);
    CHECK(program_finish(&run, 120000) == 1);
    expect_contains(run.out, said, "a refused install");
    program_free(&run);
    cJSON_Delete(environment);
    cJSON_Delete(list);
    spisor_memory_release(index);
}

static void a_strangers_file_at_the_entry_is_refused_and_stays(void) {
    static const char STRANGERS[] = "export const theirs = 1;";
    host_world world;
    start_opencode_world(&world, "stranger");
    put_opencode(&world);
    write_in(world.base.user, ENTRY, STRANGERS);
    expect_refused_install(&world, NULL, NULL, "spisor-opencode-loader.js");
    char *kept = text_in(world.base.user, ENTRY);
    check_text(kept, STRANGERS, "the stranger's file");
    spisor_memory_release(kept);
    CHECK(!exists_in(world.base.user, ENTRY ".yours"));
    finish_world(&world);
}

static void a_link_at_the_entry_is_not_written_through(void) {
    static const char THEIRS_BEHIND[] = "export const behind = 1;";
    host_world world;
    start_opencode_world(&world, "link");
    put_opencode(&world);
    write_in(world.base.user, "elsewhere.js", THEIRS_BEHIND);
    write_in(world.base.user, ".config/opencode/plugins/mine.js", "mine");
    char *target = runtime_joined(world.base.user, "elsewhere.js");
    char *link = runtime_joined(world.base.user, ENTRY);
    if (create_link_or_skip(link, target)) {
        expect_refused_install(&world, NULL, NULL, "spisor-opencode-loader.js");
        char *behind = text_in(world.base.user, "elsewhere.js");
        check_text(behind, THEIRS_BEHIND, "the file behind the link");
        CHECK(is_link(link));
        spisor_memory_release(behind);
    }
    spisor_memory_release(link);
    spisor_memory_release(target);
    finish_world(&world);
}

static void a_relative_folder_is_refused_by_the_install(void) {
    static const char *const VARIABLES[] = {"HUB_OPENCODE_DIR", "OPENCODE_CONFIG_DIR", "XDG_CONFIG_HOME"};
    for (size_t index = 0; index < sizeof VARIABLES / sizeof *VARIABLES; index++) {
        char label[32];
        host_world world;
        snprintf(label, sizeof label, "relative-%d", (int)index);
        start_opencode_world(&world, label);
        put_opencode(&world);
        expect_refused_install(&world, VARIABLES[index], "relative/one", VARIABLES[index]);
        expect_unregistered(&world, VARIABLES[index]);
        finish_world(&world);
    }
}

static void an_entry_the_user_changed_is_kept_beside_the_new_one(void) {
    static const char CHANGED[] = "// changed by the user";
    host_world world;
    start_world_over_data(&world, "changed", LOADER_PATH);
    write_in(world.base.user, ENTRY, CHANGED);
    expect_install(&world, 0, NULL, "over an entry the user changed");
    expect_registered(&world, NATIVE_VERSION, "over an entry the user changed");
    expect_entry(&world, "over an entry the user changed");
    char *kept = text_in(world.base.user, ENTRY ".yours");
    check_text(kept, CHANGED, "what the user had");
    spisor_memory_release(kept);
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
        CASE(its_command_and_its_keeper_say_that_they_cannot_run_yet),
        CASE(a_missing_opencode_is_told_and_nothing_is_written),
        CASE(files_from_before_spisor_are_named_and_stay),
        CASE(it_takes_the_place_of_the_loader_that_was_data),
        CASE(one_that_broke_off_over_the_loader_that_was_data_is_finished),
        CASE(the_tool_writes_the_entry_below_any_name),
        CASE(an_install_is_refused_while_the_service_runs),
        CASE(what_an_install_did_not_come_to_is_done_by_its_command),
        CASE(a_word_it_does_not_know_is_refused),
        CASE(a_remove_takes_its_entry_and_nothing_of_the_users),
        CASE(its_own_files_are_not_taken_for_opencode),
        CASE(a_strangers_file_at_the_entry_is_refused_and_stays),
        CASE(a_link_at_the_entry_is_not_written_through),
        CASE(a_relative_folder_is_refused_by_the_install),
        CASE(an_entry_the_user_changed_is_kept_beside_the_new_one),
    };
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        if (count < 2 || strcmp(arguments[1], CASES[index].name) == 0) {
            CASES[index].prove();
        }
    }
    return summary_with_links("register_test");
}
