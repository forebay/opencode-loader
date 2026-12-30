#include "find_command.h"

#include <string.h>

#include "cli/refusal.h"
#include "desktop_app.h"
#include "folder_path.h"
#include "opencode.h"
#include "program/environment.h"
#include "runtime/detect.h"
#include "spisor/allocation.h"

#define DETECT_REVISION 1
#define PATH_VARIABLE "PATH"
#define ENDINGS_VARIABLE "PATHEXT"
/** What Windows looks for behind .EXE, which the desktop app has: a script beside it. */
#define SCRIPT_ENDINGS ".BAT;.CMD"

typedef struct search {
    const runtime_detect_definition *detect;
    /** The program's own, but for a PATH of one folder. */
    cJSON *environment;
    /** The same, but for scripts alone. */
    cJSON *for_scripts;
    opencode_command *found;
    cJSON **refusal;
} search;

/** Keeps program, which is freed or taken, as what it is; 0 when memory runs out. */
static int keep(opencode_command *found, char *program) {
    int out_of_memory = 0;
    char **kind = opencode_is_desktop_app(program, &out_of_memory) ? &found->desktop_app : &found->path;
    if (*kind != NULL || out_of_memory) {
        spisor_memory_release(program);
        return !out_of_memory;
    }
    *kind = program;
    return 1;
}

static int look_on_path(const search *searched, const cJSON *environment) {
    const runtime_detect_definition *detect = searched->detect;
    runtime_detect_on_path_argument argument = SPISOR_INIT(runtime_detect_on_path_argument);
    runtime_detect_on_path_answer answer = SPISOR_INIT(runtime_detect_on_path_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    runtime_variable *variables = spisor_program_variables(environment, &argument.environment_count);
    argument.binary = OPENCODE_BINARY;
    argument.environment = variables;
    spisor_status status =
        variables == NULL ? SPISOR_OUT_OF_MEMORY : detect->on_path(detect->context, &argument, &answer, &why);
    char *program = status == SPISOR_OK ? spisor_memory_duplicate_text(answer.path) : NULL;
    if (why.detail != NULL) {
        *searched->refusal = cli_refusal(&why.detail, 1, why.fix);
    }
    detect->release_answer(detect->context, &answer);
    detect->release_refusal(detect->context, &why);
    spisor_memory_release(variables);
    return status == SPISOR_NONE || (program != NULL && keep(searched->found, program));
}

static int look_in(const search *searched, cJSON *environment, const char *folder) {
    return spisor_program_set_variable(environment, PATH_VARIABLE, folder) && look_on_path(searched, environment);
}

/** @implNote The service answers the first program of a folder alone, which on Windows hides a script beside the app. */
static int look_in_folder(const search *searched, const char *folder) {
    int is_done = look_in(searched, searched->environment, folder);
    int may_hide_a_script = IS_WINDOWS && searched->found->path == NULL;
    return is_done && (!may_hide_a_script || look_in(searched, searched->for_scripts, folder));
}

/**
 * Looks through folders, the text of a PATH, one after the other, as the service answers a PATH's first program alone.
 */
static int look_through(const search *searched, char *folders) {
    int is_done = 1;
    for (char *folder = folders; folder != NULL && is_done && searched->found->path == NULL;) {
        char *end = strchr(folder, IS_WINDOWS ? ';' : ':');
        if (end != NULL) {
            *end = '\0';
        }
        is_done = *folder == '\0' || look_in_folder(searched, folder);
        folder = end == NULL ? NULL : end + 1;
    }
    return is_done;
}

int opencode_find_command(spisor_program *program, opencode_command *found, cJSON **refusal) {
    memset(found, 0, sizeof *found);
    const runtime_detect_definition *detect = spisor_program_service(program, "detect", DETECT_REVISION, refusal);
    const char *path = spisor_program_variable(spisor_program_environment(program), PATH_VARIABLE);
    if (detect == NULL || path == NULL) {
        return detect != NULL;
    }
    char *folders = spisor_memory_duplicate_text(path);
    search searched = {detect, cJSON_Duplicate(spisor_program_environment(program), 1),
                       cJSON_Duplicate(spisor_program_environment(program), 1), found, refusal};
    int is_ready = folders != NULL && searched.environment != NULL && searched.for_scripts != NULL &&
                   spisor_program_set_variable(searched.for_scripts, ENDINGS_VARIABLE, SCRIPT_ENDINGS);
    int is_done = is_ready && look_through(&searched, folders);
    cJSON_Delete(searched.environment);
    cJSON_Delete(searched.for_scripts);
    spisor_memory_release(folders);
    return is_done;
}

void opencode_free_command(opencode_command *found) {
    spisor_memory_release(found->path);
    spisor_memory_release(found->desktop_app);
}
