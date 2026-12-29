#include "default_model.h"

#include <string.h>

#include "cli/refusal.h"
#include "folder_path.h"
#include "json_edit.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_file.h"

#define MODEL_MEMBER "model"
#define CONFIG_FILE_COUNT 2

/** In the order OpenCode reads them. It makes the last one where there is none. */
static const char *const CONFIG_FILES[CONFIG_FILE_COUNT] = {"opencode.json", "opencode.jsonc"};

/** One of the files as it stands: its bytes, NULL where it is not there, and the model it names, NULL for none. */
typedef struct config_file {
    char *path;
    char *bytes;
    size_t length;
    char *model;
} config_file;

typedef struct config_files {
    config_file files[CONFIG_FILE_COUNT];
} config_files;

static int refuse(const char *path, const char *what, const char *fix, cJSON **refusal) {
    const char *message[2] = {path, what};
    *refusal = cli_refusal(message, 2, fix);
    return 0;
}

/** The bytes of the file at path, NULL where it is not there; 0 as read_default_model. */
static int read_bytes(const char *path, char **bytes, size_t *length, cJSON **refusal) {
    spisor_read_outcome outcome;
    *length = 0;
    *bytes = (char *)spisor_read_file_reporting(path, length, &outcome);
    if (outcome != SPISOR_READ_FAILED) {
        return outcome == SPISOR_READ_DONE;
    }
    spisor_file_presence presence = spisor_probe_file(path);
    if (presence == SPISOR_FILE_MISSING || presence == SPISOR_FILE_OUT_OF_MEMORY) {
        return presence == SPISOR_FILE_MISSING;
    }
    return refuse(path, " cannot be read", "close what holds it, or see to it that you may read it", refusal);
}

static const char *text_of(const cJSON *object, const char *name) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, name));
}

/** The model value names, freed; NULL with *is_known 0 when it names none, and with it 1 when memory runs out. */
static char *model_named(const cJSON *value, int *is_known) {
    const char *provider = text_of(value, "providerID");
    const char *model = text_of(value, "model");
    const char *variant = text_of(value, "variant");
    const char *whole = cJSON_GetStringValue(value);
    const char *parts[] = {provider, "/", model, variant == NULL ? "" : "#", variant == NULL ? "" : variant};
    *is_known = whole != NULL || (provider != NULL && model != NULL);
    return whole != NULL ? spisor_memory_duplicate_text(whole)
           : *is_known   ? spisor_joined_text(parts, sizeof parts / sizeof *parts)
                         : NULL;
}

static int take_model(config_file *file, const cJSON *settings, cJSON **refusal) {
    int is_known = 1;
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(settings, MODEL_MEMBER);
    if (value == NULL || cJSON_IsNull(value)) {
        return 1;
    }
    file->model = model_named(value, &is_known);
    return is_known ? file->model != NULL
                    : refuse(file->path, " holds something else than a model under " MODEL_MEMBER, "mend it in an editor",
                             refusal);
}

static int read_file(config_file *file, cJSON **refusal) {
    spisor_json_file_state state;
    if (!read_bytes(file->path, &file->bytes, &file->length, refusal)) {
        return 0;
    }
    if (file->bytes == NULL) {
        return 1;
    }
    cJSON *settings = spisor_parse_json_text((const uint8_t *)file->bytes, file->length, &state);
    int is_read = cJSON_IsObject(settings)                   ? take_model(file, settings, refusal)
                  : state == SPISOR_JSON_FILE_OUT_OF_MEMORY ? 0
                                                            : refuse(file->path, " holds no settings that can be read",
                                                                     "mend it in an editor", refusal);
    cJSON_Delete(settings);
    return is_read;
}

/** Reads both files of home, for free_files whatever comes back; 0 as read_default_model. */
static int read_files(const char *home, config_files *read, cJSON **refusal) {
    int is_read = 1;
    memset(read, 0, sizeof *read);
    *refusal = NULL;
    for (size_t index = 0; is_read && index < CONFIG_FILE_COUNT; index++) {
        config_file *file = &read->files[index];
        file->path = path_in(home, CONFIG_FILES[index]);
        is_read = file->path != NULL && read_file(file, refusal);
    }
    return is_read;
}

static void free_files(config_files *read) {
    for (size_t index = 0; index < CONFIG_FILE_COUNT; index++) {
        spisor_memory_release(read->files[index].path);
        spisor_memory_release(read->files[index].bytes);
        spisor_memory_release(read->files[index].model);
    }
}

/** The file whose model counts; where none names one, that which is to: the last there is, or the one OpenCode makes. */
static config_file *counting_file(config_files *read) {
    config_file *last = NULL;
    for (size_t index = CONFIG_FILE_COUNT; index-- > 0;) {
        config_file *file = &read->files[index];
        if (file->model != NULL) {
            return file;
        }
        last = last == NULL && file->bytes != NULL ? file : last;
    }
    return last == NULL ? &read->files[CONFIG_FILE_COUNT - 1] : last;
}

int read_default_model(const char *home, default_model *model, cJSON **refusal) {
    config_files read;
    model->name = NULL;
    int is_read = read_files(home, &read, refusal);
    if (is_read) {
        config_file *file = counting_file(&read);
        model->name = file->model;
        file->model = NULL;
    }
    free_files(&read);
    return is_read;
}

void free_default_model(default_model *model) {
    spisor_memory_release(model->name);
    model->name = NULL;
}

static json_edit_outcome edit_file(const config_file *file, const char *wanted, json_edit_text *edited) {
    static const char *const KEY[1] = {MODEL_MEMBER};
    cJSON *key = cJSON_CreateStringArray(KEY, 1);
    cJSON *value = wanted == NULL ? NULL : cJSON_CreateString(wanted);
    json_edit_outcome outcome = JSON_EDIT_OUT_OF_MEMORY;
    if (key != NULL && (wanted == NULL || value != NULL)) {
        outcome = wanted == NULL        ? json_edit_remove(file->bytes, file->length, key, 0, edited)
                  : file->bytes != NULL ? json_edit_set(file->bytes, file->length, key, value, edited)
                  : json_edit_new_document(key, value, edited) ? JSON_EDIT_DONE
                                                               : JSON_EDIT_OUT_OF_MEMORY;
    }
    cJSON_Delete(value);
    cJSON_Delete(key);
    return outcome;
}

/** Whether the file at path still holds what was read of it: DEFAULT_MODEL_CHANGED when it does. */
static default_model_change look_again(const config_file *file, cJSON **refusal) {
    size_t length = 0;
    char *bytes = NULL;
    if (!read_bytes(file->path, &bytes, &length, refusal)) {
        return DEFAULT_MODEL_REFUSED;
    }
    int is_same = bytes == NULL || file->bytes == NULL ? bytes == file->bytes
                                                       : length == file->length && memcmp(bytes, file->bytes, length) == 0;
    spisor_memory_release(bytes);
    return is_same ? DEFAULT_MODEL_CHANGED : DEFAULT_MODEL_OVERTAKEN;
}

static default_model_change write_file(const config_file *file, const json_edit_text *edited, cJSON **refusal) {
    default_model_change change = look_again(file, refusal);
    if (change != DEFAULT_MODEL_CHANGED) {
        return change;
    }
    spisor_status written = spisor_replace_file(file->path, (const uint8_t *)edited->bytes, edited->length);
    if (written == SPISOR_REFUSED) {
        refuse(file->path, " cannot be written", "close what holds it, or see to it that you may write it", refusal);
    }
    return written == SPISOR_OK ? DEFAULT_MODEL_CHANGED : DEFAULT_MODEL_REFUSED;
}

static default_model_change set_in(const config_file *file, const char *wanted, cJSON **refusal) {
    json_edit_text edited = {NULL, 0, {0, 0, 0}};
    json_edit_outcome outcome = edit_file(file, wanted, &edited);
    if (outcome == JSON_EDIT_MALFORMED) {
        refuse(file->path, " is written in a way this loader cannot change", "set " MODEL_MEMBER " in an editor", refusal);
    }
    default_model_change change = outcome == JSON_EDIT_DONE ? write_file(file, &edited, refusal) : DEFAULT_MODEL_REFUSED;
    spisor_memory_release(edited.bytes);
    return change;
}

static int is_same_name(const char *one, const char *other) {
    return one == NULL || other == NULL ? one == other : strcmp(one, other) == 0;
}

static int make_home(const char *home, cJSON **refusal) {
    spisor_status made = spisor_make_directories(home);
    return made == SPISOR_REFUSED ? refuse(home, " cannot be made", "see to it that you may write there", refusal)
                                  : made == SPISOR_OK;
}

default_model_change change_default_model(const char *home, const char *seen, const char *wanted, cJSON **refusal) {
    config_files read;
    default_model_change change = DEFAULT_MODEL_REFUSED;
    if (read_files(home, &read, refusal)) {
        const config_file *file = counting_file(&read);
        change = !is_same_name(file->model, seen)     ? DEFAULT_MODEL_OVERTAKEN
                 : is_same_name(file->model, wanted) ? DEFAULT_MODEL_CHANGED
                 : make_home(home, refusal)          ? set_in(file, wanted, refusal)
                                                     : DEFAULT_MODEL_REFUSED;
    }
    free_files(&read);
    return change;
}
