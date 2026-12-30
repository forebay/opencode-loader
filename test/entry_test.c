#include "install_fixture.h"

#include "entry.h"
#include "hosts_call.h"

/**
 * @file
 * The entry against the one the loader wrote as long as it was a standard.json: the same bytes, but for the constants
 * filled in, which are now read from GIVEN, and for the call that keeps the session, now this loader's own.
 */

#define LOADER "opencode-loader"
#define OLD_CALL "[BOOTED_HOST, \"session\", LOADER_ID, \"--for\""
#define NEW_CALL "[LOADER_ID, \"session\", \"--for\""

static const cJSON *member(const cJSON *object, const char *name) {
    return cJSON_GetObjectItemCaseSensitive(object, name);
}

static cJSON *application_of_standard(void) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *text = (char *)spisor_read_file_reporting(STANDARD_PATH, &length, &outcome);
    cJSON *standard = cJSON_Parse(text);
    cJSON *application = cJSON_DetachItemFromObjectCaseSensitive(standard, "application");
    CHECK(application != NULL);
    cJSON_Delete(standard);
    spisor_memory_release(text);
    return application;
}

static void register_old_loader(const install_base *base, const char *home) {
    cJSON *argument = cJSON_CreateObject();
    cJSON_AddItemToObject(argument, "places", places_of(base));
    cJSON *identity = cJSON_AddObjectToObject(argument, "identity");
    cJSON_AddStringToObject(identity, "id", LOADER);
    cJSON_AddStringToObject(identity, "version", "1.0.0");
    cJSON_AddStringToObject(identity, "home", home);
    cJSON_AddStringToObject(cJSON_AddObjectToObject(identity, "application"), "id", "opencode");
    cJSON_AddFalseToObject(identity, "requiresCommand");
    cJSON_AddArrayToObject(identity, "commands");
    cJSON *provenance = cJSON_AddObjectToObject(argument, "provenance");
    cJSON_AddStringToObject(provenance, "method", "catalog");
    cJSON_AddStringToObject(provenance, "version", "1.0.0");
    cJSON_AddStringToObject(provenance, "location", base->cache);
    cJSON_AddStringToObject(provenance, "os", "linux");
    cJSON_AddStringToObject(provenance, "architecture", "x64");
    cJSON_AddStringToObject(provenance, "installedAt", "2026-11-03T00:00:00.000Z");
    cJSON_AddItemToObject(argument, "environment", environment_of(base));
    catalog_answer answer = hosts_call(HOSTS_REGISTER, argument);
    CHECK(answer.status == SPISOR_OK);
    cJSON_Delete(answer.tree);
}

/** The file an install of the standard.json writes, freed. */
static char *old_entry(const install_base *base, const char *home, const char *file) {
    CHECK(spisor_make_directories(home) == SPISOR_OK);
    register_old_loader(base, home);
    cJSON *argument = cJSON_CreateObject();
    cJSON_AddItemToObject(argument, "places", places_of(base));
    cJSON *loader = cJSON_AddObjectToObject(argument, "loader");
    cJSON_AddStringToObject(loader, "id", LOADER);
    cJSON_AddItemToObject(loader, "application", application_of_standard());
    cJSON_AddStringToObject(loader, "home", home);
    cJSON_AddStringToObject(loader, "language", "typescript");
    catalog_answer answer = install_call(INSTALL_ENTRY, argument);
    CHECK(answer.status == SPISOR_OK && cJSON_IsTrue(member(answer.tree, "written")));
    cJSON_Delete(answer.tree);
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *text = (char *)spisor_read_file_reporting(file, &length, &outcome);
    CHECK(text != NULL);
    return text;
}

/** The value of the line `const <name> = <value>;` of text, NULL without one; *start and *end are the line's bounds. */
static cJSON *constant_in(char *text, const char *name, char **start, char **end) {
    char head[64];
    snprintf(head, sizeof head, "\nconst %s = ", name);
    char *line = strstr(text, head);
    *start = line == NULL ? NULL : line + 1;
    *end = line == NULL ? NULL : strchr(line + 1, '\n') + 1;
    return line == NULL ? NULL : cJSON_ParseWithOpts(line + strlen(head), NULL, 0);
}

/** Puts `replacement` for the bytes from start to end of text, which is freed. */
static char *with_replaced(char *text, const char *start, const char *end, const char *replacement) {
    size_t before = (size_t)(start - text);
    char *made = spisor_memory_allocate(strlen(text) + strlen(replacement) + 1);
    memcpy(made, text, before);
    strcpy(made + before, replacement);
    strcat(made, end);
    spisor_memory_release(text);
    return made;
}

/** Has old read its constant name from GIVEN's member, once both are seen to hold the same value. */
static char *with_given(char *old, const cJSON *given, const char *name, const char *member_name) {
    char *start = NULL;
    char *end = NULL;
    char line[128];
    cJSON *value = constant_in(old, name, &start, &end);
    check_text(cJSON_GetStringValue(member(given, member_name)), cJSON_GetStringValue(value), name);
    cJSON_Delete(value);
    snprintf(line, sizeof line, "const %s = GIVEN.%s;\n", name, member_name);
    return start == NULL ? old : with_replaced(old, start, end, line);
}

static char *with_new_call(char *old) {
    char *start = NULL;
    char *end = NULL;
    cJSON *host = constant_in(old, "BOOTED_HOST", &start, &end);
    check_text(cJSON_GetStringValue(host), "spisor-host", "the program that kept the session");
    cJSON_Delete(host);
    old = start == NULL ? old : with_replaced(old, start, end, "");
    char *call = strstr(old, OLD_CALL);
    CHECK(call != NULL);
    return call == NULL ? old : with_replaced(old, call, call + strlen(OLD_CALL), NEW_CALL);
}

static void the_file_is_the_one_of_before_but_for_its_head_and_one_call(void) {
    static const char *const CONSTANTS[][2] = {{"HINT", "hint"},           {"LANGUAGE_HOST", "languageHost"},
                                               {"BUNDLES", "bundles"},     {"LOADER_ID", "loaderId"},
                                               {"BOOT", "boot"},           {"REINSTALL_FIX", "mendFix"}};
    static const char HEAD[] = "const GIVEN = ";
    install_base base;
    opencode_entry entry;
    start_install_base(&base, "entry", "of-before");
    char *home = runtime_joined(base.user, ".config/opencode");
    char *folder = runtime_joined(home, "plugins");
    char *file = runtime_joined(folder, "spisor-opencode-loader.js");
    char *old = old_entry(&base, home, file);
    CHECK(opencode_make_entry(&entry, home, base.cache));
    check_text(entry.folder, folder, "the folder of the entry");
    check_text(entry.file, file, "the file of the entry");
    const char *end = entry.text == NULL ? NULL : strchr(entry.text, '\n');
    CHECK(end != NULL && strncmp(entry.text, HEAD, strlen(HEAD)) == 0 && end[-1] == ';');
    if (end != NULL && old != NULL) {
        cJSON *given = cJSON_Parse(entry.text + strlen(HEAD));
        CHECK(cJSON_GetArraySize(given) == (int)(sizeof CONSTANTS / sizeof *CONSTANTS));
        for (size_t index = 0; index < sizeof CONSTANTS / sizeof *CONSTANTS; index++) {
            old = with_given(old, given, CONSTANTS[index][0], CONSTANTS[index][1]);
        }
        old = with_new_call(old);
        CHECK(strcmp(end + 1, old) == 0);
        cJSON_Delete(given);
    }
    opencode_free_entry(&entry);
    spisor_memory_release(old);
    spisor_memory_release(file);
    spisor_memory_release(folder);
    spisor_memory_release(home);
    finish_install_base(&base);
}

int main(void) {
    the_file_is_the_one_of_before_but_for_its_head_and_one_call();
    return check_summary("entry_test");
}
