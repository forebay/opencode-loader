#include "layers.h"

#include <string.h>

#include "opencode.h"
#include "spisor/definition.h"

spisor_program_layers_outcome opencode_open_layers(spisor_program *program, int is_kept, const runtime_layers_caller *caller,
                                                   opencode_layers **layers, cJSON **refusal) {
    const spisor_program_layers_launch launch = {LOADER_ID, LOADER_COMMAND, spisor_program_environment(program), is_kept};
    return spisor_program_layers_open(program, &launch, caller, layers, refusal);
}

void opencode_hold_layers_for(opencode_layers *layers, double process) {
    spisor_program_layers_hold_for(layers, (int64_t)process);
}

static cJSON *runs_of(const runtime_layers_look_answer *looked) {
    cJSON *runs = cJSON_CreateObject();
    int is_whole = runs != NULL;
    for (size_t index = 0; is_whole && index < looked->layer_count; index++) {
        is_whole = cJSON_AddNumberToObject(runs, looked->layers[index].language, looked->layers[index].run) != NULL;
    }
    if (!is_whole) {
        cJSON_Delete(runs);
        return NULL;
    }
    return runs;
}

cJSON *opencode_look_at_layers(opencode_layers *layers) {
    runtime_layers_look_answer looked = SPISOR_INIT(runtime_layers_look_answer);
    cJSON *runs = spisor_program_layers_look(layers, &looked) ? runs_of(&looked) : NULL;
    spisor_program_layers_release_look(layers, &looked);
    return runs;
}

static opencode_front_door front_door_among(const runtime_layers_look_answer *looked) {
    for (size_t index = 0; index < looked->plugin_count; index++) {
        const runtime_layers_plugin *plugin = &looked->plugins[index];
        if (strcmp(plugin->id, FRONT_DOOR_PLUGIN) == 0) {
            return plugin->standing == RUNTIME_LAYERS_NOT_INSTALLED ? OPENCODE_FRONT_DOOR_NOT_INSTALLED : OPENCODE_FRONT_DOOR_ON;
        }
    }
    return OPENCODE_FRONT_DOOR_OFF;
}

opencode_front_door opencode_look_for_front_door(opencode_layers *layers) {
    runtime_layers_look_answer looked = SPISOR_INIT(runtime_layers_look_answer);
    int is_known = spisor_program_layers_look(layers, &looked);
    opencode_front_door found = is_known ? front_door_among(&looked) : OPENCODE_FRONT_DOOR_UNKNOWN;
    spisor_program_layers_release_look(layers, &looked);
    return found;
}

void opencode_close_layers(opencode_layers *layers) {
    spisor_program_layers_close(layers);
}
