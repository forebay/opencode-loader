#include "entry.h"

#include <string.h>

#include "cJSON.h"
#include "entry_script.h"
#include "opencode.h"
#include "runtime/src/active_set.h"
#include "runtime/src/boot_stub.h"
#include "runtime/src/host_advice.h"
#include "runtime/src/host_path.h"
#include "spisor/allocation.h"
#include "src/text_builder.h"

/** Adds text, which it frees, to given as name; 0 when text is NULL or memory runs out. */
static int give(cJSON *given, const char *name, char *text) {
    int is_given = text != NULL && cJSON_AddStringToObject(given, name, text) != NULL;
    spisor_memory_release(text);
    return is_given;
}

/** What the script has to know of the install in cache, as JSON, freed with cJSON_free; NULL out of memory. */
static char *given_of(const char *cache) {
    cJSON *given = cJSON_CreateObject();
    int is_whole = given != NULL && give(given, "hint", runtime_active_set_path(cache)) &&
                   cJSON_AddStringToObject(given, "languageHost", FRONT_DOOR_HOST) != NULL &&
                   give(given, "bundles", runtime_joined(cache, "bundles/" FRONT_DOOR_HOST)) &&
                   cJSON_AddStringToObject(given, "loaderId", LOADER_ID) != NULL &&
                   give(given, "boot", runtime_boot_stub_path(cache)) &&
                   give(given, "mendFix", runtime_runnable_mend_fix(cache));
    char *printed = is_whole ? cJSON_PrintUnformatted(given) : NULL;
    cJSON_Delete(given);
    return printed;
}

static char *text_for(const char *cache) {
    char *given = given_of(cache);
    const char *parts[] = {"const GIVEN = ", given, ";\n", ENTRY_SCRIPT};
    char *text = given == NULL ? NULL : spisor_joined_text(parts, 4);
    cJSON_free(given);
    return text;
}

int opencode_make_entry(opencode_entry *entry, const char *home, const char *cache) {
    memset(entry, 0, sizeof *entry);
    entry->folder = runtime_joined(home, OPENCODE_PLUGIN_FOLDER);
    entry->file = entry->folder == NULL ? NULL : runtime_joined(entry->folder, LOADER_ENTRY_FILE);
    entry->text = entry->file == NULL ? NULL : text_for(cache);
    return entry->text != NULL;
}

void opencode_free_entry(opencode_entry *entry) {
    spisor_memory_release(entry->folder);
    spisor_memory_release(entry->file);
    spisor_memory_release(entry->text);
    memset(entry, 0, sizeof *entry);
}
