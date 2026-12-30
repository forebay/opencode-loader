#include "opencode_config.h"

#include <stdio.h>
#include <string.h>

#include "abandoned_writes.h"
#include "cli/refusal.h"
#include "folder_path.h"
#include "json_edit.h"
#include "json_span.h"
#include "json_with_comments.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

#define MEND "mend it in an editor"
#define UNWRITTEN_BEHIND_ANOTHER " cannot be written, and the file before it was already changed"
#define SEE_TO_IT "close what holds it, or see to it that you may "

static const char *const CONFIG_FILES[CONFIG_FILE_COUNT] = {"opencode.json", "opencode.jsonc"};

int refuse_config(const char *path, const char *what, const char *fix, cJSON **refusal) {
    const char *message[2] = {path, what};
    *refusal = cli_refusal(message, 2, fix);
    return 0;
}

/** The bytes of the file at path, NULL where it is not there; 0 as read_config. */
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
    return refuse_config(path, " cannot be read", SEE_TO_IT "read it", refusal);
}

static size_t line_at(const char *text, size_t at) {
    size_t line = 1;
    for (size_t index = 0; index < at; index++) {
        line += text[index] == '\n';
    }
    return line;
}

/** Whether the bytes of span are JSON on their own; 0 as well when memory runs out. */
static int is_readable(const char *text, json_span span) {
    json_text_state state;
    cJSON *value = json_read_with_comments(text + span.start, span.end - span.start, &state);
    cJSON_Delete(value);
    return value != NULL;
}

static int begins_an_object(const config_file *file) {
    size_t start = json_span_skip_space(file->bytes, file->length, 0);
    return start < file->length && file->bytes[start] == '{';
}

/** The line of the first setting of file that cannot be read, or of where the text breaks off behind the last that can. */
static size_t line_of_fault(const config_file *file) {
    json_members walk;
    json_member member;
    size_t start = json_span_skip_space(file->bytes, file->length, 0);
    if (!begins_an_object(file)) {
        return line_at(file->bytes, start);
    }
    json_members_start(&walk, file->bytes, file->length, (json_span){start, file->length + 1});
    while (json_members_next(&walk, &member) > 0) {
        if (!is_readable(file->bytes, member.key) || !is_readable(file->bytes, member.value)) {
            return line_at(file->bytes, member.key.start);
        }
    }
    return line_at(file->bytes, json_span_skip_space(file->bytes, file->length, walk.cursor));
}

static int refuse_unread(const config_file *file, json_text_state state, cJSON **refusal) {
    char what[160];
    const char *cause = state == JSON_TEXT_COMMENT_IS_OPEN      ? "a comment is not closed"
                        : state == JSON_TEXT_COMMENT_IS_UNCLEAR ? "a comment holds a carriage return alone"
                        : begins_an_object(file)                ? "it is no JSON"
                                                                : "it holds no settings in { }";
    snprintf(what, sizeof what, " cannot be read from line %zu on: %s", line_of_fault(file), cause);
    return state != JSON_TEXT_OUT_OF_MEMORY && refuse_config(file->path, what, MEND, refusal);
}

static int read_file(config_file *file, cJSON **refusal) {
    json_text_state state;
    if (!read_bytes(file->path, &file->bytes, &file->length, refusal)) {
        return 0;
    }
    if (file->bytes == NULL) {
        return 1;
    }
    file->settings = json_read_with_comments(file->bytes, file->length, &state);
    return cJSON_IsObject(file->settings) || refuse_unread(file, state, refusal);
}

int sweep_config(const char *home) {
    int is_swept = 1;
    for (size_t index = 0; is_swept && index < CONFIG_FILE_COUNT; index++) {
        char *path = path_in(home, CONFIG_FILES[index]);
        is_swept = path != NULL && runtime_remove_abandoned_writes(path);
        spisor_memory_release(path);
    }
    return is_swept;
}

int read_config(const char *home, opencode_config *config, cJSON **refusal) {
    int is_read = 1;
    memset(config, 0, sizeof *config);
    *refusal = NULL;
    for (size_t index = 0; is_read && index < CONFIG_FILE_COUNT; index++) {
        config_file *file = &config->files[index];
        file->path = path_in(home, CONFIG_FILES[index]);
        is_read = file->path != NULL && read_file(file, refusal);
    }
    return is_read;
}

void free_config(opencode_config *config) {
    for (size_t index = 0; index < CONFIG_FILE_COUNT; index++) {
        config_file *file = &config->files[index];
        spisor_memory_release(file->path);
        spisor_memory_release(file->bytes);
        spisor_memory_release(file->edited);
        cJSON_Delete(file->settings);
    }
}

/** Takes what an edit made of file; 0 as read_config. */
static int take_edited(config_file *file, json_edit_outcome outcome, json_edit_text edited, cJSON **refusal) {
    if (outcome == JSON_EDIT_DONE) {
        spisor_memory_release(file->edited);
        file->edited = edited.bytes;
        file->edited_length = edited.length;
        return 1;
    }
    return outcome == JSON_EDIT_MALFORMED &&
           refuse_config(file->path, " is written in a way this loader cannot change", "change it in an editor", refusal);
}

int set_in_config(config_file *file, const char *member, const cJSON *value, cJSON **refusal) {
    json_edit_text edited = {NULL, 0, {0, 0, 0}};
    cJSON *key = cJSON_CreateStringArray(&member, 1);
    json_edit_outcome outcome = JSON_EDIT_OUT_OF_MEMORY;
    if (key != NULL && file->bytes != NULL) {
        outcome = json_edit_set(file->bytes, file->length, key, value, &edited);
    } else if (key != NULL && json_edit_new_document(key, value, &edited)) {
        outcome = JSON_EDIT_DONE;
    }
    cJSON_Delete(key);
    return take_edited(file, outcome, edited, refusal);
}

int remove_from_config(config_file *file, const char *member, cJSON **refusal) {
    cJSON *key = cJSON_CreateStringArray(&member, 1);
    int is_done = key != NULL;
    int is_left = file->bytes != NULL;
    while (is_done && is_left) {
        const char *text = file->edited == NULL ? file->bytes : file->edited;
        size_t length = file->edited == NULL ? file->length : file->edited_length;
        json_edit_text edited = {NULL, 0, {0, 0, 0}};
        json_edit_outcome outcome = json_edit_remove(text, length, key, 0, &edited);
        is_left = edited.length != length;
        if (outcome == JSON_EDIT_DONE && !is_left) {
            spisor_memory_release(edited.bytes);
        } else {
            is_done = take_edited(file, outcome, edited, refusal);
        }
    }
    cJSON_Delete(key);
    return is_done;
}

/** Whether the file still holds what was read of it: CHANGED when it does. */
static config_change look_again(const config_file *file, cJSON **refusal) {
    size_t length = 0;
    char *bytes = NULL;
    if (!read_bytes(file->path, &bytes, &length, refusal)) {
        return CONFIG_REFUSED;
    }
    int is_same = bytes == NULL || file->bytes == NULL ? bytes == file->bytes
                                                       : length == file->length && memcmp(bytes, file->bytes, length) == 0;
    spisor_memory_release(bytes);
    return is_same ? CONFIG_CHANGED : CONFIG_OVERTAKEN;
}

static spisor_status replace(const config_file *file, const char *bytes, size_t length) {
    if (bytes == NULL) {
        return SPISOR_OK;
    }
    return runtime_remove_abandoned_writes(file->path) ? spisor_replace_file(file->path, (const uint8_t *)bytes, length)
                                                       : SPISOR_OUT_OF_MEMORY;
}

/** Has the first count files hold what they held; whether each does. */
static int put_back(const opencode_config *config, size_t count) {
    int is_back = 1;
    for (size_t index = 0; index < count; index++) {
        const config_file *file = &config->files[index];
        int is_written = file->edited != NULL;
        is_back = (!is_written || replace(file, file->bytes, file->length) == SPISOR_OK) && is_back;
    }
    return is_back;
}

config_change write_config(const opencode_config *config, const char *unwritten, cJSON **refusal) {
    for (size_t index = 0; index < CONFIG_FILE_COUNT; index++) {
        config_change change = look_again(&config->files[index], refusal);
        if (change != CONFIG_CHANGED) {
            return change;
        }
    }
    for (size_t index = 0; index < CONFIG_FILE_COUNT; index++) {
        const config_file *file = &config->files[index];
        spisor_status written = replace(file, file->edited, file->edited_length);
        if (written != SPISOR_OK) {
            const char *what = put_back(config, index) ? unwritten : UNWRITTEN_BEHIND_ANOTHER;
            if (written == SPISOR_REFUSED) {
                refuse_config(file->path, what, SEE_TO_IT "write it", refusal);
            }
            return CONFIG_REFUSED;
        }
    }
    return CONFIG_CHANGED;
}
