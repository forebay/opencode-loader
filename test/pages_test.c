#include "loader_world.h"

/**
 * @file
 * `oc loader plugins`, `providers` and `accounts` as a user starts them, over the real runtime and forebay-library, with a
 * stand-in for the library that draws. It presses the keys it is told and writes down which pages were shown.
 */

#define SUITE "pages"
#define PLUGINS_TOLD "spisor/plugins: plugin/" FRONT_DOOR "\n"
#define NOT_A_KEY "sk-not-a-real-key"

static void forget_signal(const host_world *world, const char *name) {
    char *path = runtime_joined(world->signals, name);
    (void)remove(path);
    spisor_memory_release(path);
}

/** Runs `oc` with the NULL-ended words behind it in a terminal of kind, keys, `<row> <key>` a line, being pressed. */
static void type_command(host_world *world, program *run, const char *const *words, const char *keys, const char *kind) {
    const char *arguments[8] = {LOADER, "open"};
    size_t count = 2;
    for (; *words != NULL && count < 7; words++) {
        arguments[count++] = *words;
    }
    forget_signal(world, "pages.log");
    write_in(world->signals, "pages.keys", keys);
    world->terminal = kind;
    world->terminal_attached = kind != NULL;
    (void)run_starter(world, run, arguments);
}

static void expect_run(const program *run, int code, const char *said, const char *label) {
    if (run->exit_code != code || (said != NULL && strstr(run->err, said) == NULL)) {
        fprintf(stderr, "%s: it answered %d, expected %d and \"%s\": %s\n", label, run->exit_code, code,
                said == NULL ? "" : said, run->err);
        check_failures++;
    }
}

static void expect_told(const host_world *world, const char *expected, const char *label) {
    char *told = text_in(world->signals, "pages.log");
    check_text(told == NULL ? "no page" : told, expected, label);
    spisor_memory_release(told);
}

static void expect_pages(host_world *world, const char *word, const char *keys, const char *expected) {
    const char *words[] = {"loader", word, NULL};
    program run;
    type_command(world, &run, words, keys, "xterm");
    expect_run(&run, 0, NULL, word);
    expect_told(world, expected, word);
    program_free(&run);
}

/** Expects `oc` with the NULL-ended words to end with code and say said, and no page to be shown. */
static void expect_no_page(host_world *world, const char *const *words, const char *kind, int code, const char *said) {
    program run;
    type_command(world, &run, words, "", kind);
    expect_run(&run, code, said, said);
    CHECK(strstr(run.err, NOT_A_KEY) == NULL && strstr(run.out, NOT_A_KEY) == NULL);
    expect_told(world, "no page", said);
    program_free(&run);
}

static void start_installed_world(host_world *world, const char *label) {
    start_opencode_world(world, SUITE, label, DRAWING_LOADER_PATH);
    put_opencode(world);
    expect_install(world, 0, NULL, label);
}

static void its_words_show_the_shared_pages(void) {
    host_world world;
    start_installed_world(&world, "shown");
    expect_pages(&world, "plugins", "", PLUGINS_TOLD "closed\n");
    expect_pages(&world, "plugins", "plugin/" FRONT_DOOR " enter",
                 PLUGINS_TOLD "spisor/plugin/" FRONT_DOOR ": switch-off\n" PLUGINS_TOLD "closed\n");
    expect_pages(&world, "providers", "", "forebay/providers:\nclosed\n");
    expect_pages(&world, "accounts", "", "forebay/accounts:\nclosed\n");
    finish_world(&world);
}

static void where_no_page_can_be_seen_it_says_so(void) {
    static const char *const PLUGINS[] = {"loader", "plugins", NULL};
    host_world world;
    start_installed_world(&world, "unseen");
    expect_no_page(&world, PLUGINS, NULL, 2, "needs a terminal");
    expect_no_page(&world, PLUGINS, "dumb", 2, "needs a terminal");
    write_in(world.signals, "pages.refuses", "");
    expect_no_page(&world, PLUGINS, "xterm", 1, "the terminal is of no kind that can be drawn on");
    finish_world(&world);
}

static void other_words_show_nothing_and_are_not_repeated(void) {
    static const char *const NONE[] = {"loader", NULL};
    static const char *const FOREIGN[] = {"loader", NOT_A_KEY, NULL};
    static const char *const FURTHER[] = {"loader", "plugins", NOT_A_KEY, NULL};
    static const char *const HANDED_OVER[] = {"--", "loader", "plugins", NULL};
    static const char *const ALONE[] = {NULL};
    host_world world;
    start_installed_world(&world, "words");
    expect_no_page(&world, NONE, "xterm", 2, "loader takes providers, accounts, or plugins");
    expect_no_page(&world, FOREIGN, "xterm", 2, "loader takes providers, accounts, or plugins");
    expect_no_page(&world, FURTHER, "xterm", 2, "loader takes providers, accounts, or plugins");
    expect_no_page(&world, HANDED_OVER, "xterm", 1, "cannot start OpenCode yet");
    expect_no_page(&world, ALONE, "xterm", 1, "cannot start OpenCode yet");
    finish_world(&world);
}

int main(void) {
    its_words_show_the_shared_pages();
    where_no_page_can_be_seen_it_says_so();
    other_words_show_nothing_and_are_not_repeated();
    return check_summary("pages_test");
}
