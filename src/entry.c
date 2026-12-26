#include "entry.h"

#include <string.h>

#include "cJSON.h"
#include "entry_script.h"
#include "folder_path.h"
#include "opencode.h"
#include "program/cache_files.h"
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
    int is_whole = given != NULL && give(given, "hint", spisor_program_set_file(cache)) &&
                   cJSON_AddStringToObject(given, "languageHost", FRONT_DOOR_HOST) != NULL &&
                   give(given, "bundles", path_in(cache, "bundles/" FRONT_DOOR_HOST)) &&
                   cJSON_AddStringToObject(given, "loaderId", LOADER_ID) != NULL &&
                   give(given, "boot", spisor_program_starter(cache)) &&
                   give(given, "mendFix", spisor_program_mend_fix(cache));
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
    entry->folder = path_in(home, OPENCODE_PLUGIN_FOLDER);
    entry->file = entry->folder == NULL ? NULL : path_in(entry->folder, LOADER_ENTRY_FILE);
    entry->text = entry->file == NULL ? NULL : text_for(cache);
    return entry->text != NULL;
}

void opencode_free_entry(opencode_entry *entry) {
    spisor_memory_release(entry->folder);
    spisor_memory_release(entry->file);
    spisor_memory_release(entry->text);
    memset(entry, 0, sizeof *entry);
}
