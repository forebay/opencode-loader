#include "sign_ins.h"

#include <string.h>

#include "cli/refusal.h"
#include "opencode.h"
#include "page_change.h"
#include "program/command_answer.h"
#include "spisor/allocation.h"

#define LIST_COMMAND OPENCODE_BINARY " auth list"
#define SWITCH_COMMAND OPENCODE_BINARY " auth switch"
#define SIGN_OUT_COMMAND OPENCODE_BINARY " auth logout"
/** OpenCode loads its plugins before it answers, on a slow disk for many seconds. */
#define PATIENCE_MILLISECONDS 60000

static const char *text_of(const cJSON *object, const char *name) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, name));
}

static int add_text(cJSON *object, const char *name, const char *text) {
    return (text == NULL ? cJSON_AddNullToObject(object, name) : cJSON_AddStringToObject(object, name, text)) != NULL;
}

static int is_stored(const cJSON *connection) {
    const char *type = text_of(connection, "type");
    return type != NULL && strcmp(type, "credential") == 0;
}

/** Whether connection is one this can tell and, when it is a saved account, name to OpenCode. */
static int is_known(const cJSON *connection) {
    return is_stored(connection) ? text_of(connection, "id") != NULL && text_of(connection, "label") != NULL
                                 : text_of(connection, "name") != NULL;
}

/** Adds connection, one of service's, to sign_ins; 0 when memory runs out. */
static int add_sign_in(cJSON *sign_ins, const cJSON *service, const cJSON *connection, int is_used) {
    int is_saved = is_stored(connection);
    const char *name = text_of(service, "name");
    cJSON *sign_in = cJSON_CreateObject();
    int is_whole = add_text(sign_in, "service", text_of(service, "id")) &&
                   add_text(sign_in, "name", name == NULL ? text_of(service, "id") : name) &&
                   cJSON_AddBoolToObject(sign_in, "isStored", is_saved) != NULL &&
                   add_text(sign_in, "account", is_saved ? text_of(connection, "id") : NULL) &&
                   add_text(sign_in, "label", text_of(connection, is_saved ? "label" : "name")) &&
                   add_text(sign_in, "method", is_saved ? text_of(connection, "method") : NULL) &&
                   cJSON_AddBoolToObject(sign_in, "isUsed", is_used) != NULL;
    if (is_whole && cJSON_AddItemToArray(sign_ins, sign_in)) {
        return 1;
    }
    cJSON_Delete(sign_in);
    return 0;
}

/** Whether account of the service called id is among sign_ins. */
static int has_account(const cJSON *sign_ins, const char *id, const char *account) {
    const cJSON *sign_in;
    cJSON_ArrayForEach(sign_in, sign_ins) {
        const char *known = text_of(sign_in, "account");
        if (known != NULL && strcmp(known, account) == 0 && strcmp(text_of(sign_in, "service"), id) == 0) {
            return 1;
        }
    }
    return 0;
}

/** Whether connection of service is to be told: one this can tell, and an account once, however often it is told. */
static int is_told(const cJSON *sign_ins, const cJSON *service, const cJSON *connection) {
    return is_known(connection) &&
           !(is_stored(connection) && has_account(sign_ins, text_of(service, "id"), text_of(connection, "id")));
}

static int add_service(cJSON *sign_ins, const cJSON *service) {
    const cJSON *connections = cJSON_GetObjectItemCaseSensitive(service, "connections");
    const cJSON *connection;
    int is_whole = 1;
    cJSON_ArrayForEach(connection, connections) {
        int is_used = connection == connections->child;
        is_whole = is_whole && (!is_told(sign_ins, service, connection) || add_sign_in(sign_ins, service, connection, is_used));
    }
    return is_whole;
}

static int are_services(const cJSON *said) {
    const cJSON *service;
    int are_known = cJSON_IsArray(said);
    cJSON_ArrayForEach(service, said) {
        are_known = are_known && text_of(service, "id") != NULL &&
                    cJSON_IsArray(cJSON_GetObjectItemCaseSensitive(service, "connections"));
    }
    return are_known;
}

static cJSON *sign_ins_of(const cJSON *said) {
    const cJSON *service;
    cJSON *sign_ins = cJSON_CreateArray();
    int is_whole = sign_ins != NULL;
    cJSON_ArrayForEach(service, said) {
        is_whole = is_whole && add_service(sign_ins, service);
    }
    if (!is_whole) {
        cJSON_Delete(sign_ins);
        return NULL;
    }
    return sign_ins;
}

static cJSON *read_sign_ins(const spisor_program_asked_place *place, const cli_quiet_answer *answer, cJSON **refusal) {
    static const char *const UNKNOWN = LIST_COMMAND " answered in a form " LOADER_COMMAND " does not know";
    cJSON *said = spisor_program_said_json(answer, LIST_COMMAND, refusal);
    int is_known_form = are_services(said);
    cJSON *sign_ins = is_known_form ? sign_ins_of(said) : NULL;
    (void)place;
    if (said != NULL && !is_known_form) {
        *refusal = cli_refusal(&UNKNOWN, 1, "see your sign-ins with `" LIST_COMMAND "`, and update " LOADER_ID);
    }
    cJSON_Delete(said);
    return sign_ins;
}

static char *copy_of(const char *text, size_t length) {
    char *copy = spisor_memory_allocate(length + 1);
    if (copy != NULL) {
        memcpy(copy, text, length);
        copy[length] = '\0';
    }
    return copy;
}

/**
 * What OpenCode told of the failure on output, freed; NULL when it told none or memory ran out.
 *
 * @implNote It draws a mark before that line, another one where the terminal has no Unicode.
 */
static char *told_failure(const char *output) {
    static const char *const MARKS[] = {"\xE2\x96\xA0  ", "x  "};
    for (const char *line = output; line != NULL; line = strchr(line, '\n')) {
        line += *line == '\n';
        for (size_t index = 0; index < sizeof MARKS / sizeof *MARKS; index++) {
            size_t length = strlen(MARKS[index]);
            if (strncmp(line, MARKS[index], length) == 0) {
                return copy_of(line + length, strcspn(line + length, "\r\n"));
            }
        }
    }
    return NULL;
}

/** True when command, which changes a sign-in, did it; else NULL with *refusal set, or with it NULL when memory runs out. */
static cJSON *read_change(const cli_quiet_answer *answer, const char *command, cJSON **refusal) {
    if (answer->exit_code == 0) {
        return cJSON_CreateTrue();
    }
    char *told = told_failure(answer->output);
    cli_quiet_answer failed = *answer;
    failed.errors = told == NULL ? answer->errors : told;
    *refusal = spisor_program_said_failure(&failed, command);
    spisor_memory_release(told);
    return NULL;
}

static cJSON *read_switch(const spisor_program_asked_place *place, const cli_quiet_answer *answer, cJSON **refusal) {
    (void)place;
    return read_change(answer, SWITCH_COMMAND, refusal);
}

static cJSON *read_sign_out(const spisor_program_asked_place *place, const cli_quiet_answer *answer, cJSON **refusal) {
    (void)place;
    return read_change(answer, SIGN_OUT_COMMAND, refusal);
}

static const char *const LIST_WORDS[] = {"auth", "list", "--format", "json", NULL};
static const char *const SWITCH_WORDS[] = {"auth", "switch", NULL};
static const char *const SIGN_OUT_WORDS[] = {"auth", "logout", NULL};

const spisor_program_question OPENCODE_SIGN_INS = {LIST_WORDS, PATIENCE_MILLISECONDS, read_sign_ins, 0, 1};
const spisor_program_question OPENCODE_ACCOUNT_SWITCH = {SWITCH_WORDS, PATIENCE_MILLISECONDS, read_switch, 1, 1};
const spisor_program_question OPENCODE_SIGN_OUT = {SIGN_OUT_WORDS, PATIENCE_MILLISECONDS, read_sign_out, 1, 1};

int can_name_account(const cJSON *sign_in) {
    return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(sign_in, "isStored")) &&
           page_change_can_name(text_of(sign_in, "service")) && page_change_can_name(text_of(sign_in, "account"));
}

cJSON *sign_in_words(const cJSON *sign_in) {
    const char *words[] = {text_of(sign_in, "service"), text_of(sign_in, "account")};
    return cJSON_CreateStringArray(words, 2);
}
