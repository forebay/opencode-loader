#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "home_page.h"

#include <time.h>

#include "allocation.h"
#include "allocation_failure.h"
#include "config_files.h"
#include "page_book.h"
#include "program/page_table.h"
#include "sessions_page.h"
#include "said_errors.h"
#include "spisor/json_allocation.h"
#include "settled_question.h"

/**
 * @file
 * The pages `home` and `sessions` over a stand-in for OpenCode, whose answers have the form OpenCode 2.6.7 gave on Linux.
 */

#define SERVICE "service-status"
#define SESSIONS "session-list"
#define USAGE "stats"
#define SIGN_INS "auth-list"
#define AGENTS "debug-agents"
#define DELETION "session-delete-ses_2"
#define ADDRESS "http://127.0.0.1:50123"
#define SERVICE_CALL "service status\n"
#define SESSIONS_CALL "session list --format json\n"
#define DELETION_CALL "session delete ses_2\n"
#define STATS "{\"sessions\": 38, \"tokens\": {\"input\": 4000000, \"output\": 100000, \"reasoning\": 0, "                     \
              "\"cache\": {\"read\": 900000, \"write\": 100000}}, \"cost\": 6.204, \"models\": []}"
#define TOLD_AGENTS "[{\"id\": \"build\", \"name\": \"build\", \"hidden\": false, \"system\": \"long\"}, "                    \
                    "{\"id\": \"review\", \"name\": \"Review\", \"hidden\": false, \"model\": {\"providerID\": \"cloud\", "     \
                    "\"id\": \"big\"}}, {\"id\": \"title\", \"hidden\": true, \"model\": {\"providerID\": \"cloud\", "        \
                    "\"id\": \"small\"}}]"
#define TOLD_SIGN_INS "[{\"id\": \"cloud\", \"name\": \"Cloud\", \"connections\": [{\"type\": \"env\", \"name\": \"CLOUD_KEY\"}]}]"

typedef struct scene {
    home_page home;
    sessions_page sessions;
    spisor_program_page_table table;
    page_book book;
    cJSON *environment;
    start_wish wish;
    int times_left;
} scene;

static scene now;

static void leave_pages(void *context) {
    ((scene *)context)->times_left++;
}

/** Expects that OpenCode is to be started with words, texts as JSON, or with nothing yet for NULL. */
static void expect_wish(const char *words) {
    char *wished = cJSON_PrintUnformatted(now.wish.words);
    check_text(wished == NULL ? "(none)" : wished, words == NULL ? "(none)" : words, "what is started");
    CHECK(now.times_left == (words == NULL ? 0 : 1));
    cJSON_free(wished);
}

static void remove_told(const char *name) {
    static const char *const ENDINGS[] = {".out", ".err", ".code", ".hang", ".started", ".go"};
    char file[256];
    char path[1024];
    for (size_t index = 0; index < sizeof ENDINGS / sizeof *ENDINGS; index++) {
        snprintf(file, sizeof file, "%s%s", name, ENDINGS[index]);
        path_of(path, sizeof path, file);
        remove(path);
    }
}

/** Has OpenCode tell of count sessions, ses_1 being 18 minutes old and each further one an hour older. */
static void tell_sessions(int count) {
    static char told[32768];
    size_t length = (size_t)snprintf(told, sizeof told, "[");
    for (int index = 1; index <= count; index++) {
        double updated = ((double)time(NULL) - 18 * 60 - (index - 1) * 3600) * 1000;
        const char *title = index == 1 ? "\"Repair the pump test\"" : index == 2 ? "\"Prune the trees\"" : "null";
        length += (size_t)snprintf(told + length, sizeof told - length,
                                   "%s{\"id\": \"ses_%d\", \"title\": %s, \"updated\": %.0f, \"created\": 1, "
                                   "\"projectId\": \"p\", \"directory\": \"/orchard\"}",
                                   index == 1 ? "" : ", ", index, title, updated);
    }
    snprintf(told + length, sizeof told - length, "]");
    write_file(SESSIONS ".out", told);
}

static spisor_status take_key(void *context, const char *key, const char *label) {
    (void)context, (void)key, (void)label;
    return SPISOR_OK;
}

static void start_scene(const char *service) {
    static const char *const TOLD[] = {SERVICE, SESSIONS, USAGE, SIGN_INS, AGENTS, DELETION};
    char path[1024];
    begin(NULL, "{\"model\": \"cloud/big\"}");
    for (size_t index = 0; index < sizeof TOLD / sizeof *TOLD; index++) {
        remove_told(TOLD[index]);
    }
    path_of(path, sizeof path, "calls");
    remove(path);
    write_file(SERVICE ".out", service);
    write_file(USAGE ".out", STATS);
    write_file(SIGN_INS ".out", TOLD_SIGN_INS);
    write_file(AGENTS ".out", TOLD_AGENTS);
    tell_sessions(3);
    memset(&now, 0, sizeof now);
    now.environment = cJSON_CreateObject();
    cJSON_AddStringToObject(now.environment, "TOLD_APPLICATION_FOLDER", SCRATCH_PATH);
    now.wish = (start_wish){leave_pages, &now, NULL};
    home_page_start(&now.home, &now.wish, OPENCODE_PATH, now.environment, SCRATCH_PATH);
    sessions_page_start(&now.sessions, &now.wish, OPENCODE_PATH, now.environment);
    book_start(&now.book);
    now.book.writer.key = take_key;
    now.home.writer = now.sessions.writer = &now.book.writer;
    spisor_program_start_page_table(&now.table);
    CHECK(spisor_program_add_page_part(&now.table, (spisor_program_page_part){HOME_PAGE, &now.home.program}));
    CHECK(spisor_program_add_page_part(&now.table, (spisor_program_page_part){SESSIONS_PAGE, &now.sessions.program}));
    now.book.program = &now.table.program;
}

static void end_scene_with_patience(unsigned patience_milliseconds) {
    for (int index = 0; index < HOME_QUESTION_COUNT; index++) {
        settle_question(&now.home.questions[index]);
    }
    settle_question(&now.sessions.list);
    book_end(&now.book);
    home_page_end(&now.home);
    sessions_page_end(&now.sessions, patience_milliseconds);
    cJSON_Delete(now.environment);
    cJSON_Delete(now.wish.words);
}

static void end_scene(void) {
    end_scene_with_patience(0);
}

/** Waits for the file name, which a call that hangs writes once it is in `calls`. */
static void wait_for_file(const char *name) {
    char path[1024];
    path_of(path, sizeof path, name);
    for (int step = 0; step < BOOK_PATIENCE_STEPS && spisor_probe_file(path) == SPISOR_FILE_MISSING; step++) {
        runtime_pause_milliseconds(20);
    }
    CHECK(spisor_probe_file(path) != SPISOR_FILE_MISSING);
}

/** Follows the page until it says text, or for as long as book_wait waits for each of a few changes. */
static void wait_until_told(const char *text) {
    for (int change = 0; change < 8 && strstr(now.book.sheet, text) == NULL; change++) {
        book_wait(&now.book);
    }
    book_expect(&now.book, text);
}

static void home_tells_how_opencode_stands(void) {
    start_scene(ADDRESS "\n");
    book_open(&now.book, HOME_PAGE);
    wait_until_told("told Review | cloud/big\n");
    wait_until_told("row Sign-ins | 1 sign-in\n");
    wait_until_told("told Last 7 days | 38 sessions, 5.1 M tokens, $6.20 as OpenCode counts it\n");
    book_expect(&now.book, "told Background service | running at " ADDRESS ", shared by all windows\n");
    book_expect(&now.book, "row Start | cloud/big | A project's own settings may name another model.\n");
    book_expect(&now.book, "row Continue | \"Repair the pump test\", 18 minutes ago\n");
    book_expect_keys(&now.book, "start", "enter start");
    book_expect_keys(&now.book, "continue", "enter go on with it");
    book_expect(&now.book, "row Sessions | 3 for this folder\n");
    book_expect(&now.book, "heading Agents with a model of their own\n");
    book_expect_not(&now.book, "build");
    book_expect_not(&now.book, "cloud/small");
    end_scene();
}

static void continue_goes_on_with_the_session_it_tells(void) {
    start_scene(ADDRESS "\n");
    book_open(&now.book, HOME_PAGE);
    wait_until_told("row Continue");
    expect_wish(NULL);
    book_choose(&now.book, "continue");
    expect_wish("[\"--session\",\"ses_1\"]");
    end_scene();
}

/** OpenCode would read the id as an option. */
static void continue_leaves_an_id_like_an_option_to_opencode(void) {
    start_scene(ADDRESS "\n");
    write_file(SESSIONS ".out", "[{\"id\": \"--help\", \"title\": \"odd\", \"updated\": 1}]");
    book_open(&now.book, HOME_PAGE);
    wait_until_told("row Continue");
    book_choose(&now.book, "continue");
    expect_wish("[\"--continue\"]");
    end_scene();
}

static void nothing_starts_the_service_before_the_page_stands(void) {
    start_scene("stopped\n");
    write_file(SERVICE ".hang", "");
    write_file(SESSIONS ".hang", "");
    book_open(&now.book, HOME_PAGE);
    book_expect(&now.book, "told Background service | asking\n");
    write_file(SERVICE ".go", "");
    wait_until_told("told Background service | not running\n");
    wait_for_file(SESSIONS ".started");
    expect_file("calls", SERVICE_CALL SESSIONS_CALL, "one command alone starts the service");
    write_file(SERVICE ".out", ADDRESS "\n");
    write_file(SESSIONS ".go", "");
    wait_until_told("told Background service | running at " ADDRESS);
    end_scene();
}

/** Each command that is let go would run beside the next. */
static void a_page_opened_again_and_again_has_one_command_running(void) {
    start_scene(ADDRESS "\n");
    write_file(SESSIONS ".hang", "");
    for (int times = 0; times < 4; times++) {
        book_open(&now.book, SESSIONS_PAGE);
        wait_for_file(SESSIONS ".started");
        book_leave(&now.book);
    }
    expect_file("calls", SESSIONS_CALL, "one command for all of them");
    book_open(&now.book, SESSIONS_PAGE);
    tell_sessions(1);
    write_file(SESSIONS ".go", "");
    wait_until_told("row Repair the pump test");
    settle_question(&now.sessions.list);
    expect_file("calls", SESSIONS_CALL SESSIONS_CALL, "asked anew once that one answered");
    end_scene();
}

static void a_command_that_fails_is_told_beside_the_others(void) {
    start_scene(ADDRESS "\n");
    write_file(SESSIONS ".out", "");
    write_file(SESSIONS ".code", "1");
    write_file(SESSIONS ".err", "the port is taken\n");
    write_file(USAGE ".out", "{\"sessions\": 1, \"tokens\": {}}");
    book_open(&now.book, HOME_PAGE);
    wait_until_told("told Review | cloud/big\n");
    wait_until_told("told Last 7 days | OpenCode did not answer");
    book_expect(&now.book, "row Sessions | OpenCode did not answer");
    book_expect(&now.book, "opencode session list failed: the port is taken");
    book_expect(&now.book, "opencode stats answered in a form oc does not know");
    book_expect_not(&now.book, "row Continue");
    end_scene();
}

static void settings_that_cannot_be_read_are_told(void) {
    start_scene(ADDRESS "\n");
    write_file(SECOND, "{\"model\": ");
    book_open(&now.book, HOME_PAGE);
    book_expect(&now.book, "row Start | its settings could not be read | ");
    book_expect(&now.book, SECOND);
    end_scene();
}

static void what_is_no_address_is_not_told_as_one(void) {
    start_scene("Service is not running (code 3)\n");
    book_open(&now.book, HOME_PAGE);
    wait_until_told("told Background service | OpenCode did not answer\n");
    book_expect(&now.book, "text opencode service status answered in a form oc does not know.");
    end_scene();
}

static void an_agent_without_a_model_hides_no_other(void) {
    start_scene(ADDRESS "\n");
    write_file(AGENTS ".out", "[{\"id\": \"build\", \"model\": null}, {\"id\": \"review\", \"model\": {\"providerID\": \"cloud\", \"id\": \"big\"}}]");
    book_open(&now.book, HOME_PAGE);
    wait_until_told("told review | cloud/big\n");
    book_expect_not(&now.book, "told build");
    end_scene();
}

static void agents_that_cannot_be_told_are_said(void) {
    start_scene(ADDRESS "\n");
    write_file(AGENTS ".out", "[{\"id\": \"build\", \"model\": \"big\"}]");
    book_open(&now.book, HOME_PAGE);
    wait_until_told("heading Agents with a model of their own\ntext opencode debug agents answered in a form oc does not know.");
    end_scene();
}

/** Opens the sessions from home once all is told there. */
static void open_sessions_from_home(void) {
    book_open(&now.book, HOME_PAGE);
    wait_until_told("told Review | cloud/big\n");
    wait_until_told("row Sign-ins | 1 sign-in\n");
    wait_until_told("told Last 7 days | 38 sessions");
    book_choose(&now.book, SESSIONS_PAGE);
    wait_until_told("row Prune the trees");
}

static void home_is_told_anew_behind_a_page_it_opened(void) {
    start_scene(ADDRESS "\n");
    open_sessions_from_home();
    tell_sessions(1);
    write_file(SIGN_INS ".out", "[]");
    book_escape(&now.book);
    check_text(book_page(&now.book), HOME_PAGE, "back");
    wait_until_told("row Sessions | 1 for this folder\n");
    wait_until_told("row Sign-ins | 0 sign-ins\n");
    end_scene();
}

static void a_small_cost_is_not_told_as_none(void) {
    start_scene(ADDRESS "\n");
    write_file(USAGE ".out", "{\"sessions\": 1, \"tokens\": {\"input\": 999, \"output\": 1}, \"cost\": 0.002}");
    book_open(&now.book, HOME_PAGE);
    wait_until_told("1 session, 1.0 k tokens, under $0.01 as OpenCode counts it");
    end_scene();
}

static void without_opencode_home_still_leads_on(void) {
    start_scene(ADDRESS "\n");
    now.home.opencode.binary = NULL;
    book_open(&now.book, HOME_PAGE);
    book_expect(&now.book, "text OpenCode's command line was not found.");
    book_expect(&now.book, "row Providers");
    book_expect_not(&now.book, "asking");
    expect_file("calls", NULL, "nobody was asked");
    end_scene();
}

static void open_sessions(void) {
    book_open(&now.book, SESSIONS_PAGE);
    wait_until_told("row Repair the pump test | 18 minutes ago\n");
}

static void a_session_is_gone_on_with(void) {
    start_scene(ADDRESS "\n");
    open_sessions();
    book_expect_keys(&now.book, "ses_2", "enter go on with it, d delete");
    book_choose(&now.book, "ses_2");
    expect_wish("[\"--session\",\"ses_2\"]");
    expect_file("calls", SESSIONS_CALL, "nothing was asked for it");
    end_scene();
}

static void a_session_that_is_being_deleted_is_not_gone_on_with(void) {
    start_scene(ADDRESS "\n");
    open_sessions();
    write_file(DELETION ".hang", "");
    book_press(&now.book, "ses_2", "d");
    book_choose(&now.book, "delete");
    book_choose(&now.book, "ses_2");
    expect_wish(NULL);
    write_file(DELETION ".go", "");
    wait_until_told("status Deleted \"Prune the trees\".");
    end_scene();
}

static void sessions_that_read_the_same_are_told_apart_by_their_id(void) {
    start_scene(ADDRESS "\n");
    write_file(SESSIONS ".out", "[{\"id\": \"ses_abcdef123456\", \"title\": \"one\", \"updated\": 1}, "
                                "{\"id\": \"ses_b\", \"title\": \"one\", \"updated\": 2}, "
                                "{\"id\": \"ses_c\", \"title\": \"two\", \"updated\": 1}]");
    book_open(&now.book, SESSIONS_PAGE);
    wait_until_told("row one (its id ends in 123456) | ");
    book_expect(&now.book, "row one (its id ends in ses_b) | ");
    book_expect(&now.book, "row two | ");
    book_press(&now.book, "ses_b", "d");
    book_expect(&now.book, "text Delete \"one (its id ends in ses_b)\", last used ");
    end_scene();
}

static void a_session_is_deleted_once_the_user_said_so(void) {
    start_scene(ADDRESS "\n");
    open_sessions();
    book_expect(&now.book, "row Prune the trees | 1 hour ago\nrow Untitled session | 2 hours ago\n");
    book_press(&now.book, "ses_2", "d");
    check_text(book_page(&now.book), SESSIONS_PAGE "/delete", "the question");
    book_expect(&now.book, "text Delete \"Prune the trees\", last used 1 hour ago?\n");
    book_expect(&now.book, "text It may be open in another window, which OpenCode does not say.\n");
    book_expect(&now.book, "row Keep it\nrow Delete it\n");
    book_choose(&now.book, "keep");
    check_text(book_page(&now.book), SESSIONS_PAGE, "back");
    book_press(&now.book, "ses_2", "d");
    book_escape(&now.book);
    expect_file("calls", SESSIONS_CALL, "nothing was deleted");
    write_file(DELETION ".hang", "");
    book_press(&now.book, "ses_2", "d");
    book_choose(&now.book, "delete");
    book_expect(&now.book, "status Deleting \"Prune the trees\".");
    book_press(&now.book, "ses_1", "d");
    check_text(book_page(&now.book), SESSIONS_PAGE, "one at a time");
    tell_sessions(1);
    write_file(DELETION ".go", "");
    wait_until_told("status Deleted \"Prune the trees\".");
    book_wait(&now.book);
    book_expect_not(&now.book, "row Prune the trees");
    expect_file("calls", SESSIONS_CALL DELETION_CALL SESSIONS_CALL, "it was deleted once, then looked at");
    end_scene();
}

static void a_deletion_that_fails_is_told(void) {
    start_scene(ADDRESS "\n");
    open_sessions();
    write_file(DELETION ".code", "1");
    write_file(DELETION ".err", "Session not found\n");
    book_press(&now.book, "ses_2", "d");
    book_choose(&now.book, "delete");
    wait_until_told("status opencode session delete failed: Session not found.");
    CHECK(now.book.status_role == TERMINAL_ROLE_DANGER_TEXT);
    end_scene();
}

static int is_deleting(void *context) {
    return sessions_page_is_changing(context);
}

static void home_is_told_anew_once_a_deletion_ended_behind_it(void) {
    start_scene(ADDRESS "\n");
    now.home.is_changing = is_deleting;
    now.home.changing = &now.sessions;
    open_sessions_from_home();
    write_file(DELETION ".hang", "");
    book_press(&now.book, "ses_2", "d");
    book_choose(&now.book, "delete");
    wait_for_file(DELETION ".started");
    book_escape(&now.book);
    check_text(book_page(&now.book), HOME_PAGE, "back while it runs");
    wait_until_told("row Sessions | 3 for this folder\n");
    tell_sessions(2);
    write_file(DELETION ".go", "");
    wait_until_told("row Sessions | 2 for this folder\n");
    end_scene();
}

/** Ends the run while a deletion hangs, which goes on after go when that is set, and gives what is printed meanwhile. */
static void end_during_a_deletion(unsigned patience_milliseconds, int is_let_go, const char *expected) {
    static char said[1024];
    start_scene(ADDRESS "\n");
    open_sessions();
    write_file(DELETION ".hang", "");
    book_press(&now.book, "ses_2", "d");
    book_choose(&now.book, "delete");
    wait_for_file(DELETION ".started");
    if (is_let_go) {
        write_file(DELETION ".go", "");
    }
    begin_said_errors(SCRATCH_PATH "/said.txt");
    end_scene_with_patience(patience_milliseconds);
    end_said_errors(SCRATCH_PATH "/said.txt", said, sizeof said);
    if (strstr(said, expected) == NULL) {
        fprintf(stderr, "it was not said `%s`:\n%s", expected, said);
        check_failures++;
    }
    write_file(DELETION ".go", "");
}

static void a_run_that_ends_during_a_deletion_says_what_came_of_it(void) {
    end_during_a_deletion(1500, 0, "oc: Deleting \"Prune the trees\" is not done yet. oc waits for OpenCode.\n"
                                   "oc: It was not done in time, and OpenCode goes on with it by itself. Look at the list again to "
                                   "see how it is.\n");
    end_during_a_deletion(60000, 1, "oc: Deleted \"Prune the trees\".\n");
    end_during_a_deletion(0, 0, "oc: It was not done in time, and OpenCode goes on with it by itself.");
}

/** A list asked for while the deletion ran still has what was deleted. */
static void a_list_that_is_asked_for_during_a_deletion_does_not_stay(void) {
    start_scene(ADDRESS "\n");
    open_sessions();
    write_file(DELETION ".hang", "");
    book_press(&now.book, "ses_2", "d");
    book_choose(&now.book, "delete");
    wait_for_file(DELETION ".started");
    remove_told(SESSIONS);
    tell_sessions(3);
    write_file(SESSIONS ".hang", "");
    book_press(&now.book, "ses_1", "r");
    wait_for_file(SESSIONS ".started");
    write_file(DELETION ".go", "");
    wait_until_told("status Deleted \"Prune the trees\".");
    book_expect(&now.book, "row Prune the trees");
    write_file(SESSIONS ".go", "");
    for (int change = 0; change < 2; change++) {
        tell_sessions(1);
        book_wait(&now.book);
    }
    book_expect_not(&now.book, "row Prune the trees");
    expect_file("calls", SESSIONS_CALL DELETION_CALL SESSIONS_CALL SESSIONS_CALL, "it was looked at once more");
    end_scene();
}

static void a_time_that_is_none_is_told_as_unknown(void) {
    start_scene(ADDRESS "\n");
    write_file(SESSIONS ".out", "[{\"id\": \"a\", \"title\": \"late\", \"updated\": 1e300}, "
                                "{\"id\": \"b\", \"title\": \"early\", \"updated\": -9.2e18}, "
                                "{\"id\": \"c\", \"title\": \"first\", \"updated\": 1}]");
    book_open(&now.book, SESSIONS_PAGE);
    wait_until_told("row late | at an unknown time\nrow early | at an unknown time\nrow first | ");
    book_expect(&now.book, " days ago\n");
    end_scene();
}

static void a_session_that_is_told_twice_is_listed_once(void) {
    start_scene(ADDRESS "\n");
    write_file(SESSIONS ".out", "[{\"id\": \"a\", \"title\": \"one\", \"updated\": 1}, {\"id\": \"a\", \"title\": \"one\", \"updated\": 1}]");
    book_open(&now.book, SESSIONS_PAGE);
    wait_until_told("row one | ");
    CHECK(now.book.id_count == 1);
    end_scene();
}

/** OpenCode would read such an id as an option. */
static void an_id_that_looks_like_an_option_has_no_key(void) {
    start_scene(ADDRESS "\n");
    write_file(SESSIONS ".out", "[{\"id\": \"--help\", \"title\": \"odd\", \"updated\": 1}, {\"id\": \"\", \"title\": \"none\", \"updated\": 1}]");
    book_open(&now.book, SESSIONS_PAGE);
    wait_until_told("told odd | ");
    book_expect(&now.book, "told none | ");
    static const char *const KEYS[] = {"enter", "d"};
    for (size_t index = 0; index < sizeof KEYS / sizeof *KEYS; index++) {
        CHECK(now.book.program->chosen(now.book.program->context, SESSIONS_PAGE, "--help", KEYS[index]) == SPISOR_OK);
    }
    CHECK(now.book.asked_count == 0);
    expect_wish(NULL);
    end_scene();
}

static void more_sessions_than_opencode_lists_are_not_counted(void) {
    start_scene(ADDRESS "\n");
    tell_sessions(100);
    book_open(&now.book, HOME_PAGE);
    wait_until_told("row Sessions | at least 100 for this folder\n");
    end_scene();
}

static void no_session_is_told(void) {
    start_scene(ADDRESS "\n");
    tell_sessions(0);
    book_open(&now.book, SESSIONS_PAGE);
    wait_until_told("text OpenCode has no session for this folder.");
    end_scene();
}

/** Has page told with every allocation failing in turn: it says so and keeps nothing. */
static void memory_that_runs_out_is_told(const char *page, const char *last, allocation_failure_mode mode) {
    start_scene(ADDRESS "\n");
    book_open(&now.book, page);
    wait_until_told(last);
    while (book_take_change(&now.book)) {
    }
    spisor_status status = SPISOR_OUT_OF_MEMORY;
    for (uint64_t attempt = 1; status != SPISOR_OK && attempt < 3000; attempt++) {
        int64_t blocks = spisor_memory_live_blocks();
        now.book.sheet[0] = '\0';
        now.book.id_count = 0;
        now.book.keys[0] = '\0';
        fail_allocation(mode, attempt);
        status = now.table.program.tell(now.table.program.context, page);
        fail_allocation(mode, 0);
        CHECK(status == SPISOR_OUT_OF_MEMORY || (status == SPISOR_OK && strstr(now.book.sheet, last) != NULL));
        CHECK(spisor_memory_live_blocks() == blocks);
    }
    CHECK(status == SPISOR_OK);
    end_scene();
}

int main(void) {
    spisor_json_use_library_allocator();
    int64_t blocks = spisor_memory_live_blocks();
    home_tells_how_opencode_stands();
    continue_goes_on_with_the_session_it_tells();
    continue_leaves_an_id_like_an_option_to_opencode();
    a_session_is_gone_on_with();
    a_session_that_is_being_deleted_is_not_gone_on_with();
    sessions_that_read_the_same_are_told_apart_by_their_id();
    nothing_starts_the_service_before_the_page_stands();
    a_page_opened_again_and_again_has_one_command_running();
    a_command_that_fails_is_told_beside_the_others();
    settings_that_cannot_be_read_are_told();
    what_is_no_address_is_not_told_as_one();
    an_agent_without_a_model_hides_no_other();
    agents_that_cannot_be_told_are_said();
    home_is_told_anew_behind_a_page_it_opened();
    home_is_told_anew_once_a_deletion_ended_behind_it();
    a_run_that_ends_during_a_deletion_says_what_came_of_it();
    a_list_that_is_asked_for_during_a_deletion_does_not_stay();
    a_time_that_is_none_is_told_as_unknown();
    a_session_that_is_told_twice_is_listed_once();
    an_id_that_looks_like_an_option_has_no_key();
    a_small_cost_is_not_told_as_none();
    without_opencode_home_still_leads_on();
    a_session_is_deleted_once_the_user_said_so();
    a_deletion_that_fails_is_told();
    more_sessions_than_opencode_lists_are_not_counted();
    no_session_is_told();
    memory_that_runs_out_is_told(SESSIONS_PAGE, "row Untitled session", FAIL_ONE_ALLOCATION);
    memory_that_runs_out_is_told(SESSIONS_PAGE, "row Untitled session", FAIL_EVERY_LATER_ALLOCATION);
    CHECK(spisor_memory_live_blocks() == blocks);
    return check_summary("home_page_test");
}
