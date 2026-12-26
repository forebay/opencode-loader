#include "home.h"

#include <stdlib.h>

#include "allocation_failure.h"
#include "check.h"
#include "entry.h"
#include "spisor/file.h"
#include "spisor/path.h"

#if defined(_WIN32)
#define IS_WINDOWS 1
#define ROOT "C:\\"
#define OPENCODE_FILE "opencode.exe"
#else
#include <sys/stat.h>
#define IS_WINDOWS 0
#define ROOT "/"
#define OPENCODE_FILE "opencode"
#endif

#define USER ROOT "users/maria"

typedef struct variable {
    const char *name;
    const char *value;
} variable;

#define MOST_VARIABLES 4

static cJSON *environment_of(const variable *variables) {
    cJSON *environment = cJSON_CreateObject();
    for (size_t index = 0; index < MOST_VARIABLES && variables[index].name != NULL; index++) {
        CHECK(cJSON_AddStringToObject(environment, variables[index].name, variables[index].value) != NULL);
    }
    return environment;
}

static char *joined(const char *folder, const char *name) {
    const char *segments[2] = {folder, name};
    return spisor_path_join(IS_WINDOWS, segments, 2);
}

static void expect_home(const variable *variables, const char *folder, const char *name, const char *label) {
    cJSON *environment = environment_of(variables);
    cJSON *refusal = NULL;
    char *home = opencode_home(environment, &refusal);
    char *expected = joined(folder, name);
    check_text(home, expected, label);
    CHECK(refusal == NULL);
    spisor_memory_release(expected);
    spisor_memory_release(home);
    cJSON_Delete(refusal);
    cJSON_Delete(environment);
}

static void the_home_is_the_first_that_is_named(void) {
    static const variable ALL[MOST_VARIABLES] = {{"HUB_OPENCODE_DIR", ROOT "hub"},
                                                 {"OPENCODE_CONFIG_DIR", ROOT "own"},
                                                 {"XDG_CONFIG_HOME", ROOT "xdg"},
                                                 {"HOME", USER}};
    static const variable BESIDE_EMPTY[MOST_VARIABLES] = {{"HUB_OPENCODE_DIR", ""},
                                                          {"OPENCODE_CONFIG_DIR", ROOT "own"},
                                                          {"HOME", USER}};
    static const variable XDG[MOST_VARIABLES] = {{"XDG_CONFIG_HOME", ROOT "xdg"}, {"HOME", USER}};
    static const variable RELATIVE_XDG[MOST_VARIABLES] = {{"XDG_CONFIG_HOME", "xdg"}, {"HOME", USER}};
    static const variable USER_ALONE[MOST_VARIABLES] = {{"HOME", USER}};
    expect_home(ALL, ROOT "hub", ".", "the one for this loader");
    expect_home(BESIDE_EMPTY, ROOT "own", ".", "OpenCode's own");
    expect_home(XDG, ROOT "xdg", "opencode", "below an absolute XDG_CONFIG_HOME");
    expect_home(RELATIVE_XDG, USER, ".config/opencode", "a relative XDG_CONFIG_HOME, which OpenCode passes over");
    expect_home(USER_ALONE, USER, ".config/opencode", "the user's");
}

static void expect_refused(const variable *variables, const char *said, const char *label) {
    cJSON *environment = environment_of(variables);
    cJSON *refusal = NULL;
    char *home = opencode_home(environment, &refusal);
    const char *message = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "message"));
    const char *fix = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "fix"));
    CHECK(home == NULL);
    if (message == NULL || fix == NULL || strstr(message, said) == NULL || strstr(fix, said) == NULL) {
        fprintf(stderr, "%s: refused as \"%s\", \"%s\"\n", label, message == NULL ? "" : message, fix == NULL ? "" : fix);
        check_failures++;
    }
    spisor_memory_release(home);
    cJSON_Delete(refusal);
    cJSON_Delete(environment);
}

static void what_names_no_home_is_refused(void) {
    static const variable HUB[MOST_VARIABLES] = {{"HUB_OPENCODE_DIR", "hub"}, {"HOME", USER}};
    static const variable OWN[MOST_VARIABLES] = {{"OPENCODE_CONFIG_DIR", "./own"}, {"HOME", USER}};
    static const variable NOTHING[MOST_VARIABLES] = {{"PATH", ROOT "bin"}};
    expect_refused(HUB, "HUB_OPENCODE_DIR", "a relative folder for this loader");
    expect_refused(OWN, "OPENCODE_CONFIG_DIR", "a relative folder of OpenCode's");
    expect_refused(NOTHING, "HOME", "no home at all");
}

static void write_at(const char *folder, const char *name) {
    char *path = joined(folder, name);
    char *parent = joined(path, "..");
    CHECK(spisor_make_directories(parent) == SPISOR_OK);
    CHECK(spisor_replace_file(path, (const uint8_t *)"x", 1) == SPISOR_OK);
#if !defined(_WIN32)
    CHECK(chmod(path, 0755) == 0);
#endif
    spisor_memory_release(parent);
    spisor_memory_release(path);
}

static void opencode_is_there_by_its_command_or_its_folder(void) {
    char *bin = joined(SCRATCH_PATH, "bin");
    char *home = joined(SCRATCH_PATH, "home");
    char *missing = joined(SCRATCH_PATH, "missing");
    write_at(bin, OPENCODE_FILE);
    write_at(home, "opencode.json");
    const variable with_command[MOST_VARIABLES] = {{"PATH", bin}};
    const variable without[MOST_VARIABLES] = {{"PATH", home}};
    cJSON *found = environment_of(with_command);
    cJSON *not_found = environment_of(without);
    int out_of_memory = 0;
    CHECK(opencode_is_there(found, missing, &out_of_memory));
    CHECK(opencode_is_there(not_found, home, &out_of_memory));
    CHECK(!opencode_is_there(not_found, missing, &out_of_memory));
    CHECK(!out_of_memory);
    cJSON_Delete(not_found);
    cJSON_Delete(found);
    spisor_memory_release(missing);
    spisor_memory_release(home);
    spisor_memory_release(bin);
}

static const char *const EARLIER[] = {
    "plugin/opencode-loader.js",   "plugin/plugin-updater.js", "plugin/antigravity-auth.js",
    "plugin/claude-code-auth.js", "plugin/custom-auth.js",    "plugin/stub-auth.js",
    "frontdoor"};
#define EARLIER_COUNT (sizeof EARLIER / sizeof *EARLIER)

static void each_earlier_file_is_named_and_stays(void) {
    int out_of_memory = 0;
    for (size_t index = 0; index < EARLIER_COUNT; index++) {
        char name[64];
        snprintf(name, sizeof name, "earlier-%d", (int)index);
        char *home = joined(SCRATCH_PATH, name);
        char *path = joined(home, EARLIER[index]);
        write_at(home, EARLIER[index]);
        char *said = opencode_earlier_files(home, &out_of_memory);
        CHECK(said != NULL && strstr(said, path) != NULL);
        CHECK(said != NULL && strstr(said, "move them out of that folder yourself") != NULL);
        CHECK(spisor_probe_file(path) == SPISOR_FILE_PRESENT);
        spisor_memory_release(said);
        spisor_memory_release(path);
        spisor_memory_release(home);
    }
    char *all = joined(SCRATCH_PATH, "earlier-all");
    for (size_t index = 0; index < EARLIER_COUNT; index++) {
        write_at(all, EARLIER[index]);
    }
    char *said = opencode_earlier_files(all, &out_of_memory);
    for (size_t index = 0; index < EARLIER_COUNT; index++) {
        char *path = joined(all, EARLIER[index]);
        CHECK(said != NULL && strstr(said, path) != NULL);
        spisor_memory_release(path);
    }
    spisor_memory_release(said);
    spisor_memory_release(all);
    char *none = joined(SCRATCH_PATH, "bin");
    CHECK(opencode_earlier_files(none, &out_of_memory) == NULL);
    CHECK(!out_of_memory);
    spisor_memory_release(none);
}

/** One call under a failing allocator: 1 when it answered, 0 when it said that memory ran out. */
typedef int (*failing_call)(void);

static cJSON *failing_environment;
static char *failing_home;

static int home_answers(void) {
    cJSON *refusal = NULL;
    char *home = opencode_home(failing_environment, &refusal);
    int is_answered = home != NULL || refusal != NULL;
    spisor_memory_release(home);
    cJSON_Delete(refusal);
    return is_answered;
}

static int presence_answers(void) {
    int out_of_memory = 0;
    int is_there = opencode_is_there(failing_environment, failing_home, &out_of_memory);
    CHECK(is_there || out_of_memory);
    return !out_of_memory;
}

static int earlier_answers(void) {
    int out_of_memory = 0;
    char *said = opencode_earlier_files(failing_home, &out_of_memory);
    CHECK((said == NULL) == (out_of_memory != 0));
    spisor_memory_release(said);
    return !out_of_memory;
}

static int entry_answers(void) {
    opencode_entry entry;
    int is_made = opencode_make_entry(&entry, failing_home, SCRATCH_PATH);
    CHECK(!is_made || (entry.folder != NULL && entry.file != NULL && entry.text != NULL));
    opencode_free_entry(&entry);
    return is_made;
}

static void fail_each_allocation(allocation_failure_mode mode) {
    static const failing_call CALLS[] = {home_answers, presence_answers, earlier_answers, entry_answers};
    for (size_t index = 0; index < sizeof CALLS / sizeof *CALLS; index++) {
        uint64_t attempt = 1;
        for (int is_done = 0; !is_done && attempt < 5000; attempt++) {
            fail_allocation(mode, attempt);
            is_done = CALLS[index]();
            fail_allocation(mode, 0);
        }
        if (attempt < 3 || attempt >= 5000) {
            fprintf(stderr, "call %d%s: %d attempts\n", (int)index, allocation_failure_mode_name(mode), (int)attempt);
            check_failures++;
        }
    }
}

static void memory_that_runs_out_is_told(void) {
    static const variable NAMED[MOST_VARIABLES] = {{"HOME", USER}, {"PATH", ROOT "nothing"}};
    failing_environment = environment_of(NAMED);
    failing_home = joined(SCRATCH_PATH, "earlier-all");
    in_every_failure_mode(fail_each_allocation);
    spisor_memory_release(failing_home);
    cJSON_Delete(failing_environment);
}

int main(void) {
    the_home_is_the_first_that_is_named();
    what_names_no_home_is_refused();
    opencode_is_there_by_its_command_or_its_folder();
    each_earlier_file_is_named_and_stays();
    memory_that_runs_out_is_told();
    return check_summary("home_test");
}
