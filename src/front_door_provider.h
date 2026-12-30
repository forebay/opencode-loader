#ifndef FRONT_DOOR_PROVIDER_H
#define FRONT_DOOR_PROVIDER_H

#include "runtime/config.h"
#include "shared_pages.h"

/**
 * The id under which OpenCode lists the models of the user's providers, as opencode-proxy is set to, freed. NULL with
 * *refusal set where that plugin does not run or its settings cannot be read, and with it NULL when memory runs out.
 */
char *front_door_provider(const shared_pages *pages, const runtime_config_definition *config, cJSON **refusal);

#endif
