#include "opencode_answers.h"

#include <string.h>

#include "cli/refusal.h"
#include "opencode.h"
#include "program/command_answer.h"
#include "spisor/allocation.h"

#define SERVICE_COMMAND OPENCODE_BINARY " service status"
#define SESSIONS_COMMAND OPENCODE_BINARY " session list"
#define DELETION_COMMAND OPENCODE_BINARY " session delete"
#define USAGE_COMMAND OPENCODE_BINARY " stats"
#define AGENTS_COMMAND OPENCODE_BINARY " debug agents"
/** OpenCode loads its plugins before it answers, on a slow disk for many seconds. */
#define PATIENCE_MILLISECONDS 60000

static const cJSON *member(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

static const char *text_of(const cJSON *object, const char *name) {
    return cJSON_GetStringValue(member(object, name));
}

static cJSON *unknown_form(const char *command) {
    const char *const said[] = {command, " answered in a form " LOADER_COMMAND " does not know"};
    return cli_refusal(said, 2, "update " LOADER_ID);
}

/** `value`, freed when it is not whole; then NULL, as after memory ran out. */
static cJSON *whole_or_nothing(cJSON *value, int is_whole) {
    if (is_whole) {
        return value;
    }
    cJSON_Delete(value);
    return NULL;
}

/** Adds item, of which every part was made when is_whole, to items; 0, with it freed, when not or when memory runs out. */
static int add_whole(cJSON *items, cJSON *item, int is_whole) {
    if (is_whole && cJSON_AddItemToArray(items, item)) {
        return 1;
    }
    cJSON_Delete(item);
    return 0;
}

/**
 * The items of the JSON array that command answered, each of a form is_known takes and added by add; NULL as `read` of a
 * question.
 */
static cJSON *read_items(const cli_quiet_answer *answer, const char *command, int (*is_known)(const cJSON *item),
                         int (*add)(cJSON *items, const cJSON *item), cJSON **refusal) {
    const cJSON *item;
    cJSON *said = spisor_program_said_json(answer, command, refusal);
    int is_known_form = cJSON_IsArray(said);
    cJSON_ArrayForEach(item, said) {
        is_known_form = is_known_form && is_known(item);
    }
    if (said != NULL && !is_known_form) {
        *refusal = unknown_form(command);
    }
    cJSON *items = is_known_form ? cJSON_CreateArray() : NULL;
    const cJSON *known = is_known_form ? said : NULL;
    int is_whole = items != NULL;
    cJSON_ArrayForEach(item, known) {
        is_whole = is_whole && add(items, item);
    }
    cJSON_Delete(said);
    return whole_or_nothing(items, is_whole);
}

/** Whether text, up to the end of its first line, is the address of a service. */
static int is_address(const char *text) {
    size_t length = strcspn(text, "\r\n");
    int is_web = strncmp(text, "http://", strlen("http://")) == 0 || strncmp(text, "https://", strlen("https://")) == 0;
    return is_web && strcspn(text, " \t") >= length;
}

static cJSON *read_service(const spisor_program_asked_place *place, const cli_quiet_answer *answer, cJSON **refusal) {
    size_t length = strcspn(answer->output, "\r\n");
    (void)place;
    if (answer->exit_code != 0 || length == 0) {
        *refusal = spisor_program_said_failure(answer, SERVICE_COMMAND);
        return NULL;
    }
    if (length == strlen("stopped") && strncmp(answer->output, "stopped", length) == 0) {
        return cJSON_CreateNull();
    }
    if (!is_address(answer->output)) {
        *refusal = unknown_form(SERVICE_COMMAND);
        return NULL;
    }
    char *address = spisor_memory_duplicate_text(answer->output);
    if (address == NULL) {
        return NULL;
    }
    address[length] = '\0';
    cJSON *service = cJSON_CreateString(address);
    spisor_memory_release(address);
    return service;
}

static int is_session(const cJSON *session) {
    return text_of(session, "id") != NULL && cJSON_IsNumber(member(session, "updated"));
}

static int has_id(const cJSON *items, const char *id) {
    const cJSON *item;
    cJSON_ArrayForEach(item, items) {
        if (strcmp(text_of(item, "id"), id) == 0) {
            return 1;
        }
    }
    return 0;
}

/** Adds told once, however often it is told: a page may not have a row twice. */
static int add_session(cJSON *sessions, const cJSON *told) {
    const char *title = text_of(told, "title");
    if (has_id(sessions, text_of(told, "id"))) {
        return 1;
    }
    cJSON *session = cJSON_CreateObject();
    int has_title = title != NULL && title[0] != '\0';
    int is_whole = cJSON_AddStringToObject(session, "id", text_of(told, "id")) != NULL &&
                   (has_title ? cJSON_AddStringToObject(session, "title", title) : cJSON_AddNullToObject(session, "title")) != NULL &&
                   cJSON_AddNumberToObject(session, "updated", member(told, "updated")->valuedouble) != NULL;
    return add_whole(sessions, session, is_whole);
}

static cJSON *read_sessions(const spisor_program_asked_place *place, const cli_quiet_answer *answer, cJSON **refusal) {
    (void)place;
    return read_items(answer, SESSIONS_COMMAND, is_session, add_session, refusal);
}

static cJSON *read_deletion(const spisor_program_asked_place *place, const cli_quiet_answer *answer, cJSON **refusal) {
    (void)place;
    if (answer->exit_code == 0) {
        return cJSON_CreateTrue();
    }
    *refusal = spisor_program_said_failure(answer, DELETION_COMMAND);
    return NULL;
}

/** Adds up every kind of token told, which may stand in groups. */
static double token_sum(const cJSON *tokens) {
    const cJSON *kind;
    double sum = 0;
    cJSON_ArrayForEach(kind, tokens) {
        sum += cJSON_IsNumber(kind) ? kind->valuedouble : 0;
        const cJSON *part;
        cJSON_ArrayForEach(part, kind) {
            sum += cJSON_IsNumber(part) ? part->valuedouble : 0;
        }
    }
    return sum;
}

static cJSON *read_usage(const spisor_program_asked_place *place, const cli_quiet_answer *answer, cJSON **refusal) {
    cJSON *said = spisor_program_said_json(answer, USAGE_COMMAND, refusal);
    const cJSON *sessions = member(said, "sessions");
    const cJSON *cost = member(said, "cost");
    int is_known_form = cJSON_IsNumber(sessions) && cJSON_IsNumber(cost) && cJSON_IsObject(member(said, "tokens"));
    (void)place;
    if (said != NULL && !is_known_form) {
        *refusal = unknown_form(USAGE_COMMAND);
    }
    cJSON *usage = is_known_form ? cJSON_CreateObject() : NULL;
    int is_whole = usage != NULL && cJSON_AddNumberToObject(usage, "sessions", sessions->valuedouble) != NULL &&
                   cJSON_AddNumberToObject(usage, "tokens", token_sum(member(said, "tokens"))) != NULL &&
                   cJSON_AddNumberToObject(usage, "cost", cost->valuedouble) != NULL;
    cJSON_Delete(said);
    return whole_or_nothing(usage, is_whole);
}

static int has_model(const cJSON *agent) {
    const cJSON *model = member(agent, "model");
    return text_of(model, "providerID") != NULL && text_of(model, "id") != NULL;
}

static int is_agent(const cJSON *agent) {
    const cJSON *model = member(agent, "model");
    return text_of(agent, "id") != NULL && (model == NULL || cJSON_IsNull(model) || has_model(agent));
}

/** Adds the model told has of its own to agent, null for none; 0 when memory runs out. */
static int add_own_model(cJSON *agent, const cJSON *told) {
    const cJSON *model = member(told, "model");
    const char *parts[] = {text_of(model, "providerID"), "/", text_of(model, "id")};
    if (!has_model(told)) {
        return cJSON_AddNullToObject(agent, "model") != NULL;
    }
    char *whole_name = spisor_joined_text(parts, 3);
    int is_added = whole_name != NULL && cJSON_AddStringToObject(agent, "model", whole_name) != NULL;
    spisor_memory_release(whole_name);
    return is_added;
}

/** @implNote A hidden one is OpenCode's own helper, which no user picks, and a subagent is only called by another one. */
static int add_agent(cJSON *agents, const cJSON *told) {
    const char *name = text_of(told, "name");
    const char *mode = text_of(told, "mode");
    if (cJSON_IsTrue(member(told, "hidden"))) {
        return 1;
    }
    cJSON *agent = cJSON_CreateObject();
    int is_whole = cJSON_AddStringToObject(agent, "id", text_of(told, "id")) != NULL &&
                   cJSON_AddStringToObject(agent, "name", name == NULL ? text_of(told, "id") : name) != NULL &&
                   add_own_model(agent, told) &&
                   cJSON_AddBoolToObject(agent, "isSelectable", mode == NULL || strcmp(mode, "subagent") != 0) != NULL;
    return add_whole(agents, agent, is_whole);
}

static cJSON *read_agents(const spisor_program_asked_place *place, const cli_quiet_answer *answer, cJSON **refusal) {
    (void)place;
    return read_items(answer, AGENTS_COMMAND, is_agent, add_agent, refusal);
}

static const char *const SERVICE_WORDS[] = {"service", "status", NULL};
static const char *const SESSIONS_WORDS[] = {"session", "list", "--format", "json", NULL};
static const char *const DELETION_WORDS[] = {"session", "delete", NULL};
static const char *const USAGE_WORDS[] = {"stats", "--days", "7", "--json", NULL};
static const char *const AGENTS_WORDS[] = {"debug", "agents", NULL};

const spisor_program_question OPENCODE_SERVICE = {SERVICE_WORDS, PATIENCE_MILLISECONDS, read_service, 0, 0};
const spisor_program_question OPENCODE_SESSIONS = {SESSIONS_WORDS, PATIENCE_MILLISECONDS, read_sessions, 0, 1};
const spisor_program_question OPENCODE_SESSION_DELETION = {DELETION_WORDS, PATIENCE_MILLISECONDS, read_deletion, 1, 1};
const spisor_program_question OPENCODE_USAGE = {USAGE_WORDS, PATIENCE_MILLISECONDS, read_usage, 0, 1};
const spisor_program_question OPENCODE_AGENTS = {AGENTS_WORDS, PATIENCE_MILLISECONDS, read_agents, 0, 1};
