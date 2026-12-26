#include <string.h>

#include "cli/output.h"
#include "cli/refusal.h"
#include "find_command.h"
#include "keeper.h"
#include "opencode.h"
#include "program/program.h"
#include "register.h"

#if defined(_WIN32)
#include <wchar.h>

#include "cli/arguments.h"
#endif

/**
 * The refusal for what the PATH holds; nothing starts OpenCode yet, and a word that did nothing is not taken for done.
 */
static cJSON *opening_refusal(const opencode_command *found) {
    static const char *const NOTHING = "OpenCode's command line was not found";
    static const char *const CANNOT = LOADER_ID " cannot start OpenCode yet";
    const char *app[] = {NOTHING, ": ", found->desktop_app, " is OpenCode's desktop app, which only opens its window"};
    if (found->path != NULL) {
        return cli_refusal(&CANNOT, 1,
                           "start OpenCode by its own command, " OPENCODE_BINARY
                           ", until a newer version of the loader can");
    }
    return found->desktop_app == NULL
               ? cli_refusal(&NOTHING, 1, "install OpenCode's command line, and open a new terminal")
               : cli_refusal(app, 4, "install OpenCode's command line beside it, or start the desktop app yourself");
}

static int refuse_to_open(spisor_program *program, int count, char **arguments) {
    opencode_command found;
    cJSON *refusal = NULL;
    (void)count;
    (void)arguments;
    if (opencode_find_command(program, &found, &refusal)) {
        refusal = opening_refusal(&found);
    }
    opencode_free_command(&found);
    return cli_refuse(refusal);
}

/**
 * A word this program is started with, given what follows it: whether there is anything to do, NULL for always, and
 * what it does once the program is registered, NULL for nothing more. Each answers the exit code.
 */
typedef struct word {
    const char *name;
    int (*is_needed)(int count, char **arguments, int *code);
    int (*run)(spisor_program *program, int count, char **arguments);
} word;

static const word WORDS[] = {
    {"register", NULL, NULL},
    {"open", NULL, refuse_to_open},
    {"session", opencode_may_keep, opencode_keep},
};

static const word *word_named(const char *name) {
    for (size_t index = 0; index < sizeof WORDS / sizeof *WORDS; index++) {
        if (strcmp(name, WORDS[index].name) == 0) {
            return &WORDS[index];
        }
    }
    return NULL;
}

static int misused(const char *name) {
    const char *parts[3] = {LOADER_ID " does not know the word \"", name, "\""};
    cJSON *refusal = cli_refusal(parts, 3, "start it by its command, oc");
    cli_print_refusal_printably(refusal);
    cJSON_Delete(refusal);
    return CLI_EXIT_MISUSED;
}

/** Runs the word in the open program, registered first when an install did not come to it. */
static int run_registered(spisor_program *program, const word *asked, int count, char **arguments) {
    cJSON *refusal = NULL;
    if (!opencode_register(program, &refusal)) {
        spisor_program_refuse(program, refusal);
        return cli_refuse(refusal);
    }
    return asked->run == NULL ? CLI_EXIT_DONE : asked->run(program, count, arguments);
}

static int run(int count, char **arguments) {
    static const cli_program SPEAKER = {LOADER_ID, NULL, NULL};
    spisor_program *program = NULL;
    cJSON *refusal = NULL;
    cli_speak_for(&SPEAKER);
    const word *asked = count < 2 ? NULL : word_named(arguments[1]);
    if (asked == NULL) {
        return misused(count < 2 ? "" : arguments[1]);
    }
    int code = CLI_EXIT_DONE;
    if (asked->is_needed != NULL && !asked->is_needed(count - 2, arguments + 2, &code)) {
        return code;
    }
    if (!spisor_program_open(&program, count - 1, arguments + 1, &refusal)) {
        return cli_refuse(refusal);
    }
    code = run_registered(program, asked, count - 2, arguments + 2);
    spisor_program_close(program);
    return code;
}

#if defined(_WIN32)

int wmain(int count, wchar_t **wide) {
    char **arguments = cli_utf8_arguments(count, wide);
    int code = arguments == NULL ? CLI_EXIT_MISUSED : run(count, arguments);
    cli_free_arguments(arguments, count);
    return code;
}

#else

int main(int count, char **arguments) {
    return run(count, arguments);
}

#endif
