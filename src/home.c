#include "home.h"

#include "find_command.h"
#include "folder_path.h"
#include "opencode.h"
#include "others.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "src/text_builder.h"

const spisor_program_home_place OPENCODE_HOME_PLACES[OPENCODE_HOME_PLACE_COUNT] = {
    {LOADER_HOME_VARIABLE, NULL, 0},
    {OPENCODE_CONFIG_VARIABLE, NULL, 0},
    {"XDG_CONFIG_HOME", OPENCODE_CONFIG_NAME, 0},
    {NULL, ".config/" OPENCODE_CONFIG_NAME, 0},
};

/** The plugins folder OpenCode had before `plugins`, which it still loads from. */
#define EARLIER_FOLDER "plugin/"

static const char *const EARLIER_FILES[] = {
    EARLIER_FOLDER LOADER_ID ".js",      EARLIER_FOLDER "plugin-updater.js", EARLIER_FOLDER "antigravity-auth.js",
    EARLIER_FOLDER "claude-code-auth.js", EARLIER_FOLDER "custom-auth.js",    EARLIER_FOLDER "stub-auth.js",
    "frontdoor"};

int opencode_look(spisor_program *program, const char *home, int *is_there, cJSON **refusal) {
    opencode_command found;
    int is_searched = opencode_find_command(program, &found, refusal);
    *is_there = found.path != NULL || found.desktop_app != NULL;
    opencode_free_command(&found);
    if (!is_searched) {
        return 0;
    }
    spisor_file_presence others = *is_there ? SPISOR_FILE_PRESENT : opencode_find_others(home);
    *is_there = others == SPISOR_FILE_PRESENT;
    return others != SPISOR_FILE_OUT_OF_MEMORY;
}

/** Adds path to *list, a text freed or NULL for none yet; 0 when memory runs out. */
static int add_path(char **list, const char *path) {
    const char *parts[] = {*list, ", ", path};
    char *longer = *list == NULL ? spisor_memory_duplicate_text(path) : spisor_joined_text(parts, 3);
    if (longer == NULL) {
        return 0;
    }
    spisor_memory_release(*list);
    *list = longer;
    return 1;
}

/** Adds the earlier file name to *list when it lies in home; 0 when memory runs out. */
static int add_when_there(char **list, const char *home, const char *name) {
    char *path = path_in(home, name);
    spisor_file_presence presence = path == NULL ? SPISOR_FILE_OUT_OF_MEMORY : spisor_probe_file(path);
    int is_done = presence != SPISOR_FILE_OUT_OF_MEMORY && (presence != SPISOR_FILE_PRESENT || add_path(list, path));
    spisor_memory_release(path);
    return is_done;
}

char *opencode_earlier_files(const char *home, int *out_of_memory) {
    char *list = NULL;
    *out_of_memory = 0;
    for (size_t index = 0; index < sizeof EARLIER_FILES / sizeof *EARLIER_FILES && !*out_of_memory; index++) {
        *out_of_memory = !add_when_there(&list, home, EARLIER_FILES[index]);
    }
    const char *parts[] = {"files of the loader and its login plugins from before spisor still lie in OpenCode's "
                           "folder, which tries to load the plugins among them at every start: ",
                           list,
                           "; move them out of that folder yourself when you no longer use them; nothing here moves or "
                           "deletes them"};
    char *said = list == NULL || *out_of_memory ? NULL : spisor_joined_text(parts, 3);
    *out_of_memory = *out_of_memory || (list != NULL && said == NULL);
    spisor_memory_release(list);
    return said;
}
