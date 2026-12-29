#include "front_door_provider.h"

#include <string.h>

#include "cli/refusal.h"
#include "opencode.h"
#include "program/service_refusal.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

#define PROVIDER_SETTING "opencode.providerId"

typedef struct reading {
    const shared_pages *pages;
    const runtime_config_definition *config;
    char *provider;
    cJSON **refusal;
} reading;

static const runtime_config_plugin *front_door_of(const runtime_ui_session_answer *session) {
    for (size_t index = 0; index < session->plugin_count; index++) {
        if (strcmp(session->plugins[index].id, FRONT_DOOR_PLUGIN) == 0) {
            return session->plugins[index].config;
        }
    }
    return NULL;
}

static spisor_status read_setting(reading *read, const runtime_config_plugin *front_door, spisor_refusal *why) {
    const runtime_config_get_argument argument = {sizeof argument, PROVIDER_SETTING};
    spisor_value_tree held = SPISOR_INIT(spisor_value_tree);
    spisor_status status = read->config->get(read->config->context, front_door, &argument, &held, why);
    if (status == SPISOR_OK && held.root.kind == SPISOR_VALUE_TEXT) {
        read->provider = spisor_memory_duplicate_text(held.root.text);
        status = read->provider == NULL ? SPISOR_OUT_OF_MEMORY : SPISOR_OK;
    }
    read->config->release_tree(read->config->context, &held);
    return status;
}

/** Has a provider OpenCode could not tell from the model behind it, `<provider>/<model>#<variant>`, be none. */
static void refuse_unnameable(reading *read) {
    const char *message[] = {"the setting " PROVIDER_SETTING " of " FRONT_DOOR_PLUGIN " is ", read->provider,
                             ", and OpenCode can start with no model of a provider with / or # in its name"};
    if (read->provider != NULL && strpbrk(read->provider, "/#") != NULL) {
        *read->refusal = cli_refusal(message, 3, "name it otherwise under `oc loader plugins`");
        spisor_memory_release(read->provider);
        read->provider = NULL;
    }
}

/** Reads the setting of the front door in session; a front door that does not run leaves both answers empty. */
static spisor_status read_from(reading *read, const runtime_ui_session_answer *session, spisor_refusal *why) {
    static const char *const MISSING =
        FRONT_DOOR_PLUGIN " does not run here, which brings the models of your providers into OpenCode";
    static const char *const UNKNOWN = "the setting " PROVIDER_SETTING " of " FRONT_DOOR_PLUGIN " is no text";
    const runtime_config_plugin *front_door = front_door_of(session);
    spisor_status status = front_door == NULL ? SPISOR_OK : read_setting(read, front_door, why);
    if (status == SPISOR_OK && read->provider == NULL) {
        *read->refusal = front_door == NULL ? cli_refusal(&MISSING, 1, "switch it on under `oc loader plugins`")
                                            : cli_refusal(&UNKNOWN, 1, "set it under `oc loader plugins`");
    }
    refuse_unnameable(read);
    return status;
}

static spisor_status read_session(reading *read, const runtime_ui_session_argument *argument, spisor_refusal *why) {
    const runtime_ui_definition *ui = read->pages->ui;
    runtime_ui_session_answer session = SPISOR_INIT(runtime_ui_session_answer);
    spisor_status status = ui->session(ui->context, argument, &session, why);
    if (status == SPISOR_OK) {
        status = read_from(read, &session, why);
    }
    ui->release_session_answer(ui->context, &session);
    return status;
}

static spisor_status read_with(reading *read, const runtime_variable *variables, size_t count, spisor_refusal *why) {
    const runtime_places_definition *service = read->pages->places;
    runtime_places_resolve_argument asked = SPISOR_INIT(runtime_places_resolve_argument);
    runtime_places_answer places = SPISOR_INIT(runtime_places_answer);
    asked.environment = variables;
    asked.environment_count = count;
    spisor_status status = service->resolve(service->context, &asked, &places, why);
    if (status == SPISOR_OK) {
        runtime_ui_session_argument argument = SPISOR_INIT(runtime_ui_session_argument);
        argument.places = &places;
        argument.loader = LOADER_ID;
        argument.environment = variables;
        argument.environment_count = count;
        status = read_session(read, &argument, why);
    }
    service->release_answer(service->context, &places);
    return status;
}

/** @implNote Every service of runtime releases a refusal of any other alike, so the first at hand does it. */
char *front_door_provider(const shared_pages *pages, const runtime_config_definition *config, cJSON **refusal) {
    size_t count = 0;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    reading read = {pages, config, NULL, refusal};
    *refusal = NULL;
    runtime_variable *variables = spisor_program_variables(pages->environment, &count);
    spisor_status status = variables == NULL ? SPISOR_OUT_OF_MEMORY : read_with(&read, variables, count, &why);
    if (status != SPISOR_OK) {
        *refusal = spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    }
    pages->places->release_refusal(pages->places->context, &why);
    spisor_memory_release(variables);
    return read.provider;
}
