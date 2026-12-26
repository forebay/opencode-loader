#include <string.h>

#include "cli/output.h"
#include "cli/refusal.h"
#include "opencode.h"
#include "program/program.h"
#include "register.h"

#if defined(_WIN32)
#include <wchar.h>

#include "cli/arguments.h"
#endif

/** A word this program is started with, what of it cannot be done yet, and what to do instead; NULL for nothing. */
typedef struct word {
    const char *name;
    const char *missing;
    const char *fix;
} word;

static const word WORDS[] = {
    {"register", NULL, NULL},
    {"open", LOADER_ID " cannot start OpenCode yet",
     "start OpenCode by its own command, " OPENCODE_BINARY ", until a newer version of the loader can"},
    {"session", LOADER_ID " cannot run the providers beside OpenCode yet",
     "use a provider that runs inside OpenCode until a newer version of the loader can"},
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

/** Ends the program after its registration, refused for a word it cannot do yet, so that nobody takes it for done. */
static int finish(const word *asked) {
    return asked->missing == NULL ? CLI_EXIT_DONE : cli_refuse(cli_refusal(&asked->missing, 1, asked->fix));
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
    if (!spisor_program_open(&program, count - 1, arguments + 1, &refusal)) {
        return cli_refuse(refusal);
    }
    int is_registered = opencode_register(program, &refusal);
    if (!is_registered) {
        spisor_program_refuse(program, refusal);
    }
    spisor_program_close(program);
    return is_registered ? finish(asked) : cli_refuse(refusal);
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
