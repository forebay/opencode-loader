#include "start_words.h"

#include <string.h>

/** How a command of OpenCode's stands to sessions. */
typedef struct known_command {
    const char *name;
    start_kind kind;
} known_command;

static const known_command COMMANDS[] = {
    {"run", START_IN_THE_SERVICE}, {"mini", START_IN_THE_SERVICE}, {"serve", START_AS_TYPED},     {"acp", START_AS_TYPED},
    {"api", START_NO_SESSION},     {"auth", START_NO_SESSION},     {"debug", START_NO_SESSION},   {"login", START_NO_SESSION},
    {"machine", START_NO_SESSION}, {"mcp", START_NO_SESSION},      {"models", START_NO_SESSION},  {"pair", START_NO_SESSION},
    {"plugin", START_NO_SESSION},  {"reload", START_NO_SESSION},   {"service", START_NO_SESSION}, {"session", START_NO_SESSION},
    {"stats", START_NO_SESSION},   {"uninstall", START_NO_SESSION}, {"upgrade", START_NO_SESSION},
    {"update", START_NO_SESSION},
};

static int is_among(const char *word, const char *const *names) {
    for (; *names != NULL; names++) {
        if (strcmp(word, *names) == 0) {
            return 1;
        }
    }
    return 0;
}

/** Whether word is the option called name, alone or with its value behind a `=`. */
static int is_option(const char *word, const char *name) {
    size_t length = strlen(name);
    return strncmp(word, name, length) == 0 && (word[length] == '\0' || word[length] == '=');
}

/** How many of the count words stand before the `--` that ends the options. */
static int before_the_end(int count, const char *const *words) {
    int at = 0;
    while (at < count && strcmp(words[at], "--") != 0) {
        at++;
    }
    return at;
}

/** The place of the first word that is neither an option nor the value of one, count for none. */
static int first_plain(int count, const char *const *words) {
    static const char *const WITH_VALUE[] = {"--session", "-s", "--prompt", "-p", "--server", "--log-level", "--completions", NULL};
    int at = 0;
    while (at < count && words[at][0] == '-') {
        at += is_among(words[at], WITH_VALUE) ? 2 : 1;
    }
    return at < count ? at : count;
}

/** The command the word names, NULL for none: a word that is no command is the folder OpenCode opens. */
static const known_command *command_named(const char *word) {
    for (size_t index = 0; index < sizeof COMMANDS / sizeof *COMMANDS; index++) {
        if (strcmp(COMMANDS[index].name, word) == 0) {
            return &COMMANDS[index];
        }
    }
    return NULL;
}

/** What the options among words make of a start that would use the service. */
static start_kind kind_by_options(int count, const char *const *words) {
    static const char *const TOLD_AND_DONE[] = {"--help", "-h", "--version", "-v", NULL};
    start_kind kind = START_IN_THE_SERVICE;
    for (int at = 0; at < count; at++) {
        if (is_among(words[at], TOLD_AND_DONE)) {
            return START_NO_SESSION;
        }
        if (is_option(words[at], "--server")) {
            kind = START_ELSEWHERE;
        } else if (kind == START_IN_THE_SERVICE &&
                   (is_option(words[at], OPENCODE_OWN_SERVICE) || is_option(words[at], "--no-standalone"))) {
            kind = START_AS_TYPED;
        }
    }
    return kind;
}

start_words read_start_words(int count, const char *const *words) {
    int option_count = before_the_end(count, words);
    int plain = first_plain(option_count, words);
    const known_command *command = plain < option_count ? command_named(words[plain]) : NULL;
    start_kind kind = kind_by_options(option_count, words);
    if (command != NULL && command->kind != START_IN_THE_SERVICE && kind != START_NO_SESSION) {
        kind = command->kind;
    }
    return (start_words){kind, command == NULL ? 0 : plain + 1};
}
