#include "start_model.h"

#include <string.h>

#define FALLBACK_AGENT "build"

static const char *text_of(const cJSON *object, const char *name) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(object, name));
}

/* The agent. */

static int is_selectable(const cJSON *agent) {
    return cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(agent, "isSelectable"));
}

/** The agent called id a session can start with, any for NULL; NULL for none. */
static const cJSON *selectable_agent(const cJSON *agents, const char *id) {
    const cJSON *agent;
    cJSON_ArrayForEach(agent, agents) {
        if (is_selectable(agent) && (id == NULL || strcmp(text_of(agent, "id"), id) == 0)) {
            return agent;
        }
    }
    return NULL;
}

static const cJSON *starting_agent(const start_choice *choice) {
    const cJSON *configured = choice->agent == NULL ? NULL : selectable_agent(choice->agents, choice->agent);
    const cJSON *fallback = configured != NULL ? configured : selectable_agent(choice->agents, FALLBACK_AGENT);
    return fallback != NULL ? fallback : selectable_agent(choice->agents, NULL);
}

/* The model. */

/** Whether model is on offer, whatever its variant. */
static int is_offered(const start_choice *choice, const char *model) {
    size_t length = strcspn(model, "#");
    const cJSON *offered;
    cJSON_ArrayForEach(offered, choice->offered) {
        if (strncmp(offered->valuestring, model, length) == 0 && offered->valuestring[length] == '\0') {
            return 1;
        }
    }
    return 0;
}

/** Takes model, NULL for none, where nothing is taken yet and it is on offer; the first that is not is gone. */
static void consider(const start_choice *choice, start_model *start, const char *model, const char *agent) {
    if (model == NULL || start->taken != NULL) {
        return;
    }
    if (is_offered(choice, model)) {
        start->taken = model;
    } else if (start->gone == NULL) {
        start->gone = model;
        start->agent = agent;
    }
}

start_model find_start_model(const start_choice *choice) {
    start_model start = {NULL, NULL, NULL};
    const cJSON *agent = starting_agent(choice);
    const cJSON *recent;
    consider(choice, &start, text_of(agent, "model"), text_of(agent, "name"));
    consider(choice, &start, choice->model, NULL);
    cJSON_ArrayForEach(recent, choice->recent) {
        consider(choice, &start, recent->valuestring, NULL);
    }
    if (start.taken == NULL) {
        start.taken = cJSON_GetStringValue(cJSON_GetArrayItem(choice->offered, 0));
    }
    return start;
}
