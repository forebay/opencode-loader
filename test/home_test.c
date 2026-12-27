#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "home.h"

#include <errno.h>
#include <stdlib.h>

#include "allocation_failure.h"
#include "check.h"
#include "desktop_app.h"
#include "entry.h"
#include "folder_path.h"
#include "opencode.h"
#include "others.h"
#include "spisor/file.h"
#include "spisor/json_allocation.h"

#if !defined(_WIN32)
#include <unistd.h>
#endif

#if defined(_WIN32)
#define ROOT "C:\\"
#define USER_VARIABLE "USERPROFILE"
#else
#define ROOT "/"
#define USER_VARIABLE "HOME"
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

static void expect_home(const variable *variables, const char *folder, const char *name, const char *label) {
    cJSON *environment = environment_of(variables);
    cJSON *refusal = NULL;
    char *home = spisor_program_home(environment, OPENCODE_HOME_PLACES, OPENCODE_HOME_PLACE_COUNT, &refusal);
    char *expected = path_in(folder, name);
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
    static const variable USER_ALONE[MOST_VARIABLES] = {{"HOME", USER}};
    expect_home(ALL, ROOT "hub", ".", "the one for this loader");
    expect_home(BESIDE_EMPTY, ROOT "own", ".", "OpenCode's own");
    expect_home(XDG, ROOT "xdg", "opencode", "below an absolute XDG_CONFIG_HOME");
    expect_home(USER_ALONE, USER, ".config/opencode", "the user's");
}

static void expect_refused(const variable *variables, const char *said, const char *label) {
    cJSON *environment = environment_of(variables);
    cJSON *refusal = NULL;
    char *home = spisor_program_home(environment, OPENCODE_HOME_PLACES, OPENCODE_HOME_PLACE_COUNT, &refusal);
    const char *message = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "message"));
    const char *fix = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "fix"));
    CHECK(home == NULL);
    if (message == NULL || fix == NULL || strstr(message, said) == NULL || strstr(fix, said) == NULL) {
        fprintf(stderr, "%s: refused as \"%s\", \"%s\"\n", label, message == NULL ? "" : message,
                fix == NULL ? "" : fix);
        check_failures++;
    }
    spisor_memory_release(home);
    cJSON_Delete(refusal);
    cJSON_Delete(environment);
}

static void what_names_no_home_is_refused(void) {
    static const variable HUB[MOST_VARIABLES] = {{"HUB_OPENCODE_DIR", "hub"}, {"HOME", USER}};
    static const variable OWN[MOST_VARIABLES] = {{"OPENCODE_CONFIG_DIR", "./own"}, {"HOME", USER}};
    static const variable XDG[MOST_VARIABLES] = {{"XDG_CONFIG_HOME", "xdg"}, {"HOME", USER}};
    static const variable USER_RELATIVE[MOST_VARIABLES] = {{"HOME", "maria"}};
    static const variable NOTHING[MOST_VARIABLES] = {{"PATH", ROOT "bin"}};
    expect_refused(HUB, "HUB_OPENCODE_DIR", "a relative folder for this loader");
    expect_refused(OWN, "OPENCODE_CONFIG_DIR", "a relative folder of OpenCode's");
    expect_refused(XDG, "XDG_CONFIG_HOME", "a relative XDG_CONFIG_HOME, below which OpenCode finds no plugin");
    expect_refused(USER_RELATIVE, "HOME", "a relative home of the user");
    expect_refused(NOTHING, USER_VARIABLE, "no home at all");
}

static void write_at(const char *folder, const char *name) {
    char *path = path_in(folder, name);
    char *parent = path_in(path, "..");
    CHECK(spisor_make_directories(parent) == SPISOR_OK);
    CHECK(spisor_replace_file(path, (const uint8_t *)"x", 1) == SPISOR_OK);
    spisor_memory_release(parent);
    spisor_memory_release(path);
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
        char *home = path_in(SCRATCH_PATH, name);
        char *path = path_in(home, EARLIER[index]);
        write_at(home, EARLIER[index]);
        char *said = opencode_earlier_files(home, &out_of_memory);
        CHECK(said != NULL && strstr(said, path) != NULL);
        CHECK(said != NULL && strstr(said, "move them out of that folder yourself") != NULL);
        CHECK(spisor_probe_file(path) == SPISOR_FILE_PRESENT);
        spisor_memory_release(said);
        spisor_memory_release(path);
        spisor_memory_release(home);
    }
    char *all = path_in(SCRATCH_PATH, "earlier-all");
    for (size_t index = 0; index < EARLIER_COUNT; index++) {
        write_at(all, EARLIER[index]);
    }
    char *said = opencode_earlier_files(all, &out_of_memory);
    for (size_t index = 0; index < EARLIER_COUNT; index++) {
        char *path = path_in(all, EARLIER[index]);
        CHECK(said != NULL && strstr(said, path) != NULL);
        spisor_memory_release(path);
    }
    spisor_memory_release(said);
    spisor_memory_release(all);
    char *none = path_in(SCRATCH_PATH, "none");
    CHECK(opencode_earlier_files(none, &out_of_memory) == NULL);
    CHECK(!out_of_memory);
    spisor_memory_release(none);
}

static void expect_others(const char *home, spisor_file_presence expected, const char *label) {
    spisor_file_presence found = opencode_find_others(home);
    if (found != expected) {
        fprintf(stderr, "%s: answered %d, expected %d\n", label, (int)found, (int)expected);
        check_failures++;
    }
}

static void write_own_files(const char *home) {
    write_at(home, "config/settings.json");
    write_at(home, "config/.settings.lock");
    write_at(home, "config/stub-plugin.json");
    write_at(home, "config/access/stub-plugin.json");
    write_at(home, "plugins/" LOADER_ENTRY_FILE);
}

static void only_what_is_not_the_loaders_own_counts(void) {
    static const char *const OTHERS[] = {"opencode.jsonc",   "service.json",     "plugins/mine.js",
                                         "node_modules/x/x", "m\xC3\xBCller"};
    char *none = path_in(SCRATCH_PATH, "none");
    char *empty = path_in(SCRATCH_PATH, "empty");
    char *own = path_in(SCRATCH_PATH, "own");
    CHECK(spisor_make_directories(empty) == SPISOR_OK);
    write_own_files(own);
    expect_others(none, SPISOR_FILE_MISSING, "no folder");
    expect_others(empty, SPISOR_FILE_MISSING, "an empty folder");
    expect_others(own, SPISOR_FILE_MISSING, "a folder with the loader's own files");
    for (size_t index = 0; index < sizeof OTHERS / sizeof *OTHERS; index++) {
        char name[64];
        snprintf(name, sizeof name, "others-%d", (int)index);
        char *home = path_in(SCRATCH_PATH, name);
        write_own_files(home);
        write_at(home, OTHERS[index]);
        expect_others(home, SPISOR_FILE_PRESENT, OTHERS[index]);
        spisor_memory_release(home);
    }
    char *file = path_in(SCRATCH_PATH, "file");
    write_at(file, "plugins");
    expect_others(file, SPISOR_FILE_PRESENT, "a file where the loader has a folder");
    spisor_memory_release(file);
    spisor_memory_release(own);
    spisor_memory_release(empty);
    spisor_memory_release(none);
}

static void expect_app(const char *program, int expected, const char *label) {
    int out_of_memory = 0;
    int is_app = opencode_is_desktop_app(program, &out_of_memory);
    if (is_app != expected || out_of_memory) {
        fprintf(stderr, "%s: answered %d, expected %d\n", label, is_app, expected);
        check_failures++;
    }
}

/** A program of its package, given as where it lies and a file of the same package, and whether it opens a window. */
typedef struct package {
    const char *program;
    const char *beside;
    int is_app;
} package;

static void the_desktop_app_is_known_by_what_lies_beside_it(void) {
    static const package PACKAGES[] = {
        {"usr/bin/opencode", "usr/share/opencode/apparmor-profile", 1},
        {"usr/bin/opencode", "usr/share/opencode/opencode-cli", 1},
        {"usr/bin/opencode-dev", "usr/share/opencode-dev/apparmor-profile", 1},
        {"Programs/OpenCode/OpenCode.exe", "Programs/OpenCode/resources/app.asar", 1},
        {"OpenCode.app/Contents/MacOS/OpenCode", "OpenCode.app/Contents/Resources/opencode-cli", 1},
        {"usr/bin/opencode", "usr/share/opencode/completions", 0},
        {"usr/bin/opencode", "usr/share/other/apparmor-profile", 0},
        {"usr/tools/opencode", "usr/share/opencode/apparmor-profile", 0},
        {"usr/share/opencode/opencode-cli", "usr/share/opencode/apparmor-profile", 0},
        {"OpenCode.app/Contents/Resources/opencode-cli", "OpenCode.app/Contents/Resources/app.asar", 0},
        {"Programs/OpenCode/resources/opencode-cli.exe", "Programs/OpenCode/resources/app.asar", 0},
        {"node_modules/@opencode/cli/bin/opencode", "node_modules/@opencode/cli/package.json", 0},
    };
    for (size_t index = 0; index < sizeof PACKAGES / sizeof *PACKAGES; index++) {
        char name[64];
        snprintf(name, sizeof name, "package-%d", (int)index);
        char *root = path_in(SCRATCH_PATH, name);
        char *program = path_in(root, PACKAGES[index].program);
        write_at(root, PACKAGES[index].program);
        write_at(root, PACKAGES[index].beside);
        expect_app(program, PACKAGES[index].is_app, PACKAGES[index].program);
        spisor_memory_release(program);
        spisor_memory_release(root);
    }
}

#if !defined(_WIN32)
static void a_link_to_the_desktop_app_is_known(void) {
    char *root = path_in(SCRATCH_PATH, "package-0");
    char *program = path_in(root, "usr/bin/opencode");
    char *link = path_in(root, "opencode");
    CHECK(symlink(program, link) == 0 || errno == EEXIST);
    expect_app(link, 1, "a link to the desktop app");
    spisor_memory_release(link);
    spisor_memory_release(program);
    spisor_memory_release(root);
}

static void a_link_is_judged_by_its_target_alone(void) {
    char *root = path_in(SCRATCH_PATH, "linked");
    char *program = path_in(root, "cli/opencode");
    char *link = path_in(root, "usr/bin/opencode");
    write_at(root, "cli/opencode");
    write_at(root, "usr/bin/readme");
    write_at(root, "usr/share/opencode/apparmor-profile");
    CHECK(symlink(program, link) == 0 || errno == EEXIST);
    expect_app(link, 0, "a link to the command line where the desktop app has its own");
    spisor_memory_release(link);
    spisor_memory_release(program);
    spisor_memory_release(root);
}
#endif

/** One call under a failing allocator: 1 when it answered, 0 when it said that memory ran out. */
typedef int (*failing_call)(void);

static cJSON *failing_environment;
static char *failing_home;
static char *failing_own;
static char *failing_program;

static int home_answers(void) {
    cJSON *refusal = NULL;
    char *home = spisor_program_home(failing_environment, OPENCODE_HOME_PLACES, OPENCODE_HOME_PLACE_COUNT, &refusal);
    int is_answered = home != NULL || refusal != NULL;
    spisor_memory_release(home);
    cJSON_Delete(refusal);
    return is_answered;
}

static int earlier_answers(void) {
    int out_of_memory = 0;
    char *said = opencode_earlier_files(failing_home, &out_of_memory);
    CHECK((said == NULL) == (out_of_memory != 0));
    spisor_memory_release(said);
    return !out_of_memory;
}

static int others_answer(void) {
    return opencode_find_others(failing_own) != SPISOR_FILE_OUT_OF_MEMORY;
}

static int app_answers(void) {
    int out_of_memory = 0;
    int is_app = opencode_is_desktop_app(failing_program, &out_of_memory);
    CHECK(is_app || out_of_memory);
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
    static const failing_call CALLS[] = {home_answers, earlier_answers, others_answer, app_answers, entry_answers};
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
    static const variable NAMED[MOST_VARIABLES] = {{"HOME", USER}};
    failing_environment = environment_of(NAMED);
    failing_home = path_in(SCRATCH_PATH, "earlier-all");
    failing_own = path_in(SCRATCH_PATH, "own");
    failing_program = path_in(SCRATCH_PATH, "package-0/usr/bin/opencode");
    in_every_failure_mode(fail_each_allocation);
    spisor_memory_release(failing_program);
    spisor_memory_release(failing_own);
    spisor_memory_release(failing_home);
    cJSON_Delete(failing_environment);
}

int main(void) {
    spisor_json_use_library_allocator();
    the_home_is_the_first_that_is_named();
    what_names_no_home_is_refused();
    each_earlier_file_is_named_and_stays();
    only_what_is_not_the_loaders_own_counts();
    the_desktop_app_is_known_by_what_lies_beside_it();
#if !defined(_WIN32)
    a_link_to_the_desktop_app_is_known();
    a_link_is_judged_by_its_target_alone();
#endif
    memory_that_runs_out_is_told();
    return check_summary("home_test");
}
