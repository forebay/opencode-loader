#include "opencode_models.h"

#include <string.h>

#include "opencode.h"
#include "program/command_answer.h"
#include "spisor/allocation.h"

#define MODELS_COMMAND OPENCODE_BINARY " models"
/** OpenCode loads its plugins before it answers, on a slow disk for many seconds. */
#define PATIENCE_MILLISECONDS 60000

/** Adds line where it is a name, which has a provider and a model; what else is said there is passed over. */
static int add_name(cJSON *names, const char *line) {
    const char *slash = strchr(line, '/');
    if (slash == NULL || slash == line || slash[1] == '\0' || strchr(line, ' ') != NULL) {
        return 1;
    }
    cJSON *name = cJSON_CreateString(line);
    if (name != NULL && cJSON_AddItemToArray(names, name)) {
        return 1;
    }
    cJSON_Delete(name);
    return 0;
}

/** Adds the names in text, which is cut into its lines; 0 when memory runs out. */
static int add_names(cJSON *names, char *text) {
    int is_whole = 1;
    while (is_whole && *text != '\0') {
        size_t length = strcspn(text, "\r\n");
        int is_last = text[length] == '\0';
        text[length] = '\0';
        is_whole = add_name(names, text);
        text += length + (is_last ? 0 : 1);
    }
    return is_whole;
}

static cJSON *read_models(const spisor_program_asked_place *place, const cli_quiet_answer *answer, cJSON **refusal) {
    (void)place;
    if (answer->exit_code != 0) {
        *refusal = spisor_program_said_failure(answer, MODELS_COMMAND);
        return NULL;
    }
    char *text = spisor_memory_duplicate_text(answer->output);
    cJSON *names = cJSON_CreateArray();
    int is_whole = text != NULL && names != NULL && add_names(names, text);
    spisor_memory_release(text);
    if (!is_whole) {
        cJSON_Delete(names);
        return NULL;
    }
    return names;
}

static const char *const WORDS[] = {"models", NULL};

const spisor_program_question OPENCODE_MODELS = {WORDS, PATIENCE_MILLISECONDS, read_models, 0};
