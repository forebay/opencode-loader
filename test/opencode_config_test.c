#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "opencode_config.h"

#include "allocation_failure.h"
#include "config_files.h"
#include "held_file.h"
#include "left_write.h"
#include "spisor/json_allocation.h"

/** @file The two files of OpenCode's settings, read, changed and written, or refused by cause and place. */

#define UNWRITTEN " cannot be written"

/** Reads what the files hold and has the file at index hold b/two under `model`. */
static void prepare(opencode_config *config, size_t index) {
    cJSON *refusal = NULL;
    cJSON *value = cJSON_CreateString("b/two");
    CHECK(read_config(SCRATCH_PATH, config, &refusal));
    CHECK(set_in_config(&config->files[index], "model", value, &refusal));
    CHECK(refusal == NULL);
    cJSON_Delete(value);
}

static config_change write_prepared(opencode_config *config, cJSON **refusal) {
    config_change change = write_config(config, UNWRITTEN, refusal);
    free_config(config);
    return change;
}

static void what_another_program_wrote_after_the_reading_stays(void) {
    static const char *const AFTER[] = {"{\"model\": \"a/two\"}", "{\"model\": \"a/one\"} ", ""};
    opencode_config config;
    cJSON *refusal = NULL;
    for (size_t index = 0; index < sizeof AFTER / sizeof *AFTER; index++) {
        begin("{\"model\": \"a/one\"}", NULL);
        prepare(&config, 0);
        write_file(FIRST, AFTER[index]);
        CHECK(write_prepared(&config, &refusal) == CONFIG_OVERTAKEN && refusal == NULL);
        expect_file(FIRST, AFTER[index], "as the other wrote it");
    }
}

static void a_file_that_came_or_went_after_the_reading_counts_as_changed(void) {
    opencode_config config;
    cJSON *refusal = NULL;
    begin(NULL, NULL);
    prepare(&config, 1);
    write_file(FIRST, "{}");
    CHECK(write_prepared(&config, &refusal) == CONFIG_OVERTAKEN);
    expect_file(SECOND, NULL, "none was made");
    begin(NULL, "{}");
    prepare(&config, 1);
    remove_file(SECOND);
    CHECK(write_prepared(&config, &refusal) == CONFIG_OVERTAKEN);
    expect_file(SECOND, NULL, "it is not made again");
}

static void a_file_that_cannot_be_seen_again_is_not_replaced(void) {
    opencode_config config;
    hidden_file hidden;
    char path[1024];
    cJSON *refusal = NULL;
    begin("{}", NULL);
    path_of(path, sizeof path, FIRST);
    prepare(&config, 0);
    int is_hidden = hide_file(&hidden, path);
    config_change change = write_prepared(&config, &refusal);
    show_file(&hidden);
    if (is_hidden) {
        CHECK(change == CONFIG_REFUSED);
        expect_refusal(refusal, FIRST " cannot be read");
        expect_file(FIRST, "{}", "as it was");
    }
}

static void either_both_files_are_written_or_none(void) {
    opencode_config config;
    held_file held;
    char path[1024];
    cJSON *refusal = NULL;
    begin(COMMENTED, COMMENTED);
    path_of(path, sizeof path, SECOND);
    CHECK(read_config(SCRATCH_PATH, &config, &refusal));
    CHECK(remove_from_config(&config.files[0], "model", &refusal) && remove_from_config(&config.files[1], "model", &refusal));
    if (hold_file(&held, path)) {
        CHECK(write_prepared(&config, &refusal) == CONFIG_REFUSED);
        let_go(&held);
        expect_refusal(refusal, UNWRITTEN);
        expect_file(FIRST, COMMENTED, "the first is as it was");
        expect_file(SECOND, COMMENTED, "the second is as it was");
    } else {
        let_go(&held);
        free_config(&config);
    }
}

#if defined(_WIN32)
/**
 * Takes `model` out of both files, the second held and one allocation failing, with how many there were in *allocations;
 * whether it was told as half done.
 */
static int is_told_as_half_done(uint64_t attempt, uint64_t *allocations) {
    opencode_config config;
    held_file held;
    char path[1024];
    cJSON *refusal = NULL;
    begin(COMMENTED, COMMENTED);
    path_of(path, sizeof path, SECOND);
    CHECK(read_config(SCRATCH_PATH, &config, &refusal));
    CHECK(remove_from_config(&config.files[0], "model", &refusal) && remove_from_config(&config.files[1], "model", &refusal));
    CHECK(hold_file(&held, path));
    fail_allocation(FAIL_ONE_ALLOCATION, attempt);
    CHECK(write_prepared(&config, &refusal) == CONFIG_REFUSED);
    *allocations = spisor_memory_attempts();
    fail_allocation(FAIL_ONE_ALLOCATION, 0);
    let_go(&held);
    const char *said = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "message"));
    int is_told = said != NULL && strstr(said, SECOND " cannot be written, and the file before it was already changed") != NULL;
    if (said != NULL) {
        expect_file(FIRST, is_told ? "{\n\t// what I start with\n\t// theirs\n\t\"mine\" : 1.0\n}\n" : COMMENTED, said);
    }
    cJSON_Delete(refusal);
    return is_told;
}

/**
 * Only here can the second file be held alone: elsewhere it is their folder that refuses, and with it the first.
 *
 * @implNote Looked for from the last allocation back, where the first file is put back, since each look waits for the held one.
 */
static void a_first_file_that_cannot_be_put_back_is_told(void) {
    uint64_t attempt = 0;
    uint64_t allocations = 0;
    CHECK(!is_told_as_half_done(UINT64_MAX, &attempt));
    while (attempt > 0 && !is_told_as_half_done(attempt, &allocations)) {
        attempt--;
    }
    CHECK(attempt > 0);
}
#endif

static void expect_unread(const char *text, const char *said) {
    opencode_config config;
    cJSON *refusal = NULL;
    begin(NULL, text);
    CHECK(!read_config(SCRATCH_PATH, &config, &refusal));
    expect_refusal(refusal, said);
    free_config(&config);
    expect_file(SECOND, text, "as it was");
}

static void what_cannot_be_read_is_told_by_cause_and_place(void) {
    expect_unread("", SECOND " cannot be read from line 1 on: it holds no settings in { }");
    expect_unread("// mine\n", "line 2 on: it holds no settings in { }");
    expect_unread("[]", "line 1 on: it holds no settings in { }");
    expect_unread("{\n  \"a\": 1,\n  \"b\": tru\n}\n", "line 3 on: it is no JSON");
    expect_unread("{\n  \"a\": 1\n  \"b\": 2\n}\n", "line 3 on: it is no JSON");
    expect_unread("{\n  \"a\": 1,\n  \"b\": [\n", "line 3 on: it is no JSON");
    expect_unread("{\n  \"a\": 1\n}\nmore\n", "line 3 on: it is no JSON");
    expect_unread("{\n  \"a\": 1,\n  /* mine\n}\n", "line 3 on: a comment is not closed");
    expect_unread("{\n  \"a\": 1,\n  // mine\r  \"b\": 2\n}\n", "line 3 on: a comment holds a carriage return alone");
}

static void what_opencode_takes_is_taken(void) {
    static const char *const TAKEN[] = {"\xEF\xBB\xBF{\r\n  \"t\": 1\r\n}\r\n", "{\"t\": 1, /* one */ } // two",
                                        "{\n  // nothing\n}\n"};
    opencode_config config;
    cJSON *refusal = NULL;
    for (size_t index = 0; index < sizeof TAKEN / sizeof *TAKEN; index++) {
        begin(TAKEN[index], NULL);
        CHECK(read_config(SCRATCH_PATH, &config, &refusal) && refusal == NULL);
        free_config(&config);
    }
}

static void what_an_ended_write_left_is_deleted(void) {
    opencode_config config;
    char ended[128];
    char running[128];
    cJSON *refusal = NULL;
    begin(NULL, "{}");
    leave_write(ended, sizeof ended, FIRST, ENDED_PROCESS);
    leave_write(running, sizeof running, FIRST, (unsigned long)current_process());
    CHECK(sweep_config(SCRATCH_PATH));
    expect_file(ended, NULL, "of a program that ended");
    expect_file(running, "{\"key\": \"", "of one that runs");
    remove_file(running);
    leave_write(ended, sizeof ended, SECOND, ENDED_PROCESS);
    prepare(&config, 1);
    expect_file(ended, "{\"key\": \"", "a reading deletes nothing");
    CHECK(write_prepared(&config, &refusal) == CONFIG_CHANGED);
    expect_file(ended, NULL, "before a write");
    expect_file(SECOND, "{\"model\":\"b/two\"}", "the new content");
}

int main(void) {
    spisor_json_use_library_allocator();
    what_another_program_wrote_after_the_reading_stays();
    a_file_that_came_or_went_after_the_reading_counts_as_changed();
    a_file_that_cannot_be_seen_again_is_not_replaced();
    either_both_files_are_written_or_none();
#if defined(_WIN32)
    a_first_file_that_cannot_be_put_back_is_told();
#endif
    what_cannot_be_read_is_told_by_cause_and_place();
    what_opencode_takes_is_taken();
    what_an_ended_write_left_is_deleted();
    return check_summary("opencode_config_test");
}
