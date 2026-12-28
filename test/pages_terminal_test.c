#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif

#include "loader_world.h"

#include "pseudo_terminal.h"

#if defined(_WIN32)
#include <process.h>
#endif

/**
 * @file
 * The shared pages as somebody sees them who types `oc loader <word>`: the installed program runs in a terminal of its own,
 * 80 and 50 columns wide, over the library that draws. Each screen waited for is left beside the worlds as text.
 */

#define SUITE "pages-terminal"
/** What this test starts itself with to be the one who types, since a terminal takes a program with two words. */
#define TYPED_MODE "typed"
#define ENTER "\r"
#define ESCAPE "\x1b"
#define NO_PROGRAM 11

static const drawing_library DRAWING = {TERMINAL_LIBRARY_DECLARATION_PATH, TERMINAL_LIBRARY_PATH, TERMINAL_LIBRARY_NAME};

static const char *itself;

#if defined(_WIN32)
static int type_command(const char *starter, const char *word) {
    const char *arguments[] = {"spisor-boot", LOADER, "open", "loader", word, NULL};
    return (int)_spawnv(_P_WAIT, starter, arguments);
}

static void set_variable(const char *name, const char *value) {
    CHECK(_putenv_s(name, value) == 0);
}
#else
static int type_command(const char *starter, const char *word) {
    execl(starter, "spisor-boot", LOADER, "open", "loader", word, (char *)NULL);
    return NO_PROGRAM;
}

static void set_variable(const char *name, const char *value) {
    CHECK(setenv(name, value, 1) == 0);
}
#endif

/** Puts this process, and what it starts, into the world. */
static void enter_world(const host_world *world) {
    cJSON *environment = world_environment(world);
    const cJSON *variable;
    cJSON_ArrayForEach(variable, environment) {
        set_variable(variable->string, variable->valuestring);
    }
    cJSON_Delete(environment);
}

static void start_typing(pseudo_terminal *terminal, const host_world *world, int columns, const char *word) {
    char *starter = starter_path_of(world);
    set_variable("TYPED_STARTER", starter);
    terminal_start(terminal, columns, itself, TYPED_MODE, word);
    spisor_memory_release(starter);
}

static void keep_screen(pseudo_terminal *terminal, const char *name) {
    char file[64];
    runtime_pause_milliseconds(2 * TERMINAL_KEY_MILLISECONDS);
    terminal_look(terminal);
    snprintf(file, sizeof file, "%s-%d.txt", name, terminal->screen.columns);
    write_in(SCREENS_PATH, file, screen_text(&terminal->screen));
}

static void leave(pseudo_terminal *terminal) {
    terminal_press(terminal, ESCAPE);
    CHECK(terminal_finish(terminal) == 0);
    spisor_memory_release(terminal->written);
}

static void plugins_lead_to_one_of_them_and_back(const host_world *world, int columns) {
    pseudo_terminal terminal;
    start_typing(&terminal, world, columns, "plugins");
    terminal_wait_for(&terminal, FRONT_DOOR);
    CHECK(terminal_shows(&terminal, "Plugins") && terminal_shows(&terminal, "1.0.0"));
    keep_screen(&terminal, "plugins");
    terminal_press(&terminal, ENTER);
    terminal_wait_for(&terminal, "Switch off");
    keep_screen(&terminal, "plugin");
    terminal_press(&terminal, ESCAPE);
    terminal_wait_for(&terminal, "State");
    leave(&terminal);
}

static void a_page_of_forebay_is_shown(const host_world *world, int columns, const char *word, const char *title) {
    pseudo_terminal terminal;
    start_typing(&terminal, world, columns, word);
    terminal_wait_for(&terminal, title);
    keep_screen(&terminal, word);
    leave(&terminal);
}

static void show_at(const host_world *world, int columns) {
    plugins_lead_to_one_of_them_and_back(world, columns);
    a_page_of_forebay_is_shown(world, columns, "providers", "Providers");
    a_page_of_forebay_is_shown(world, columns, "accounts", "Accounts");
}

int main(int count, char **arguments) {
    host_world world;
    itself = arguments[0];
    if (count > 2 && strcmp(arguments[1], TYPED_MODE) == 0) {
        return type_command(getenv("TYPED_STARTER"), arguments[2]);
    }
    start_opencode_world_drawn_by(&world, SUITE, "seen", LOADER_PATH, &DRAWING);
    world.terminal = "xterm-256color";
    put_opencode(&world);
    expect_install(&world, 0, NULL, "the install");
    enter_world(&world);
    show_at(&world, 80);
    show_at(&world, 50);
    finish_world(&world);
    return check_summary("pages_terminal_test");
}
