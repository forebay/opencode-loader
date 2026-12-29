#include "register.h"

#include <string.h>

#include "cli/refusal.h"
#include "entry.h"
#include "home.h"
#include "opencode.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

/** Tells the user of files from before spisor; 0 when memory runs out. */
static int say_earlier_files(spisor_program *program, const char *home) {
    int out_of_memory = 0;
    char *said = opencode_earlier_files(home, &out_of_memory);
    if (said != NULL) {
        spisor_program_say(program, said, NULL);
    }
    spisor_memory_release(said);
    return !out_of_memory;
}

/** One of the frame's ways to register, whose answer is dropped. */
typedef int (*registering)(spisor_program *program, const spisor_program_registration *registration, cJSON **refusal);

static int register_whole(spisor_program *program, const spisor_program_registration *registration, cJSON **refusal) {
    return spisor_program_register(program, registration, NULL, refusal);
}

static int register_entry(spisor_program *program, const char *home, const opencode_entry *entry, registering way,
                          cJSON **refusal) {
    runtime_change settings = SPISOR_INIT(runtime_change);
    runtime_change plugins = SPISOR_INIT(runtime_change);
    runtime_change file = SPISOR_INIT(runtime_change);
    settings.kind = RUNTIME_CHANGE_KIND_DIRECTORY;
    settings.path = home;
    plugins.kind = RUNTIME_CHANGE_KIND_DIRECTORY;
    plugins.path = entry->folder;
    file.kind = RUNTIME_CHANGE_KIND_FILE;
    file.path = entry->file;
    file.content = entry->text;
    const runtime_settled_change changes[] = {{&settings}, {&plugins}, {&file}};
    const spisor_program_registration registration = {
        .home = home, .requires_command = 1, .changes = changes, .change_count = 3};
    return way(program, &registration, refusal);
}

static int register_with(spisor_program *program, const char *home, cJSON **refusal) {
    opencode_entry entry;
    int is_registering = spisor_program_is_registering(program);
    int is_told = !is_registering || say_earlier_files(program, home);
    int is_registered = opencode_make_entry(&entry, home, spisor_program_cache(program)) && is_told &&
                        register_entry(program, home, &entry,
                                       is_registering ? register_whole : spisor_program_finish_registration, refusal);
    opencode_free_entry(&entry);
    return is_registered;
}

/** An install is told that OpenCode is missing; any other start leaves the entry to the next install. */
static int leave_unregistered(spisor_program *program, cJSON **refusal) {
    return !spisor_program_is_registering(program) ||
           spisor_program_report_missing(program, "OpenCode was not found: neither its command nor its folder is there",
                                         "install OpenCode, then run the install of the loader again", refusal);
}

int opencode_register(spisor_program *program, cJSON **refusal) {
    int is_there = 0;
    *refusal = NULL;
    char *home = spisor_program_find_home(program, OPENCODE_HOME_PLACES, OPENCODE_HOME_PLACE_COUNT, refusal);
    int is_done = home != NULL && opencode_look(program, home, &is_there, refusal) &&
                  (is_there ? register_with(program, home, refusal) : leave_unregistered(program, refusal));
    spisor_memory_release(home);
    return is_done;
}

static int is_as_written(const opencode_entry *entry) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *text = (char *)spisor_read_file_reporting(entry->file, &length, &outcome);
    int is_same = text != NULL && length == strlen(entry->text) && memcmp(text, entry->text, length) == 0;
    spisor_memory_release(text);
    return is_same;
}

static int refuse_changed(const opencode_entry *entry, cJSON **refusal) {
    const char *message[] = {entry->file, ", by which OpenCode knows the providers you set up, is not as this version wrote it"};
    *refusal = cli_refusal(message, 2, "delete that file, then start again");
    return 0;
}

/** @implNote An empty OPENCODE_CONFIG_DIR is a folder to OpenCode, the one it is started in, and no variable to others. */
static int refuse_empty_folder(cJSON **refusal) {
    static const char *const MESSAGE = OPENCODE_CONFIG_VARIABLE
        " is set to nothing, so OpenCode would look for its plugins in whatever folder it is started in";
    *refusal = cli_refusal(&MESSAGE, 1, "unset it, or have it name a folder");
    return 0;
}

static int refuse_other_folder(const char *read, const char *home, cJSON **refusal) {
    const char *message[] = {"OpenCode reads its plugins from ", read, ", and what brings your providers into it lies in ", home};
    *refusal = cli_refusal(message, 4, "start " LOADER_COMMAND " in a terminal of its own");
    return 0;
}

/** Whether an OpenCode started in environment reads its plugins from home; 0 as opencode_mend_entry. */
static int is_read_from(const cJSON *environment, const char *home, cJSON **refusal) {
    const char *named = spisor_program_variable(environment, OPENCODE_CONFIG_VARIABLE);
    if (named != NULL && *named == '\0') {
        return refuse_empty_folder(refusal);
    }
    char *read = spisor_program_home(environment, OPENCODE_HOME_PLACES, OPENCODE_HOME_PLACE_COUNT, refusal);
    int is_same = read != NULL && (strcmp(read, home) == 0 || refuse_other_folder(read, home, refusal));
    spisor_memory_release(read);
    return is_same;
}

int opencode_mend_entry(spisor_program *program, const cJSON *environment, cJSON **refusal) {
    opencode_entry entry;
    *refusal = NULL;
    char *home = spisor_program_find_home(program, OPENCODE_HOME_PLACES, OPENCODE_HOME_PLACE_COUNT, refusal);
    if (home == NULL || !is_read_from(environment, home, refusal)) {
        spisor_memory_release(home);
        return 0;
    }
    int is_whole = opencode_make_entry(&entry, home, spisor_program_cache(program)) &&
                   (is_as_written(&entry) || (register_entry(program, home, &entry, register_whole, refusal) &&
                                              (is_as_written(&entry) || refuse_changed(&entry, refusal))));
    opencode_free_entry(&entry);
    spisor_memory_release(home);
    return is_whole;
}
