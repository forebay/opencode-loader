#include "default_model.h"

#include <stdio.h>
#include <string.h>

#include "json_edit.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

#define MODEL_MEMBER "model"
#define AGENT_MEMBER "default_agent"

/** The files, and the model each names, NULL for none. */
typedef struct named_models {
    opencode_config config;
    char *names[CONFIG_FILE_COUNT];
} named_models;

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

/** The line of file the value of `model` begins in; 0 when memory runs out. */
static size_t line_of_model(const config_file *file) {
    static const char *const MEMBER = MODEL_MEMBER;
    cJSON *key = cJSON_CreateStringArray(&MEMBER, 1);
    json_span value = {0, 0};
    size_t line = key != NULL && json_edit_find_value(file->bytes, file->length, key, &value);
    for (size_t at = 0; line > 0 && at < value.start; at++) {
        line += file->bytes[at] == '\n';
    }
    cJSON_Delete(key);
    return line;
}

static int refuse_value(const config_file *file, cJSON **refusal) {
    char what[96];
    size_t line = line_of_model(file);
    snprintf(what, sizeof what, " names no model under " MODEL_MEMBER " in line %zu", line);
    return line != 0 && refuse_config(file->path, what, "write it as provider/model in an editor", refusal);
}

static int name_model(const config_file *file, char **name, cJSON **refusal) {
    int is_known = 1;
    const cJSON *value = cJSON_GetObjectItemCaseSensitive(file->settings, MODEL_MEMBER);
    if (value == NULL || cJSON_IsNull(value)) {
        return 1;
    }
    *name = model_named(value, &is_known);
    return is_known ? *name != NULL : refuse_value(file, refusal);
}

/** Reads the files of home and their models, for free_models whatever comes back; 0 as read_default_model. */
static int read_models(const char *home, named_models *read, cJSON **refusal) {
    memset(read, 0, sizeof *read);
    int is_read = read_config(home, &read->config, refusal);
    for (size_t index = 0; is_read && index < CONFIG_FILE_COUNT; index++) {
        is_read = name_model(&read->config.files[index], &read->names[index], refusal);
    }
    return is_read;
}

static void free_models(named_models *read) {
    free_config(&read->config);
    for (size_t index = 0; index < CONFIG_FILE_COUNT; index++) {
        spisor_memory_release(read->names[index]);
    }
}

/** The file whose model counts; where none names one, that which is to: the last there is, or the one OpenCode makes. */
static size_t counting_file(const named_models *read) {
    size_t last = CONFIG_FILE_COUNT;
    for (size_t index = CONFIG_FILE_COUNT; index-- > 0;) {
        if (read->names[index] != NULL) {
            return index;
        }
        last = last == CONFIG_FILE_COUNT && read->config.files[index].bytes != NULL ? index : last;
    }
    return last == CONFIG_FILE_COUNT ? CONFIG_FILE_COUNT - 1 : last;
}

int read_default_model(const char *home, default_model *model, cJSON **refusal) {
    named_models read;
    model->name = NULL;
    int is_read = read_models(home, &read, refusal);
    if (is_read) {
        size_t counting = counting_file(&read);
        model->name = read.names[counting];
        read.names[counting] = NULL;
    }
    free_models(&read);
    return is_read;
}

void free_default_model(default_model *model) {
    spisor_memory_release(model->name);
    model->name = NULL;
}

int read_default_agent(const char *home, char **agent, cJSON **refusal) {
    opencode_config config;
    const char *named = NULL;
    *agent = NULL;
    int is_read = read_config(home, &config, refusal);
    for (size_t index = 0; is_read && index < CONFIG_FILE_COUNT; index++) {
        const char *here = text_of(config.files[index].settings, AGENT_MEMBER);
        named = here == NULL ? named : here;
    }
    *agent = named == NULL ? NULL : spisor_memory_duplicate_text(named);
    is_read = is_read && (named == NULL || *agent != NULL);
    free_config(&config);
    return is_read;
}

static int is_same_name(const char *one, const char *other) {
    return one == NULL || other == NULL ? one == other : strcmp(one, other) == 0;
}

static int make_home(const char *home, cJSON **refusal) {
    spisor_status made = spisor_make_directories(home);
    return made == SPISOR_REFUSED ? refuse_config(home, " cannot be made", "see to it that you may write there", refusal)
                                  : made == SPISOR_OK;
}

static config_change set_model(const char *home, named_models *read, const char *wanted, cJSON **refusal) {
    cJSON *value = cJSON_CreateString(wanted);
    int is_set = value != NULL && make_home(home, refusal) &&
                 set_in_config(&read->config.files[counting_file(read)], MODEL_MEMBER, value, refusal);
    cJSON_Delete(value);
    return is_set ? write_config(&read->config, " cannot be written", refusal) : CONFIG_REFUSED;
}

static config_change remove_model(named_models *read, cJSON **refusal) {
    for (size_t index = 0; index < CONFIG_FILE_COUNT; index++) {
        if (!remove_from_config(&read->config.files[index], MODEL_MEMBER, refusal)) {
            return CONFIG_REFUSED;
        }
    }
    return write_config(&read->config, " cannot be written and still names a model, so nothing was changed", refusal);
}

config_change change_default_model(const char *home, const char *seen, const char *wanted, cJSON **refusal) {
    named_models read;
    config_change change = CONFIG_REFUSED;
    if (read_models(home, &read, refusal)) {
        change = !is_same_name(read.names[counting_file(&read)], seen) ? CONFIG_OVERTAKEN
                 : wanted == NULL                                      ? remove_model(&read, refusal)
                                                                       : set_model(home, &read, wanted, refusal);
    }
    free_models(&read);
    return change;
}
