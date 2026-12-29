#ifndef CONFIG_FILES_H
#define CONFIG_FILES_H

/** @file OpenCode's folder of a test, SCRATCH_PATH, with the two files the user writes too, compared byte for byte. */

#include <stdio.h>
#include <string.h>

#include "check.h"
#include "cJSON.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

#if defined(_WIN32)
#include <direct.h>
#define remove_empty_folder _rmdir
#else
#include <unistd.h>
#define remove_empty_folder rmdir
#endif

#define FIRST "opencode.json"
#define SECOND "opencode.jsonc"
#define COMMENTED                                                                                                      \
    "{\n\t// what I start with\n\t\"model\": \"openrouter/stone\",\n\t// theirs\n\t\"mine\" : 1.0\n}\n"

static inline void path_of(char *path, size_t size, const char *name) {
    CHECK((size_t)snprintf(path, size, "%s/%s", SCRATCH_PATH, name) < size);
}

static inline void write_file(const char *name, const char *text) {
    char path[1024];
    path_of(path, sizeof path, name);
    CHECK(spisor_replace_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

static inline void expect_file(const char *name, const char *expected, const char *label) {
    char path[1024];
    size_t length = 0;
    spisor_read_outcome outcome;
    path_of(path, sizeof path, name);
    char *text = (char *)spisor_read_file_reporting(path, &length, &outcome);
    if (expected == NULL) {
        CHECK(text == NULL);
    } else {
        check_text(text, expected, label);
    }
    spisor_memory_release(text);
}

static inline void remove_file(const char *name) {
    char path[1024];
    path_of(path, sizeof path, name);
    (void)remove(path);
}

static inline void remove_folder(const char *name) {
    char path[1024];
    path_of(path, sizeof path, name);
    (void)remove_empty_folder(path);
}

/** Begins with a folder that holds the two files, each NULL for none. */
static inline void begin(const char *first, const char *second) {
    CHECK(spisor_make_directories(SCRATCH_PATH) == SPISOR_OK);
    remove_file(FIRST);
    remove_file(SECOND);
    if (first != NULL) {
        write_file(FIRST, first);
    }
    if (second != NULL) {
        write_file(SECOND, second);
    }
}

/** Expects that refusal says said, and frees it. */
static inline void expect_refusal(cJSON *refusal, const char *said) {
    const char *message = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "message"));
    if (message == NULL || strstr(message, said) == NULL) {
        fprintf(stderr, "it said \"%s\", expected \"%s\"\n", message == NULL ? "nothing" : message, said);
        check_failures++;
    }
    cJSON_Delete(refusal);
}

#endif
