#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "default_model.h"

#include "allocation_failure.h"
#include "config_files.h"
#include "held_file.h"
#include "spisor/json_allocation.h"

/** @file The model OpenCode starts with, read and changed in files the user writes too. */

static void expect_model(const char *expected, const char *label) {
    default_model model;
    cJSON *refusal = NULL;
    CHECK(read_default_model(SCRATCH_PATH, &model, &refusal) && refusal == NULL);
    if (expected == NULL) {
        CHECK(model.name == NULL);
    } else {
        check_text(model.name, expected, label);
    }
    free_default_model(&model);
}

static void expect_change(const char *seen, const char *wanted, config_change expected, const char *label) {
    cJSON *refusal = NULL;
    config_change change = change_default_model(SCRATCH_PATH, seen, wanted, &refusal);
    if (change != expected || refusal != NULL) {
        fprintf(stderr, "%s: it answered %d, expected %d\n", label, (int)change, (int)expected);
        check_failures++;
    }
    cJSON_Delete(refusal);
}

static void expect_unreadable(const char *said) {
    default_model model;
    cJSON *refusal = NULL;
    CHECK(!read_default_model(SCRATCH_PATH, &model, &refusal));
    expect_refusal(refusal, said);
    free_default_model(&model);
    refusal = NULL;
    CHECK(change_default_model(SCRATCH_PATH, NULL, "forebay/one", &refusal) == CONFIG_REFUSED);
    expect_refusal(refusal, said);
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
    expect_change("openrouter/stone", "forebay/plum:one", CONFIG_CHANGED, "another model");
    expect_file(SECOND, "{\n\t// what I start with\n\t\"model\": \"forebay/plum:one\",\n\t// theirs\n\t\"mine\" : 1.0\n}\n",
                "the comments stay");
    expect_change("forebay/plum:one", NULL, CONFIG_CHANGED, "none");
    expect_file(SECOND, "{\n\t// what I start with\n\t// theirs\n\t\"mine\" : 1.0\n}\n", "taken out");
}

static void what_opencode_takes_beside_json_stays(void) {
    begin(NULL, "\xEF\xBB\xBF{\r\n  \"model\": \"a/one\", // mine\r\n  /* theirs */ \"t\": [1,],\r\n}\r\n");
    expect_change("a/one", "b/two", CONFIG_CHANGED, "with comments behind and commas");
    expect_file(SECOND, "\xEF\xBB\xBF{\r\n  \"model\": \"b/two\", // mine\r\n  /* theirs */ \"t\": [1,],\r\n}\r\n",
                "every other byte");
}

static void none_is_left_when_opencode_is_to_decide(void) {
    begin("{\n  // one\n  \"model\": \"a/one\",\n  \"t\": 1\n}\n",
          "{\n  \"model\": \"b/two\",\n  \"t\": 2,\n  \"model\": {\"providerID\": \"c\", \"model\": \"three\"}\n}\n");
    expect_change("c/three", NULL, CONFIG_CHANGED, "three of them");
    expect_file(FIRST, "{\n  // one\n  \"t\": 1\n}\n", "the first file");
    expect_file(SECOND, "{\n  \"t\": 2\n}\n", "the second file");
    expect_model(NULL, "none is left");
}

static void a_comment_inside_the_member_goes_with_it(void) {
    begin(NULL, "{\n  // above\n  \"model\": /* the good one */ \"a/one\",\n  \"t\": 1\n}\n");
    expect_change("a/one", NULL, CONFIG_CHANGED, "a comment before the value");
    expect_file(SECOND, "{\n  // above\n  \"t\": 1\n}\n", "only the one above stays");
}

static void null_names_no_model(void) {
    begin("{\"model\": null}", NULL);
    expect_model(NULL, "null");
    expect_change(NULL, "b/two", CONFIG_CHANGED, "over null");
    expect_file(FIRST, "{\"model\": \"b/two\"}", "in its place");
}

static void it_is_written_where_it_stands(void) {
    begin("{\"model\": \"a/one\"}", "{\"theme\": \"x\"}");
    expect_change("a/one", "b/two", CONFIG_CHANGED, "in the first");
    expect_file(FIRST, "{\"model\": \"b/two\"}", "changed in place");
    expect_file(SECOND, "{\"theme\": \"x\"}", "the other stays");
}

static void a_new_one_goes_where_opencode_would_put_it(void) {
    begin("{\"theme\": \"x\"}", NULL);
    expect_change(NULL, "b/two", CONFIG_CHANGED, "into the file there is");
    expect_model("b/two", "in the first");
    expect_file(SECOND, NULL, "no second file");
    begin("{\"theme\": 1}", "{\"theme\": 2}");
    expect_change(NULL, "b/two", CONFIG_CHANGED, "with both there");
    expect_file(FIRST, "{\"theme\": 1}", "the first stays");
    expect_file(SECOND, "{\"theme\": 2,\"model\": \"b/two\"}", "into the one that counts");
    begin(NULL, NULL);
    expect_change(NULL, "b/two", CONFIG_CHANGED, "into a new file");
    expect_file(SECOND, "{\n  \"model\": \"b/two\"\n}\n", "the new file");
    expect_file(FIRST, NULL, "no first file");
}

static void a_folder_that_is_not_there_is_made(void) {
    static const char *const FOLDER = SCRATCH_PATH "/new";
    cJSON *refusal = NULL;
    begin(NULL, NULL);
    remove_file("new/" FIRST);
    remove_file("new/" SECOND);
    remove_file("new");
    remove_folder("new");
    CHECK(change_default_model(FOLDER, NULL, "b/two", &refusal) == CONFIG_CHANGED && refusal == NULL);
    expect_file("new/" SECOND, "{\n  \"model\": \"b/two\"\n}\n", "in the new folder");
    remove_file("new/" SECOND);
    remove_folder("new");
    write_file("new", "a file");
    CHECK(change_default_model(FOLDER, NULL, "b/two", &refusal) == CONFIG_REFUSED);
    expect_refusal(refusal, "new cannot be made");
    remove_file("new");
}

static void a_file_that_cannot_be_seen_is_not_taken_for_none(void) {
    hidden_file hidden;
    char path[1024];
    begin(COMMENTED, NULL);
    path_of(path, sizeof path, FIRST);
    if (hide_file(&hidden, path)) {
        expect_unreadable(FIRST " cannot be read");
    }
    show_file(&hidden);
    expect_file(FIRST, COMMENTED, "as it was");
    expect_file(SECOND, NULL, "no second file");
}

static void expect_unwritten(const char *wanted, const char *said) {
    held_file held;
    char path[1024];
    cJSON *refusal = NULL;
    begin(COMMENTED, COMMENTED);
    path_of(path, sizeof path, SECOND);
    int is_held = hold_file(&held, path);
    config_change change = is_held ? change_default_model(SCRATCH_PATH, "openrouter/stone", wanted, &refusal) : CONFIG_REFUSED;
    let_go(&held);
    CHECK(change == CONFIG_REFUSED);
    if (is_held) {
        expect_refusal(refusal, said);
    }
    expect_file(FIRST, COMMENTED, "the first is as it was");
    expect_file(SECOND, COMMENTED, "the second is as it was");
}

static void a_file_that_cannot_be_written_is_named(void) {
    expect_unwritten("b/two", SECOND " cannot be written");
    expect_unwritten(NULL, " cannot be written and still names a model, so nothing was changed");
}

static void what_changed_since_it_was_shown_is_not_overwritten(void) {
    begin(NULL, COMMENTED);
    expect_change("a/one", "b/two", CONFIG_OVERTAKEN, "another one was shown");
    expect_change(NULL, "b/two", CONFIG_OVERTAKEN, "none was shown");
    expect_file(SECOND, COMMENTED, "as it was");
}

static void a_file_that_cannot_be_read_is_named_and_left(void) {
    begin(NULL, "{\"model\": ");
    expect_unreadable("opencode.jsonc cannot be read from line 1 on: it is no JSON");
    expect_file(SECOND, "{\"model\": ", "as it was");
    begin("[]", NULL);
    expect_unreadable("opencode.json cannot be read from line 1 on: it holds no settings in { }");
    begin("{\n  \"model\": 7}", NULL);
    expect_unreadable("opencode.json names no model under model in line 2");
    begin("{\"model\": {\"model\": \"one\"}}", NULL);
    expect_unreadable("opencode.json names no model under model in line 1");
}

static void memory_that_runs_out_changes_nothing_or_all(allocation_failure_mode mode) {
    config_change change = CONFIG_REFUSED;
    for (uint64_t attempt = 1; change == CONFIG_REFUSED && attempt < 2000; attempt++) {
        cJSON *refusal = NULL;
        begin(NULL, COMMENTED);
        fail_allocation(mode, attempt);
        change = change_default_model(SCRATCH_PATH, "openrouter/stone", "b/two", &refusal);
        fail_allocation(mode, 0);
        CHECK(change != CONFIG_REFUSED || refusal == NULL);
        cJSON_Delete(refusal);
        expect_model(change == CONFIG_CHANGED ? "b/two" : "openrouter/stone", "memory ran out");
    }
    CHECK(change == CONFIG_CHANGED);
}

static void memory_that_runs_out_leaves_no_model_untold(allocation_failure_mode mode) {
    static const char *const TWICE = "{\"mod\\u0065l\": \"a/one\", \"model\": \"b/two\"}";
    config_change change = CONFIG_REFUSED;
    for (uint64_t attempt = 1; change == CONFIG_REFUSED && attempt < 2000; attempt++) {
        cJSON *refusal = NULL;
        begin(TWICE, TWICE);
        fail_allocation(mode, attempt);
        change = change_default_model(SCRATCH_PATH, "b/two", NULL, &refusal);
        fail_allocation(mode, 0);
        cJSON_Delete(refusal);
        expect_file(SECOND, change == CONFIG_CHANGED ? "{}" : TWICE, "the one that counts, memory ran out");
    }
    expect_file(FIRST, "{}", "the first");
    CHECK(change == CONFIG_CHANGED);
}

int main(void) {
    spisor_json_use_library_allocator();
    the_second_file_counts_over_the_first();
    a_model_may_be_written_as_an_object();
    a_change_leaves_every_other_byte();
    it_is_written_where_it_stands();
    a_new_one_goes_where_opencode_would_put_it();
    what_opencode_takes_beside_json_stays();
    none_is_left_when_opencode_is_to_decide();
    a_comment_inside_the_member_goes_with_it();
    null_names_no_model();
    a_folder_that_is_not_there_is_made();
    a_file_that_cannot_be_seen_is_not_taken_for_none();
    a_file_that_cannot_be_written_is_named();
    what_changed_since_it_was_shown_is_not_overwritten();
    a_file_that_cannot_be_read_is_named_and_left();
    in_every_failure_mode(memory_that_runs_out_changes_nothing_or_all);
    in_every_failure_mode(memory_that_runs_out_leaves_no_model_untold);
    return check_summary("default_model_test");
}
