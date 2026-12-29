#include "default_model.h"

#include <stdio.h>
#include <string.h>

#include "allocation_failure.h"
#include "check.h"
#include "spisor/allocation.h"
#include "spisor/file.h"
#include "spisor/json_allocation.h"

/** @file The model OpenCode starts with, read and changed in files the user writes too. */

#define FIRST "opencode.json"
#define SECOND "opencode.jsonc"
#define COMMENTED                                                                                                      \
    "{\n\t// what I start with\n\t\"model\": \"openrouter/stone\",\n\t// theirs\n\t\"mine\" : 1.0\n}\n"

static const char *home;

static void path_of(char *path, size_t size, const char *name) {
    snprintf(path, size, "%s/%s", home, name);
}

static void write_file(const char *name, const char *text) {
    char path[1024];
    path_of(path, sizeof path, name);
    CHECK(spisor_replace_file(path, (const uint8_t *)text, strlen(text)) == SPISOR_OK);
}

static void expect_file(const char *name, const char *expected, const char *label) {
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

/** Begins with a folder that holds the two files, each NULL for none. */
static void begin(const char *first, const char *second) {
    char path[1024];
    home = SCRATCH_PATH;
    CHECK(spisor_make_directories(home) == SPISOR_OK);
    path_of(path, sizeof path, FIRST);
    (void)remove(path);
    path_of(path, sizeof path, SECOND);
    (void)remove(path);
    if (first != NULL) {
        write_file(FIRST, first);
    }
    if (second != NULL) {
        write_file(SECOND, second);
    }
}

static void expect_model(const char *expected, const char *label) {
    default_model model;
    cJSON *refusal = NULL;
    CHECK(read_default_model(home, &model, &refusal) && refusal == NULL);
    if (expected == NULL) {
        CHECK(model.name == NULL);
    } else {
        check_text(model.name, expected, label);
    }
    free_default_model(&model);
}

static void expect_change(const char *seen, const char *wanted, default_model_change expected, const char *label) {
    cJSON *refusal = NULL;
    default_model_change change = change_default_model(home, seen, wanted, &refusal);
    if (change != expected || refusal != NULL) {
        fprintf(stderr, "%s: it answered %d, expected %d\n", label, (int)change, (int)expected);
        check_failures++;
    }
    cJSON_Delete(refusal);
}

static void expect_refusal(const cJSON *refusal, const char *said) {
    const char *message = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "message"));
    if (message == NULL || strstr(message, said) == NULL) {
        fprintf(stderr, "it said \"%s\", expected \"%s\"\n", message == NULL ? "nothing" : message, said);
        check_failures++;
    }
}

static void expect_unreadable(const char *said) {
    default_model model;
    cJSON *refusal = NULL;
    CHECK(!read_default_model(home, &model, &refusal));
    expect_refusal(refusal, said);
    cJSON_Delete(refusal);
    free_default_model(&model);
    refusal = NULL;
    CHECK(change_default_model(home, NULL, "forebay/one", &refusal) == DEFAULT_MODEL_REFUSED);
    expect_refusal(refusal, said);
    cJSON_Delete(refusal);
}

static void the_second_file_counts_over_the_first(void) {
    begin(NULL, NULL);
    expect_model(NULL, "no file");
    begin("{\"theme\": \"x\"}", NULL);
    expect_model(NULL, "none in it");
    begin("{\"model\": \"a/one\"}", "{\"theme\": \"x\"}");
    expect_model("a/one", "the first alone");
    begin("{\"model\": \"a/one\"}", "{\"model\": \"b/two\"}");
    expect_model("b/two", "both");
}

static void a_model_may_be_written_as_an_object(void) {
    begin("{\"model\": {\"providerID\": \"a\", \"model\": \"one/large\"}}", NULL);
    expect_model("a/one/large", "without a variant");
    begin("{\"model\": {\"providerID\": \"a\", \"model\": \"one\", \"variant\": \"high\"}}", NULL);
    expect_model("a/one#high", "with one");
}

static void a_change_leaves_every_other_byte(void) {
    begin(NULL, COMMENTED);
    expect_change("openrouter/stone", "forebay/plum:one", DEFAULT_MODEL_CHANGED, "another model");
    expect_file(SECOND, "{\n\t// what I start with\n\t\"model\": \"forebay/plum:one\",\n\t// theirs\n\t\"mine\" : 1.0\n}\n",
                "the comments stay");
    expect_change("forebay/plum:one", NULL, DEFAULT_MODEL_CHANGED, "none");
    expect_model(NULL, "taken out");
}

static void it_is_written_where_it_stands(void) {
    begin("{\"model\": \"a/one\"}", "{\"theme\": \"x\"}");
    expect_change("a/one", "b/two", DEFAULT_MODEL_CHANGED, "in the first");
    expect_file(FIRST, "{\"model\": \"b/two\"}", "changed in place");
    expect_file(SECOND, "{\"theme\": \"x\"}", "the other stays");
}

static void a_new_one_goes_where_opencode_would_put_it(void) {
    begin("{\"theme\": \"x\"}", NULL);
    expect_change(NULL, "b/two", DEFAULT_MODEL_CHANGED, "into the file there is");
    expect_model("b/two", "in the first");
    expect_file(SECOND, NULL, "no second file");
    begin(NULL, NULL);
    expect_change(NULL, "b/two", DEFAULT_MODEL_CHANGED, "into a new file");
    expect_file(SECOND, "{\n  \"model\": \"b/two\"\n}\n", "the new file");
    expect_file(FIRST, NULL, "no first file");
}

static void what_changed_since_it_was_shown_is_not_overwritten(void) {
    begin(NULL, COMMENTED);
    expect_change("a/one", "b/two", DEFAULT_MODEL_OVERTAKEN, "another one was shown");
    expect_change(NULL, "b/two", DEFAULT_MODEL_OVERTAKEN, "none was shown");
    expect_file(SECOND, COMMENTED, "as it was");
}

static void a_file_that_cannot_be_read_is_named_and_left(void) {
    begin(NULL, "{\"model\": ");
    expect_unreadable("opencode.jsonc holds no settings that can be read");
    expect_file(SECOND, "{\"model\": ", "as it was");
    begin("[]", NULL);
    expect_unreadable("opencode.json holds no settings that can be read");
    begin("{\"model\": 7}", NULL);
    expect_unreadable("opencode.json holds something else than a model under model");
    begin("{\"model\": {\"model\": \"one\"}}", NULL);
    expect_unreadable("opencode.json holds something else than a model under model");
}

static void memory_that_runs_out_changes_nothing_or_all(allocation_failure_mode mode) {
    default_model_change change = DEFAULT_MODEL_REFUSED;
    for (uint64_t attempt = 1; change == DEFAULT_MODEL_REFUSED && attempt < 2000; attempt++) {
        cJSON *refusal = NULL;
        begin(NULL, COMMENTED);
        fail_allocation(mode, attempt);
        change = change_default_model(home, "openrouter/stone", "b/two", &refusal);
        fail_allocation(mode, 0);
        CHECK(change != DEFAULT_MODEL_REFUSED || refusal == NULL);
        cJSON_Delete(refusal);
        expect_model(change == DEFAULT_MODEL_CHANGED ? "b/two" : "openrouter/stone", "memory ran out");
    }
    CHECK(change == DEFAULT_MODEL_CHANGED);
}

int main(void) {
    spisor_json_use_library_allocator();
    the_second_file_counts_over_the_first();
    a_model_may_be_written_as_an_object();
    a_change_leaves_every_other_byte();
    it_is_written_where_it_stands();
    a_new_one_goes_where_opencode_would_put_it();
    what_changed_since_it_was_shown_is_not_overwritten();
    a_file_that_cannot_be_read_is_named_and_left();
    in_every_failure_mode(memory_that_runs_out_changes_nothing_or_all);
    return check_summary("default_model_test");
}
