#include "loader_world.h"

/**
 * @file
 * `oc` with words that start OpenCode, which is a stand-in that writes down how it was called. The layers are those of the
 * keeper's test, told by files how they stand.
 */

#define SUITE "start"
#define ENTRY ".config/opencode/plugins/spisor-opencode-loader.js"
#define WITHOUT "`opencode` starts OpenCode without the providers you set up for oc"
#define NOT_A_KEY "sk-not-a-real-key"
#define MOST_WORDS 8
#define SOONEST_TOLD_MILLISECONDS 1500
#define LATEST_TOLD_MILLISECONDS 8000

static void tell(const host_world *world, const char *name, const char *text) {
    char path[64];
    snprintf(path, sizeof path, "stand-in/%s", name);
    write_in(world->base.state, path, text);
}

static void start_installed_world(host_world *world, const char *label) {
    start_opencode_world(world, SUITE, label, KEEPING_LOADER_PATH);
    put_opencode(world);
    expect_install(world, 0, NULL, label);
    tell(world, "opens", "");
}

typedef struct given_variable {
    const char *name;
    const char *value;
} given_variable;

static const given_variable NOTHING_MORE[] = {{NULL, NULL}};

/** Begins `oc` with the NULL-ended words and beside the world's variables those given, which a NULL name ends. */
static void type_words(host_world *world, program *run, const char *const *words, const given_variable *given) {
    const char *arguments[MOST_WORDS + 3] = {LOADER, "open"};
    char label[32];
    for (size_t index = 0; index < MOST_WORDS && words[index] != NULL; index++) {
        arguments[index + 2] = words[index];
    }
    snprintf(label, sizeof label, "typed-%d", ++world->runs);
    prepare_program(run, world->streams, label);
    char *starter = starter_path_of(world);
    cJSON *list = strings_of(arguments);
    cJSON *environment = world_environment(world);
    cJSON_AddStringToObject(environment, "TOLD_APPLICATION_FOLDER", world->signals);
    for (; given->name != NULL; given++) {
        cJSON_DeleteItemFromObjectCaseSensitive(environment, given->name);
        cJSON_AddStringToObject(environment, given->name, given->value);
    }
    program_start(run, starter, list, environment, world->base.root, 1);
    cJSON_Delete(environment);
    cJSON_Delete(list);
    spisor_memory_release(starter);
}

static void forget_in(const char *folder, const char *name) {
    char *path = runtime_joined(folder, name);
    (void)remove(path);
    spisor_memory_release(path);
}

static void expect_in(const char *folder, const char *name, const char *expected, const char *label) {
    char *text = text_in(folder, name);
    check_text(text == NULL ? "" : text, expected, label);
    spisor_memory_release(text);
}

/** Expects OpenCode to have been called as expected, beside being asked for its version. */
static void expect_calls(const host_world *world, const char *expected, const char *label) {
    static const char ASKED[] = "--version\n";
    char *calls = text_in(world->signals, "calls");
    char *asked = calls == NULL ? NULL : strstr(calls, ASKED);
    if (asked != NULL) {
        memmove(asked, asked + strlen(ASKED), strlen(asked + strlen(ASKED)) + 1);
    }
    check_text(calls == NULL ? "" : calls, expected, label);
    spisor_memory_release(calls);
}

/** Expects `oc` with words to end with code, to have started OpenCode as called and to have asked asked of the layers. */
static void expect_start(host_world *world, const char *const *words, int code, const char *called, const char *asked) {
    program run;
    forget_in(world->signals, "calls");
    forget_in(world->base.state, "stand-in/asked");
    type_words(world, &run, words, NOTHING_MORE);
    int answered = program_finish(&run, 60000);
    if (answered != code) {
        fprintf(stderr, "%s: it answered %d, expected %d: %s\n", called, answered, code, run.err);
        check_failures++;
    }
    expect_calls(world, called, called);
    if (asked != NULL) {
        expect_in(world->base.state, "stand-in/asked", asked, called);
    }
    program_free(&run);
}

/** Expects `oc .` to start nothing and to say said and how OpenCode starts without the providers. */
static void expect_no_start_with(host_world *world, const given_variable *given, const char *said) {
    static const char *const WORDS[] = {".", NULL};
    program run;
    forget_in(world->signals, "calls");
    type_words(world, &run, WORDS, given);
    CHECK(program_finish(&run, 60000) == 1);
    expect_contains(run.err, said, "why nothing started");
    expect_contains(run.err, "OpenCode was not started", said);
    expect_contains(run.err, WITHOUT, said);
    expect_calls(world, "", said);
    program_free(&run);
}

static void expect_no_start(host_world *world, const char *said) {
    expect_no_start_with(world, NOTHING_MORE, said);
}

static void what_was_typed_reaches_opencode(void) {
    static const char *const FOLDER[] = {".", NULL};
    static const char *const RUN[] = {"run", "plant a \"tree\"", NULL};
    static const char *const THEIRS[] = {"--server", "http://localhost:1", NULL};
    static const char *const LIST[] = {"auth", "list", NULL};
    static const char *const UPDATE[] = {"update", NULL};
    host_world world;
    start_installed_world(&world, "typed");
    expect_start(&world, FOLDER, 0, "--standalone .\n", NULL);
    write_in(world.signals, "run.code", "7");
    expect_start(&world, RUN, 7, "run --standalone plant a \"tree\"\n", NULL);
    expect_start(&world, THEIRS, 0, "--server http://localhost:1\n", "");
    expect_start(&world, LIST, 0, "auth list\n", "");
    expect_start(&world, UPDATE, 0, "update\n", "");
    finish_world(&world);
}

static void wait_for(const char *folder, const char *name) {
    double since = runtime_now_milliseconds();
    while (!exists_in(folder, name) && runtime_now_milliseconds() - since < 60000) {
        runtime_pause_milliseconds(20);
    }
    CHECK(exists_in(folder, name));
}

static void the_providers_stay_while_opencode_runs(void) {
    static const char *const WORDS[] = {".", NULL};
    host_world world;
    program run;
    start_installed_world(&world, "held");
    write_in(world.signals, "standalone.hang", "");
    type_words(&world, &run, WORDS, NOTHING_MORE);
    wait_for(world.signals, "standalone.started");
    char *asked = text_in(world.base.state, "stand-in/asked");
    CHECK(asked != NULL && strncmp(asked, "opened for a start\nheld for ", strlen("opened for a start\nheld for ")) == 0);
    CHECK(asked == NULL || strstr(asked, "left") == NULL);
    spisor_memory_release(asked);
    write_in(world.signals, "standalone.go", "");
    CHECK(program_finish(&run, 60000) == 0);
    asked = text_in(world.base.state, "stand-in/asked");
    expect_contains(asked, "left in their time\n", "once OpenCode ended");
    expect_contains(run.err, "a layer warns as it opens", "what a layer warns of");
    spisor_memory_release(asked);
    program_free(&run);
    finish_world(&world);
}

static void where_the_providers_cannot_be_there_nothing_starts(void) {
    host_world world;
    start_installed_world(&world, "refused");
    tell(&world, "opens", "refuse");
    expect_no_start(&world, "the stand-in opens nothing");
    tell(&world, "opens", "");
    tell(&world, "front-door", "missing");
    expect_no_start(&world, "is switched on but not installed");
    tell(&world, "front-door", "unknown");
    expect_no_start(&world, "could not see which of your providers are there");
    tell(&world, "front-door", "");
    write_in(world.base.user, ENTRY, "somebody's own");
    expect_no_start(&world, "is not as this version wrote it");
    expect_in(world.base.user, ENTRY, "somebody's own", "what somebody wrote stays");
    finish_world(&world);
}

static void an_entry_that_is_gone_is_written_again(void) {
    static const char *const WORDS[] = {".", NULL};
    host_world world;
    start_installed_world(&world, "mended");
    char *before = text_in(world.base.user, ENTRY);
    forget_in(world.base.user, ENTRY);
    expect_start(&world, WORDS, 0, "--standalone .\n", NULL);
    expect_in(world.base.user, ENTRY, before, "the entry");
    spisor_memory_release(before);
    finish_world(&world);
}

/** OpenCode never knew the variable, so an entry in the folder it names would be read by nobody. */
static void a_variable_opencode_does_not_know_moves_no_entry(void) {
    static const char *const WORDS[] = {".", NULL};
    host_world world;
    program run;
    start_installed_world(&world, "unknown");
    char *before = text_in(world.base.user, ENTRY);
    char *folder = runtime_joined(world.base.root, "hub");
    forget_in(world.base.user, ENTRY);
    type_words(&world, &run, WORDS, (const given_variable[]){{"HUB_OPENCODE_DIR", folder}, {NULL, NULL}});
    CHECK(program_finish(&run, 60000) == 0);
    expect_in(world.base.user, ENTRY, before, "the entry where OpenCode reads it");
    CHECK(!exists_in(folder, "plugins"));
    program_free(&run);
    spisor_memory_release(folder);
    spisor_memory_release(before);
    finish_world(&world);
}

/** The note of a launch around this one, which set the folder of OpenCode to folder; freed. */
static char *note_of_folder(const char *folder) {
    cJSON *note = cJSON_CreateObject();
    cJSON *changed = cJSON_AddObjectToObject(note, "changed");
    cJSON_AddStringToObject(cJSON_AddObjectToObject(changed, "OPENCODE_CONFIG_DIR"), "set", folder);
    cJSON_AddStringToObject(note, "loader", "quill-loader");
    char *printed = cJSON_PrintUnformatted(note);
    char *text = copy_text(printed);
    cJSON_free(printed);
    cJSON_Delete(note);
    return text;
}

static void where_opencode_would_read_another_folder_nothing_starts(void) {
    host_world world;
    start_installed_world(&world, "elsewhere");
    char *folder = runtime_joined(world.base.root, "outer");
    char *note = note_of_folder(folder);
    forget_in(world.base.user, ENTRY);
    expect_no_start_with(&world, (const given_variable[]){{"OPENCODE_CONFIG_DIR", folder}, {"SPISOR_LAUNCH", note}, {NULL, NULL}},
                         "OpenCode reads its plugins from ");
    expect_no_start_with(&world, (const given_variable[]){{"OPENCODE_CONFIG_DIR", ""}, {NULL, NULL}}, "OPENCODE_CONFIG_DIR");
    spisor_memory_release(note);
    spisor_memory_release(folder);
    finish_world(&world);
}

static void an_opencode_that_is_too_old_is_named_and_not_started(void) {
    static const char *const WORDS[] = {".", NULL};
    static const char *const UPDATE[] = {"update", NULL};
    static const char *const FIT[] = {"opencode v2.5.1\n", "2.10.0\n", "3.0.0\n", "0.0.0-dev-202612\n", "local\n"};
    static const char *const OLD[] = {"1.19.6\n", "opencode v2.5.0\n", "2.4.11\n"};
    static const char *const NAMED[] = {"OpenCode 1.19.6 is too old", "OpenCode 2.5.0 is too old", "OpenCode 2.4.11 is too old"};
    host_world world;
    start_installed_world(&world, "old");
    for (size_t index = 0; index < sizeof OLD / sizeof *OLD; index++) {
        write_in(world.signals, "version.out", OLD[index]);
        expect_no_start(&world, NAMED[index]);
        expect_no_start(&world, "2.5.1");
    }
    expect_start(&world, UPDATE, 0, "update\n", "");
    for (size_t index = 0; index < sizeof FIT / sizeof *FIT; index++) {
        write_in(world.signals, "version.out", FIT[index]);
        expect_start(&world, WORDS, 0, "--standalone .\n", NULL);
    }
    finish_world(&world);
}

static int is_wait_told(const char *said) {
    return strstr(said, "has not said yet which version it is") != NULL;
}

static void wait_until_told(const program *run) {
    double since = runtime_now_milliseconds();
    int is_told = 0;
    while (!is_told && runtime_now_milliseconds() - since < 60000) {
        char *said = read_text_file(run->err_path);
        is_told = is_wait_told(said);
        spisor_memory_release(said);
        runtime_pause_milliseconds(20);
    }
}

/** Starts OpenCode, whose version is to come once version.go is there, and waits until it was asked for. */
static void start_silent_opencode(host_world *world, program *run, const given_variable *given) {
    static const char *const WORDS[] = {".", NULL};
    forget_in(world->signals, "calls");
    forget_in(world->signals, "version.started");
    forget_in(world->signals, "version.go");
    write_in(world->signals, "version.hang", "");
    type_words(world, run, WORDS, given);
    wait_for(world->signals, "version.started");
}

static void finish_silent_opencode(host_world *world, program *run) {
    write_in(world->signals, "version.go", "");
    CHECK(program_finish(run, 60000) == 0);
    expect_calls(world, "--standalone .\n", "after the wait");
}

/** On a slow machine a version that comes at once is waited for too, so only a word that comes too soon is one too many. */
static void a_short_wait_for_the_version_is_not_told(void) {
    host_world world;
    program run;
    start_installed_world(&world, "quick");
    double began = runtime_now_milliseconds();
    start_silent_opencode(&world, &run, NOTHING_MORE);
    finish_silent_opencode(&world, &run);
    CHECK(!is_wait_told(run.err) || runtime_now_milliseconds() - began >= SOONEST_TOLD_MILLISECONDS);
    program_free(&run);
    finish_world(&world);
}

/** A system may wake who waits later than asked, as macOS does, and the user is told in time all the same. */
static void a_long_wait_for_the_version_is_told_in_time(void) {
    static const given_variable LATE[] = {{"WAKES_LATE_BY", "300"}, {NULL, NULL}};
    host_world world;
    program run;
    start_installed_world(&world, "slow");
    start_silent_opencode(&world, &run, LATE);
    double asked = runtime_now_milliseconds();
    wait_until_told(&run);
    CHECK(runtime_now_milliseconds() - asked < LATEST_TOLD_MILLISECONDS);
    finish_silent_opencode(&world, &run);
    CHECK(is_wait_told(run.err));
    program_free(&run);
    finish_world(&world);
}

static void a_front_door_that_is_switched_off_is_told_and_opencode_starts(void) {
    static const char *const WORDS[] = {".", NULL};
    host_world world;
    program run;
    start_installed_world(&world, "off");
    tell(&world, "front-door", "off");
    type_words(&world, &run, WORDS, NOTHING_MORE);
    CHECK(program_finish(&run, 60000) == 0);
    expect_contains(run.err, "OpenCode starts with its own providers alone", "a front door that is off");
    expect_calls(&world, "--standalone .\n", "a front door that is off");
    program_free(&run);
    finish_world(&world);
}

static void a_refusal_repeats_nothing_that_was_typed(void) {
    static const char *const WORDS[] = {"run", NOT_A_KEY, NULL};
    host_world world;
    program run;
    start_installed_world(&world, "secret");
    tell(&world, "opens", "refuse");
    type_words(&world, &run, WORDS, NOTHING_MORE);
    CHECK(program_finish(&run, 60000) == 1);
    CHECK(strstr(run.err, NOT_A_KEY) == NULL && strstr(run.out, NOT_A_KEY) == NULL);
    program_free(&run);
    finish_world(&world);
}

/** A launch around this one whose note cannot be read left every variable as it is, which is told once. */
static void a_note_that_cannot_be_read_is_told(void) {
    static const char *const WORDS[] = {"auth", "list", NULL};
    host_world world;
    program run;
    start_installed_world(&world, "note");
    type_words(&world, &run, WORDS, (const given_variable[]){{"SPISOR_LAUNCH", "no note"}, {NULL, NULL}});
    CHECK(program_finish(&run, 60000) == 0);
    expect_contains(run.err, "cannot be read", "a note that is none");
    program_free(&run);
    finish_world(&world);
}

int main(void) {
    what_was_typed_reaches_opencode();
    the_providers_stay_while_opencode_runs();
    where_the_providers_cannot_be_there_nothing_starts();
    an_entry_that_is_gone_is_written_again();
    a_variable_opencode_does_not_know_moves_no_entry();
    where_opencode_would_read_another_folder_nothing_starts();
    an_opencode_that_is_too_old_is_named_and_not_started();
    a_short_wait_for_the_version_is_not_told();
    a_long_wait_for_the_version_is_told_in_time();
    a_front_door_that_is_switched_off_is_told_and_opencode_starts();
    a_refusal_repeats_nothing_that_was_typed();
    a_note_that_cannot_be_read_is_told();
    return check_summary("start_test");
}
