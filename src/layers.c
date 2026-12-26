#include "layers.h"

#include "cli/refusal.h"
#include "opencode.h"

int opencode_open_layers(spisor_program *program, opencode_stop_question asks_to_stop, void *context,
                         opencode_layers **layers, cJSON **refusal) {
    static const char *const MISSING = LOADER_ID " cannot run the providers beside OpenCode yet";
    (void)program;
    (void)asks_to_stop;
    (void)context;
    *layers = NULL;
    *refusal = cli_refusal(&MISSING, 1, "use a provider that runs inside OpenCode until a newer version of the loader can");
    return 0;
}

void opencode_hold_layers_for(opencode_layers *layers, double process) {
    (void)layers;
    (void)process;
}

cJSON *opencode_look_at_layers(opencode_layers *layers) {
    (void)layers;
    return NULL;
}

void opencode_close_layers(opencode_layers *layers) {
    (void)layers;
}
