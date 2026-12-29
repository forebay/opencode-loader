#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "sign_ins_page.h"

#include "config_files.h"
#include "allocation.h"
#include "allocation_failure.h"
#include "page_book.h"
#include "spisor/json_allocation.h"
#include "settled_question.h"

/** @file The page `sign-ins` over a stand-in for OpenCode, whose answers have the form OpenCode 2.6.7 gave on Linux. */

#define LIST "auth-list"
#define SWITCH "auth-switch-openrouter-cred_02"
#define LOGOUT "auth-logout-openrouter-cred_02"
#define ANSWERS LIST ".out"
#define LOGIN "auth-login"
#define WAY_IN "sign-in"
#define SAVED(id, label, method) "{\"type\": \"credential\", \"id\": \"" id "\", \"label\": \"" label "\", \"method\": \"" method "\"}"
#define SERVICE(id, name, connections) "{\"id\": \"" id "\", \"name\": \"" name "\", \"connections\": [" connections "]}"
#define WORK SAVED("cred_01", "work", "key")
#define PERSONAL SAVED("cred_02", "personal", "key")
#define TWO_ACCOUNTS "[" SERVICE("anthropic", "Anthropic", SAVED("cred_09", "sub", "oauth")) ", "                          \
                     SERVICE("openrouter", "OpenRouter", WORK ", " PERSONAL ", {\"type\": \"env\", \"name\": \"OPENROUTER_API_KEY\"}") "]"
#define SWITCHED "[" SERVICE("openrouter", "OpenRouter", PERSONAL ", " WORK) "]"
#define ONE_LEFT "[" SERVICE("openrouter", "OpenRouter", WORK) "]"
#define SECOND_ROW "openrouter cred_02"
#define SIGN_OUT_KEY "o"

typedef struct scene {
    sign_ins_page page;
    page_book book;
    cJSON *environment;
    int hand_overs;
    int awaited_keys;
    spisor_status hand_over_status;
} scene;

static scene now;

static void remove_told(const char *name) {
    char path[1024];
    path_of(path, sizeof path, name);
    remove(path);
}

static spisor_status take_key(void *context, const char *key, const char *label) {
    (void)context, (void)key, (void)label;
    return SPISOR_OK;
}

/** Nothing may write to the terminal before it is handed over. */
static spisor_status hand_over(void *context) {
    (void)context;
    now.hand_overs++;
    expect_file("calls", "auth list --format json\n", "what was started before the terminal was free");
    return now.hand_over_status;
}

static spisor_status await_key(void *context, const char *words) {
    (void)context;
    now.awaited_keys++;
    check_text(words, "Press a key to go back to oc.", "what stands below what OpenCode said");
    return SPISOR_OK;
}

/** Begins with OpenCode answering answer when it is asked for the sign-ins. */
static void start_scene(const char *answer) {
    static const char *const TOLD[] = {"calls",         LIST ".err",    LIST ".code",      LIST ".hang",  LIST ".started", LIST ".go",
                                       SWITCH ".out",   SWITCH ".err",  SWITCH ".code",    SWITCH ".hang", SWITCH ".started", SWITCH ".go",
                                       LOGOUT ".out",   LOGOUT ".err",  LOGOUT ".code",    LOGOUT ".hang", LOGOUT ".started", LOGOUT ".go",
                                       LOGIN ".code"};
    for (size_t index = 0; index < sizeof TOLD / sizeof *TOLD; index++) {
        remove_told(TOLD[index]);
    }
    write_file(ANSWERS, answer);
    memset(&now, 0, sizeof now);
    now.environment = cJSON_CreateObject();
    cJSON_AddStringToObject(now.environment, "TOLD_APPLICATION_FOLDER", SCRATCH_PATH);
    sign_ins_page_start(&now.page, OPENCODE_PATH, now.environment);
    book_start(&now.book);
    now.book.writer.key = take_key;
    now.book.writer.hand_over = hand_over;
    now.book.writer.await_key = await_key;
    now.page.writer = &now.book.writer;
    now.book.program = &now.page.program;
}

static void end_scene(void) {
    settle_question(&now.page.list);
    book_end(&now.book);
    sign_ins_page_end(&now.page, 0);
    cJSON_Delete(now.environment);
}

static void open_answered(const char *answer) {
    start_scene(answer);
    book_open(&now.book, SIGN_INS_PAGE);
    book_wait(&now.book);
}

static void each_sign_in_is_told_with_the_one_in_use(void) {
    start_scene(TWO_ACCOUNTS);
    write_file(LIST ".hang", "");
    book_open(&now.book, SIGN_INS_PAGE);
    book_expect(&now.book, "text Asking OpenCode, which starts its background service for this.");
    write_file(LIST ".go", "");
    book_wait(&now.book);
    book_expect_not(&now.book, "Asking OpenCode");
    book_expect(&now.book, "row Anthropic | sub | the browser | in use\n");
    book_expect(&now.book, "row OpenRouter | work | an API key | in use\n");
    book_expect(&now.book, "row OpenRouter | personal | an API key | \n");
    book_expect(&now.book, "text OpenCode cannot sign out of a variable of your system. Take it out there for that.\n");
    book_expect(&now.book, "told OpenRouter | OPENROUTER_API_KEY | a variable of your system | \n");
    book_expect_keys(&now.book, SECOND_ROW, "enter use this account, o sign out");
    book_expect_keys(&now.book, "openrouter cred_01", "enter sign out");
    expect_file("calls", "auth list --format json\n", "what OpenCode was asked");
    end_scene();
}

static void another_account_is_used_once_opencode_did_it(void) {
    open_answered(TWO_ACCOUNTS);
    write_file(SWITCH ".hang", "");
    book_choose(&now.book, SECOND_ROW);
    book_expect(&now.book, "status Switching to personal for OpenRouter.");
    book_choose(&now.book, SECOND_ROW);
    write_file(ANSWERS, SWITCHED);
    write_file(SWITCH ".go", "");
    book_wait(&now.book);
    book_expect(&now.book, "status OpenCode uses personal for OpenRouter from its next request on, in windows that are open too.");
    book_wait(&now.book);
    book_expect(&now.book, "row OpenRouter | personal | an API key | in use\n");
    book_expect_keys(&now.book, "openrouter cred_01", "enter use this account, o sign out");
    expect_file("calls", "auth list --format json\nauth switch openrouter cred_02\nauth list --format json\n",
                "it was switched once");
    end_scene();
}

static void expect_unswitched(const char *output, const char *errors, const char *said) {
    open_answered(TWO_ACCOUNTS);
    write_file(SWITCH ".out", output);
    write_file(SWITCH ".err", errors);
    write_file(SWITCH ".code", "1");
    book_choose(&now.book, SECOND_ROW);
    book_wait(&now.book);
    book_expect(&now.book, said);
    CHECK(now.book.status_role == TERMINAL_ROLE_DANGER_TEXT);
    book_expect(&now.book, "row OpenRouter | work | an API key | in use\n");
    end_scene();
}

static void a_switch_that_fails_says_why(void) {
    expect_unswitched("\xE2\x94\x8C  Switch account\n\xE2\x94\x82\n\xE2\x96\xA0  Credential not found for OpenRouter: cred_02\n\xE2\x94\x82\n",
                      "", "status opencode auth switch failed: Credential not found for OpenRouter: cred_02. Run `opencode auth switch`");
    expect_unswitched("T  Switch account\r\n|\r\nx  Credential not found\r\n", "", "failed: Credential not found. Run");
    expect_unswitched("", "the port is taken\n", "failed: the port is taken. Run");
}

static void a_switch_goes_on_beside_a_page_that_is_left(void) {
    open_answered(TWO_ACCOUNTS);
    write_file(SWITCH ".hang", "");
    book_choose(&now.book, SECOND_ROW);
    book_escape(&now.book);
    write_file(SWITCH ".go", "");
    book_open(&now.book, SIGN_INS_PAGE);
    while (now.page.wanted != NULL && check_failures == 0) {
        book_wait(&now.book);
    }
    book_expect(&now.book, "status OpenCode uses personal for OpenRouter");
    end_scene();
}

static void an_account_is_signed_out_once_the_user_said_so(void) {
    open_answered(TWO_ACCOUNTS);
    book_press(&now.book, SECOND_ROW, SIGN_OUT_KEY);
    check_text(book_page(&now.book), SIGN_INS_PAGE "/sign-out", "the question");
    book_expect(&now.book, "text Sign out of personal for OpenRouter?");
    CHECK(strstr(now.book.sheet, "Stay signed in") < strstr(now.book.sheet, "row Sign out"));
    book_choose(&now.book, "keep");
    check_text(book_page(&now.book), SIGN_INS_PAGE, "back on the list");
    expect_file("calls", "auth list --format json\n", "nobody was signed out");
    book_press(&now.book, SECOND_ROW, SIGN_OUT_KEY);
    write_file(LOGOUT ".hang", "");
    book_choose(&now.book, "sign-out");
    book_expect(&now.book, "status Signing out of personal for OpenRouter.");
    book_choose(&now.book, SECOND_ROW);
    write_file(ANSWERS, ONE_LEFT);
    write_file(LOGOUT ".go", "");
    book_wait(&now.book);
    book_expect(&now.book, "status Signed out of personal for OpenRouter.");
    book_wait(&now.book);
    book_expect_not(&now.book, "| personal |");
    expect_file("calls", "auth list --format json\nauth logout openrouter cred_02\nauth list --format json\n",
                "it was signed out once and nothing else done beside");
    end_scene();
}

static void the_account_in_use_is_asked_about_by_enter(void) {
    open_answered(TWO_ACCOUNTS);
    book_choose(&now.book, "openrouter cred_01");
    book_expect(&now.book, "text Sign out of work for OpenRouter?");
    book_escape(&now.book);
    check_text(book_page(&now.book), SIGN_INS_PAGE, "back on the list");
    expect_file("calls", "auth list --format json\n", "nobody was signed out");
    end_scene();
}

static void a_sign_out_that_fails_says_why(void) {
    open_answered(TWO_ACCOUNTS);
    write_file(LOGOUT ".out", "x  The provider did not answer\r\n");
    write_file(LOGOUT ".code", "1");
    book_press(&now.book, SECOND_ROW, SIGN_OUT_KEY);
    book_choose(&now.book, "sign-out");
    book_wait(&now.book);
    book_expect(&now.book, "status opencode auth logout failed: The provider did not answer. Run `opencode auth logout`");
    CHECK(now.book.status_role == TERMINAL_ROLE_DANGER_TEXT);
    book_expect(&now.book, "row OpenRouter | personal |");
    end_scene();
}

static void a_sign_in_has_the_terminal_and_the_list_is_asked_anew(void) {
    open_answered("[]\n");
    book_expect_keys(&now.book, WAY_IN, "enter sign in");
    write_file(ANSWERS, SWITCHED);
    book_choose(&now.book, WAY_IN);
    book_wait(&now.book);
    book_expect(&now.book, "row OpenRouter | personal | an API key | in use\n");
    book_expect_id(&now.book, WAY_IN);
    CHECK(now.hand_overs == 1 && now.awaited_keys == 0);
    expect_file("calls", "auth list --format json\nauth login\nauth list --format json\n", "what OpenCode was asked");
    end_scene();
}

/** 130 is what a program ends with after Ctrl+C. */
static void a_sign_in_that_was_given_up_leads_back_to_the_page(void) {
    open_answered(TWO_ACCOUNTS);
    write_file(LOGIN ".code", "130");
    book_choose(&now.book, WAY_IN);
    book_wait(&now.book);
    book_expect(&now.book, "row Anthropic | sub |");
    CHECK(now.hand_overs == 1 && now.awaited_keys == 1);
    expect_file("calls", "auth list --format json\nauth login\nauth list --format json\n", "what OpenCode was asked");
    end_scene();
}

static void a_sign_in_that_cannot_start_says_so(void) {
    open_answered(TWO_ACCOUNTS);
    now.hand_over_status = SPISOR_REFUSED;
    book_choose(&now.book, WAY_IN);
    book_expect(&now.book, "status The terminal could not be handed over, so nothing was started.");
    book_wait(&now.book);
    expect_file("calls", "auth list --format json\nauth list --format json\n", "nothing was started");
    end_scene();
    open_answered(TWO_ACCOUNTS);
    now.page.opencode.binary = SCRATCH_PATH "/nowhere.exe";
    book_choose(&now.book, WAY_IN);
    book_expect(&now.book, "status ");
    CHECK(now.book.status_role == TERMINAL_ROLE_DANGER_TEXT && now.awaited_keys == 0);
    end_scene();
}

static void the_list_is_asked_for_again(void) {
    open_answered(TWO_ACCOUNTS);
    write_file(ANSWERS, SWITCHED);
    book_tell(&now.book);
    book_expect(&now.book, "row Anthropic");
    book_press(&now.book, SECOND_ROW, "r");
    book_wait(&now.book);
    book_expect_not(&now.book, "Anthropic");
    write_file(ANSWERS, TWO_ACCOUNTS);
    book_escape(&now.book);
    book_open(&now.book, SIGN_INS_PAGE);
    book_wait(&now.book);
    book_expect(&now.book, "row Anthropic");
    end_scene();
}

static void a_list_that_fails_keeps_what_was_known(void) {
    open_answered(TWO_ACCOUNTS);
    write_file(ANSWERS, "");
    write_file(LIST ".err", "Managed service port 1 is already in use\n");
    write_file(LIST ".code", "1");
    book_press(&now.book, SECOND_ROW, "r");
    book_wait(&now.book);
    book_expect(&now.book, "text opencode auth list failed: Managed service port 1 is already in use. Run `opencode auth list`");
    book_expect(&now.book, "row Anthropic | sub |");
    end_scene();
}

static void expect_answer_told(const char *answer, const char *said) {
    open_answered(answer);
    book_expect(&now.book, said);
    end_scene();
}

static void no_sign_in_and_an_unknown_form_are_told(void) {
    expect_answer_told("[]\n", "text You are signed in to none. Only OpenCode's own providers need it, not those of forebay.\nrow Sign in to a provider |");
    expect_answer_told("{\"data\": []}", "text opencode auth list answered in a form oc does not know. See your sign-ins");
    expect_answer_told("[{\"id\": \"plum\"}]", "answered in a form oc does not know");
    expect_answer_told("[" SERVICE("plum", "Plum", "{\"type\": \"credential\", \"label\": \"x\"}, " WORK) "]", "row Plum | work |");
    expect_answer_told("[" SERVICE("plum", "Plum", SAVED("cred_1", "x", "passkey")) "]", "row Plum | x | passkey | in use");
}

static void an_account_that_is_told_twice_is_listed_and_used_once(void) {
    open_answered("[" SERVICE("openrouter", "OpenRouter", WORK ", " PERSONAL ", " PERSONAL) "]");
    book_expect(&now.book, "row OpenRouter | personal | an API key | \n");
    CHECK(now.book.id_count == 3);
    book_choose(&now.book, SECOND_ROW);
    book_wait(&now.book);
    book_expect(&now.book, "status OpenCode uses personal for OpenRouter");
    end_scene();
}

/** OpenCode would read such a word as an option. */
static void what_looks_like_an_option_has_no_key(void) {
    expect_answer_told("[" SERVICE("plum", "Plum", WORK ", " SAVED("--help", "odd", "key")) "]", "told Plum | odd | an API key | \n");
    expect_answer_told("[" SERVICE("-p", "Pear", WORK ", " PERSONAL) "]", "told Pear | personal | an API key | \n");
}

/** OpenCode may come to tell more of an account one day. */
static void nothing_but_what_is_shown_is_taken(void) {
    start_scene("[" SERVICE("plum", "Plum", "{\"type\": \"credential\", \"id\": \"c\", \"label\": \"x\", \"method\": \"key\", \"value\": \"sk-secret\"}") "]");
    book_open(&now.book, SIGN_INS_PAGE);
    book_wait(&now.book);
    spisor_program_answer answer;
    CHECK(spisor_program_look_at_answer(now.page.list.asker, &answer));
    char *kept = cJSON_PrintUnformatted(answer.value);
    check_text(kept, "[{\"service\":\"plum\",\"name\":\"Plum\",\"isStored\":true,\"account\":\"c\",\"label\":\"x\",\"method\":\"key\",\"isUsed\":true}]",
               "what is kept");
    cJSON_free(kept);
    spisor_program_free_answer(&answer);
    end_scene();
}

static void without_opencode_nothing_is_asked(void) {
    start_scene(TWO_ACCOUNTS);
    now.page.opencode.binary = NULL;
    book_open(&now.book, SIGN_INS_PAGE);
    book_expect(&now.book, "text OpenCode's command line was not found");
    expect_file("calls", NULL, "nobody was asked");
    end_scene();
}

/** Fails each allocation of telling the answered page: it is whole, or says that memory ran out, and leaves nothing. */
static void memory_that_runs_out_is_told(allocation_failure_mode mode) {
    open_answered(TWO_ACCOUNTS);
    spisor_status status = SPISOR_OUT_OF_MEMORY;
    for (uint64_t attempt = 1; status != SPISOR_OK && attempt < 2000; attempt++) {
        int64_t blocks = spisor_memory_live_blocks();
        now.book.sheet[0] = '\0';
        now.book.id_count = 0;
        now.book.keys[0] = '\0';
        now.book.column_count = 0;
        fail_allocation(mode, attempt);
        status = now.page.program.tell(&now.page, SIGN_INS_PAGE);
        fail_allocation(mode, 0);
        CHECK(status == SPISOR_OUT_OF_MEMORY || (status == SPISOR_OK && strstr(now.book.sheet, "OPENROUTER_API_KEY") != NULL));
        CHECK(spisor_memory_live_blocks() == blocks);
    }
    CHECK(status == SPISOR_OK);
    end_scene();
}

int main(void) {
    spisor_json_use_library_allocator();
    int64_t blocks = spisor_memory_live_blocks();
    CHECK(spisor_make_directories(SCRATCH_PATH) == SPISOR_OK);
    each_sign_in_is_told_with_the_one_in_use();
    another_account_is_used_once_opencode_did_it();
    a_switch_that_fails_says_why();
    a_switch_goes_on_beside_a_page_that_is_left();
    an_account_is_signed_out_once_the_user_said_so();
    the_account_in_use_is_asked_about_by_enter();
    a_sign_out_that_fails_says_why();
    a_sign_in_has_the_terminal_and_the_list_is_asked_anew();
    a_sign_in_that_was_given_up_leads_back_to_the_page();
    a_sign_in_that_cannot_start_says_so();
    the_list_is_asked_for_again();
    a_list_that_fails_keeps_what_was_known();
    no_sign_in_and_an_unknown_form_are_told();
    an_account_that_is_told_twice_is_listed_and_used_once();
    what_looks_like_an_option_has_no_key();
    nothing_but_what_is_shown_is_taken();
    without_opencode_nothing_is_asked();
    memory_that_runs_out_is_told(FAIL_ONE_ALLOCATION);
    memory_that_runs_out_is_told(FAIL_EVERY_LATER_ALLOCATION);
    CHECK(spisor_memory_live_blocks() == blocks);
    return check_summary("sign_ins_page_test");
}
