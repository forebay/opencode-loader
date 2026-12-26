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

/** The first words an install, a command of the loader and OpenCode start it with. */
static const char *const WORDS[] = {"register", "open"};

static int is_known(const char *word) {
    for (size_t index = 0; index < sizeof WORDS / sizeof *WORDS; index++) {
        if (strcmp(word, WORDS[index]) == 0) {
            return 1;
        }
    }
    return 0;
}

static int misused(const char *word) {
    const char *parts[3] = {LOADER_ID " does not know the word \"", word, "\""};
    cJSON *refusal = cli_refusal(parts, 3, "start it by its command, oc");
    cli_print_refusal_printably(refusal);
    cJSON_Delete(refusal);
    return CLI_EXIT_MISUSED;
}

static int run(int count, char **arguments) {
    static const cli_program SPEAKER = {LOADER_ID, NULL, NULL};
    spisor_program *program = NULL;
    cJSON *refusal = NULL;
    cli_speak_for(&SPEAKER);
    if (count < 2 || !is_known(arguments[1])) {
        return misused(count < 2 ? "" : arguments[1]);
    }
    if (!spisor_program_open(&program, count - 1, arguments + 1, &refusal)) {
        return cli_refuse(refusal);
    }
    int is_registered = opencode_register(program, &refusal);
    spisor_program_close(program);
    return is_registered ? CLI_EXIT_DONE : cli_refuse(refusal);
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
