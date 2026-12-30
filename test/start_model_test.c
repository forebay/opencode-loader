#include "start_model.h"

#include <stdio.h>

#include "check.h"

/** @file Which model a new session begins with, and which one that was wanted is gone. */

#define AGENT(id, name, model, is_selectable) \
    "{\"id\": \"" id "\", \"name\": \"" name "\", \"model\": " model ", \"isSelectable\": " is_selectable "}"
#define AGENTS "[" AGENT("asker", "Asker", "\"cloud/ask\"", "true") ", " AGENT("build", "Build", "\"cloud/own\"", "true") ", "           \
               AGENT("helper", "Helper", "\"cloud/help\"", "false") ", " AGENT("plain", "Plain", "null", "true") "]"

/** Expects gone, of agent, and taken, each NULL for none, from texts of JSON and names. */
static void expect(const char *label, const char *agents, const char *agent, const char *model, const char *recent,
                   const char *offered, start_model expected) {
    cJSON *told[] = {cJSON_Parse(agents), cJSON_Parse(recent), cJSON_Parse(offered)};
    start_model found = find_start_model(&(start_choice){told[0], agent, model, told[1], told[2]});
    check_text(found.gone == NULL ? "" : found.gone, expected.gone == NULL ? "" : expected.gone, label);
    check_text(found.agent == NULL ? "" : found.agent, expected.agent == NULL ? "" : expected.agent, label);
    check_text(found.taken == NULL ? "" : found.taken, expected.taken == NULL ? "" : expected.taken, label);
    for (size_t index = 0; index < 3; index++) {
        cJSON_Delete(told[index]);
    }
}

int main(void) {
    static const char ALL[] = "[\"cloud/first\", \"cloud/own\", \"cloud/ask\", \"cloud/set\", \"cloud/last\", \"cloud/older\"]";
    static const char RECENT[] = "[\"cloud/last\", \"cloud/older\"]";
    expect("the agent's own", AGENTS, NULL, "cloud/set", RECENT, ALL, (start_model){NULL, NULL, "cloud/own"});
    expect("that of the agent the settings name", AGENTS, "asker", "cloud/set", RECENT, ALL, (start_model){NULL, NULL, "cloud/ask"});
    expect("an agent nobody can start with", AGENTS, "helper", NULL, RECENT, ALL, (start_model){NULL, NULL, "cloud/own"});
    expect("an agent that is not there", AGENTS, "nobody", NULL, RECENT, ALL, (start_model){NULL, NULL, "cloud/own"});
    expect("an agent without a model", AGENTS, "plain", "cloud/set#high", RECENT, ALL, (start_model){NULL, NULL, "cloud/set#high"});
    expect("neither agents nor settings", NULL, NULL, NULL, RECENT, ALL, (start_model){NULL, NULL, "cloud/last"});
    expect("nothing named", NULL, NULL, NULL, NULL, ALL, (start_model){NULL, NULL, "cloud/first"});
    expect("the agent's own is gone", AGENTS, NULL, "cloud/set", RECENT, "[\"cloud/set\"]", (start_model){"cloud/own", "Build", "cloud/set"});
    expect("the set one is gone", NULL, NULL, "cloud/set", RECENT, "[\"cloud/first\", \"cloud/older\", \"cloud/settled\"]",
           (start_model){"cloud/set", NULL, "cloud/older"});
    expect("the last one is gone", NULL, NULL, NULL, RECENT, "[\"cloud/first\"]", (start_model){"cloud/last", NULL, "cloud/first"});
    expect("nothing is on offer", NULL, NULL, "cloud/set", NULL, "[]", (start_model){"cloud/set", NULL, NULL});
    return check_summary("start_model_test");
}
