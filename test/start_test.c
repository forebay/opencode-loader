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

/** Begins `oc` with the NULL-ended words, note, NULL for none, being that of a launch around it. */
static void type_words(host_world *world, program *run, const char *const *words, const char *note) {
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
    if (note != NULL) {
        cJSON_AddStringToObject(environment, "SPISOR_LAUNCH", note);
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

/** Expects `oc` with words to end with code, to have started OpenCode as called and to have asked asked of the layers. */
static void expect_start(host_world *world, const char *const *words, int code, const char *called, const char *asked) {
    program run;
    forget_in(world->signals, "calls");
    forget_in(world->base.state, "stand-in/asked");
    type_words(world, &run, words, NULL);
    int answered = program_finish(&run, 60000);
    if (answered != code) {
        fprintf(stderr, "%s: it answered %d, expected %d: %s\n", called, answered, code, run.err);
        check_failures++;
    }
    expect_in(world->signals, "calls", called, called);
    if (asked != NULL) {
        expect_in(world->base.state, "stand-in/asked", asked, called);
    }
    program_free(&run);
}

/** Expects `oc .` to start nothing and to say said and how OpenCode starts without the providers. */
static void expect_no_start(host_world *world, const char *said) {
    static const char *const WORDS[] = {".", NULL};
    program run;
    forget_in(world->signals, "calls");
    type_words(world, &run, WORDS, NULL);
    CHECK(program_finish(&run, 60000) == 1);
    expect_contains(run.err, said, "why nothing started");
    expect_contains(run.err, "OpenCode was not started", said);
    expect_contains(run.err, WITHOUT, said);
    expect_in(world->signals, "calls", "", said);
    program_free(&run);
}

static void what_was_typed_reaches_opencode(void) {
    static const char *const FOLDER[] = {".", NULL};
    static const char *const RUN[] = {"run", "plant a \"tree\"", NULL};
    static const char *const THEIRS[] = {"--server", "http://localhost:1", NULL};
    static const char *const LIST[] = {"auth", "list", NULL};
    host_world world;
    start_installed_world(&world, "typed");
    expect_start(&world, FOLDER, 0, "--standalone .\n", NULL);
    write_in(world.signals, "run.code", "7");
    expect_start(&world, RUN, 7, "run --standalone plant a \"tree\"\n", NULL);
    expect_start(&world, THEIRS, 0, "--server http://localhost:1\n", "");
    expect_start(&world, LIST, 0, "auth list\n", "");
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
    type_words(&world, &run, WORDS, NULL);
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

static void a_front_door_that_is_switched_off_is_told_and_opencode_starts(void) {
    static const char *const WORDS[] = {".", NULL};
    host_world world;
    program run;
    start_installed_world(&world, "off");
    tell(&world, "front-door", "off");
    type_words(&world, &run, WORDS, NULL);
    CHECK(program_finish(&run, 60000) == 0);
    expect_contains(run.err, "OpenCode starts with its own providers alone", "a front door that is off");
    expect_in(world.signals, "calls", "--standalone .\n", "a front door that is off");
    program_free(&run);
    finish_world(&world);
}

static void a_refusal_repeats_nothing_that_was_typed(void) {
    static const char *const WORDS[] = {"run", NOT_A_KEY, NULL};
    host_world world;
    program run;
    start_installed_world(&world, "secret");
    tell(&world, "opens", "refuse");
    type_words(&world, &run, WORDS, NULL);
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
    type_words(&world, &run, WORDS, "no note");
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
    a_front_door_that_is_switched_off_is_told_and_opencode_starts();
    a_refusal_repeats_nothing_that_was_typed();
    a_note_that_cannot_be_read_is_told();
    return check_summary("start_test");
}
