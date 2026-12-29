#ifndef RECENT_MODELS_H
#define RECENT_MODELS_H

#include "cJSON.h"

/**
 * The models OpenCode's window used last, as `<provider>/<model>`, the last one first; freed, NULL when memory runs out.
 *
 * @implNote OpenCode 2.5.1 and 2.6.7 keep them in `model.json` of their state folder, and go on without them where it
 * cannot be read. So does this.
 */
cJSON *recent_models(const cJSON *environment);

#endif
