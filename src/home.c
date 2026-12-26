#include "home.h"

#include <stddef.h>
#include <string.h>

#include "cli/refusal.h"
#include "opencode.h"
#include "runtime/src/host_path.h"
#include "runtime/src/user_home.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "src/on_path.h"
#include "src/text_builder.h"
#include "src/text_copy.h"

#define USER_FOLDER ".config/" OPENCODE_CONFIG_NAME

/** The plugins folder OpenCode had before `plugins`, which it still loads from. */
#define EARLIER_FOLDER "plugin/"

static const char *const EARLIER_FILES[] = {
    EARLIER_FOLDER LOADER_ID ".js",      EARLIER_FOLDER "plugin-updater.js", EARLIER_FOLDER "antigravity-auth.js",
    EARLIER_FOLDER "claude-code-auth.js", EARLIER_FOLDER "custom-auth.js",    EARLIER_FOLDER "stub-auth.js",
    "frontdoor"};

/** The value of a variable that is set and not empty, else NULL. */
static const char *value_of(const cJSON *environment, const char *name) {
    const char *value = runtime_environment_text(environment, name);
    return value == NULL || value[0] == '\0' ? NULL : value;
}

static cJSON *relative_refusal(const char *name, const char *value) {
    const char *message[] = {name, " is \"", value, "\", which is a relative path"};
    const char *fix_parts[] = {"set ", name, " to an absolute path, or unset it"};
    char *fix = spisor_joined_text(fix_parts, 3);
    cJSON *refusal = fix == NULL ? NULL : cli_refusal(message, 4, fix);
    spisor_memory_release(fix);
    return refusal;
}

static char *default_home(const cJSON *environment, cJSON **refusal) {
    const char *settings = value_of(environment, "XDG_CONFIG_HOME");
    if (settings != NULL && spisor_path_is_absolute(RUNTIME_HOST_IS_WINDOWS, settings)) {
        return runtime_joined(settings, OPENCODE_CONFIG_NAME);
    }
    const char *user = runtime_user_home_of(environment);
    if (user == NULL) {
        const char *message[] = {"neither " LOADER_HOME_VARIABLE " nor " RUNTIME_HOME_VARIABLE
                                 " says where OpenCode keeps its settings"};
        *refusal = cli_refusal(message, 1, "set " RUNTIME_HOME_VARIABLE " to the folder of your user");
        return NULL;
    }
    return runtime_joined(user, USER_FOLDER);
}

char *opencode_home(const cJSON *environment, cJSON **refusal) {
    static const char *const NAMED[] = {LOADER_HOME_VARIABLE, OPENCODE_CONFIG_VARIABLE};
    *refusal = NULL;
    for (size_t index = 0; index < sizeof NAMED / sizeof *NAMED; index++) {
        const char *value = value_of(environment, NAMED[index]);
        if (value != NULL && !spisor_path_is_absolute(RUNTIME_HOST_IS_WINDOWS, value)) {
            *refusal = relative_refusal(NAMED[index], value);
            return NULL;
        }
        if (value != NULL) {
            return runtime_joined(value, ".");
        }
    }
    return default_home(environment, refusal);
}

int opencode_is_there(const cJSON *environment, const char *home, int *out_of_memory) {
    char *command = NULL;
    spisor_on_path_status status = spisor_find_on_path(RUNTIME_HOST_IS_WINDOWS, OPENCODE_BINARY, environment, &command);
    spisor_memory_release(command);
    spisor_file_presence folder = status == SPISOR_ON_PATH_ABSENT ? spisor_probe_file(home) : SPISOR_FILE_MISSING;
    *out_of_memory = status == SPISOR_ON_PATH_OUT_OF_MEMORY || folder == SPISOR_FILE_OUT_OF_MEMORY;
    return status == SPISOR_ON_PATH_FOUND || folder == SPISOR_FILE_PRESENT;
}

/** Adds path to *list, a text freed or NULL for none yet; 0 when memory runs out. */
static int add_path(char **list, const char *path) {
    const char *parts[] = {*list, ", ", path};
    char *longer = *list == NULL ? spisor_copy_text(path) : spisor_joined_text(parts, 3);
    if (longer == NULL) {
        return 0;
    }
    spisor_memory_release(*list);
    *list = longer;
    return 1;
}

/** Adds the earlier file name to *list when it lies in home; 0 when memory runs out. */
static int add_when_there(char **list, const char *home, const char *name) {
    char *path = runtime_joined(home, name);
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
    const char *parts[] = {"files of the loader and its login plugins from before spisor still lie in OpenCode's folder, "
                           "which tries to load the plugins among them at every start: ",
                           list,
                           "; move them out of that folder yourself when you no longer use them; nothing here moves or "
                           "deletes them"};
    char *said = list == NULL || *out_of_memory ? NULL : spisor_joined_text(parts, 3);
    *out_of_memory = *out_of_memory || (list != NULL && said == NULL);
    spisor_memory_release(list);
    return said;
}
