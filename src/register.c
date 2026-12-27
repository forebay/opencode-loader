#include "register.h"

#include "entry.h"
#include "home.h"
#include "spisor/allocation.h"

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

static int register_entry(spisor_program *program, const char *home, const opencode_entry *entry, cJSON **refusal) {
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
    spisor_program_registration registration = {
        .home = home, .requires_command = 1, .changes = changes, .change_count = 3};
    return spisor_program_is_registering(program)
               ? spisor_program_register(program, &registration, NULL, refusal)
               : spisor_program_finish_registration(program, &registration, refusal);
}

static int register_with(spisor_program *program, const char *home, cJSON **refusal) {
    opencode_entry entry;
    int is_told = !spisor_program_is_registering(program) || say_earlier_files(program, home);
    int is_registered = opencode_make_entry(&entry, home, spisor_program_cache(program)) && is_told &&
                        register_entry(program, home, &entry, refusal);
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
