#include "recent_models.h"

#include "folder_path.h"
#include "opencode.h"
#include "program/environment.h"
#include "spisor/allocation.h"
#include "spisor/json_file.h"

#define MODELS_FILE "model.json"

static const spisor_program_home_place STATE_PLACES[] = {
    {"XDG_STATE_HOME", OPENCODE_CONFIG_NAME, 1},
    {NULL, ".local/state/" OPENCODE_CONFIG_NAME, 0},
};

static const char *text_of(const cJSON *object, const char *name) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, name));
}

/** What the file in OpenCode's state folder holds, freed; NULL where it cannot be read, or with *out_of_memory set. */
static cJSON *read_kept(const cJSON *environment, int *out_of_memory) {
    cJSON *refusal = NULL;
    spisor_json_file_state state = SPISOR_JSON_FILE_ABSENT;
    char *folder = spisor_program_home(environment, STATE_PLACES, sizeof STATE_PLACES / sizeof *STATE_PLACES, &refusal);
    char *path = folder == NULL ? NULL : path_in(folder, MODELS_FILE);
    cJSON *kept = path == NULL ? NULL : spisor_read_json_file(path, &state);
    *out_of_memory = (path == NULL && refusal == NULL) || state == SPISOR_JSON_FILE_OUT_OF_MEMORY;
    spisor_memory_release(path);
    spisor_memory_release(folder);
    cJSON_Delete(refusal);
    return kept;
}

/** Adds the model told to names, nothing for what names none; 0 when memory runs out. */
static int add_model(cJSON *names, const cJSON *told) {
    const char *parts[] = {text_of(told, "providerID"), "/", text_of(told, "modelID")};
    if (parts[0] == NULL || parts[2] == NULL) {
        return 1;
    }
    char *whole = spisor_joined_text(parts, 3);
    cJSON *name = whole == NULL ? NULL : cJSON_CreateString(whole);
    spisor_memory_release(whole);
    if (name != NULL && cJSON_AddItemToArray(names, name)) {
        return 1;
    }
    cJSON_Delete(name);
    return 0;
}

cJSON *recent_models(const cJSON *environment) {
    const cJSON *told;
    int out_of_memory = 0;
    cJSON *kept = read_kept(environment, &out_of_memory);
    const cJSON *recent = cJSON_GetObjectItemCaseSensitive(kept, "recent");
    cJSON *names = cJSON_CreateArray();
    int is_whole = !out_of_memory && names != NULL;
    cJSON_ArrayForEach(told, recent) {
        is_whole = is_whole && add_model(names, told);
    }
    cJSON_Delete(kept);
    if (!is_whole) {
        cJSON_Delete(names);
        return NULL;
    }
    return names;
}
