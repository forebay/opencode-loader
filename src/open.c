#include "open.h"

#include <string.h>

#include "cli/output.h"
#include "cli/refusal.h"
#include "cli/words.h"
#include "find_command.h"
#include "home_page.h"
#include "launch.h"
#include "models_page.h"
#include "open_pages.h"
#include "opencode.h"
#include "sessions_page.h"
#include "shared_pages.h"
#include "sign_ins_page.h"

#define LOADER_WORD "loader"
#define ACTION_WORD "action"

/** The refusal where the PATH holds no command line of OpenCode's. */
static cJSON *missing_refusal(const opencode_command *found) {
    static const char *const NOTHING = "OpenCode's command line was not found";
    const char *app[] = {NOTHING, ": ", found->desktop_app, " is OpenCode's desktop app, which only opens its window"};
    return found->desktop_app == NULL
               ? cli_refusal(&NOTHING, 1, "install OpenCode's command line, and open a new terminal")
               : cli_refusal(app, 4, "install OpenCode's command line beside it, or start the desktop app yourself");
}

static int start_opencode(spisor_program *program, int count, const char *const *words) {
    opencode_command found;
    cJSON *refusal = NULL;
    int is_known = opencode_find_command(program, &found, &refusal);
    int code = 0;
    if (is_known && found.path != NULL) {
        code = opencode_launch(program, found.path, count, words);
    } else {
        code = cli_refuse(is_known ? missing_refusal(&found) : refusal);
    }
    opencode_free_command(&found);
    return code;
}

static int start_bare(spisor_program *program) {
    static const char *const NO_WORDS[] = {NULL};
    return start_opencode(program, 0, NO_WORDS);
}

/** The page word stands for, NULL for none. */
static const char *page_of_word(const char *word) {
    static const struct {
        const char *word;
        const char *page;
    } PAGES[] = {{"sessions", SESSIONS_PAGE},
                 {"models", MODELS_PAGE},
                 {"sign-ins", SIGN_INS_PAGE},
                 {"providers", PROVIDER_PAGES "providers"},
                 {"accounts", PROVIDER_PAGES "accounts"},
                 {"plugins", PLUGIN_PAGES "plugins"}};
    for (size_t index = 0; index < sizeof PAGES / sizeof *PAGES; index++) {
        if (strcmp(PAGES[index].word, word) == 0) {
            return PAGES[index].page;
        }
    }
    return NULL;
}

static int refuse_unseen(spisor_program *program) {
    (void)program;
    return cli_misuse("loader shows pages, which needs a terminal that can be drawn on and a library that draws");
}

/** @implNote What was typed is not repeated, since it may be a secret. */
static int run_loader_words(spisor_program *program, int count, char **words) {
    if (count > 0 && strcmp(words[0], ACTION_WORD) == 0) {
        return spisor_program_action(program, count - 1, words + 1);
    }
    const char *page = count == 1 ? page_of_word(words[0]) : NULL;
    return page != NULL ? opencode_show_page(program, page, start_opencode, refuse_unseen)
                        : cli_misuse(LOADER_WORD " takes sessions, models, sign-ins, providers, accounts, plugins, or " ACTION_WORD
                                                 " with a plugin and its action");
}

int opencode_open(spisor_program *program, int count, char **words) {
    int is_for_loader = count > 0 && strcmp(words[0], LOADER_WORD) == 0;
    if (is_for_loader) {
        return run_loader_words(program, count - 1, words + 1);
    }
    return count == 0 ? opencode_show_page(program, HOME_PAGE, start_opencode, start_bare)
                      : start_opencode(program, count, (const char *const *)words);
}
