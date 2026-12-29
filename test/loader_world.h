#ifndef LOADER_WORLD_H
#define LOADER_WORLD_H

#include "host_fixture.h"
#include "old_starter.h"

/**
 * @file
 * A world whose catalog offers this loader as the program it is, with the real runtime. OpenCode is a program of the kit
 * that writes down how it was called and ends.
 */

#define LOADER "opencode-loader"
#define FRONT_DOOR "opencode-proxy"
#define NATIVE_VERSION "2.0.0"

static inline char *whole_text(const char *path) {
    size_t length = 0;
    spisor_read_outcome outcome = SPISOR_READ_FAILED;
    char *text = (char *)spisor_read_file_reporting(path, &length, &outcome);
    CHECK(text != NULL);
    return text;
}

/** What the loader's own host.json says beside its id, version and label, as the fixture takes it: without braces. */
static inline char *manifest_members(void) {
    static const char *const NAMED[] = {"id", "version", "label"};
    char *text = whole_text(LOADER_MANIFEST_PATH);
    cJSON *manifest = cJSON_Parse(text);
    check_text(runtime_json_text(manifest, "id"), LOADER, "the id");
    check_text(runtime_json_text(manifest, "version"), NATIVE_VERSION, "the version");
    for (size_t index = 0; index < sizeof NAMED / sizeof *NAMED; index++) {
        cJSON_DeleteItemFromObjectCaseSensitive(manifest, NAMED[index]);
    }
    char *printed = cJSON_PrintUnformatted(manifest);
    char *members = copy_text(printed + 1);
    members[strlen(members) - 1] = 0;
    cJSON_free(printed);
    cJSON_Delete(manifest);
    spisor_memory_release(text);
    return members;
}

static inline void list_loader_program(install_base *base, const char *version, const char *program_path) {
    char core[256];
    char *members = manifest_members();
    snprintf(core, sizeof core, "%s/%s", runtime_platform_key(), WEIVEL_CORE_NAME);
    list_native_program(base, LOADER, version, "OpenCode", program_path, members);
    list_platform_copy(base, cJSON_GetObjectItemCaseSensitive(base->items, LOADER), LOADER, version, core,
                       WEIVEL_CORE_PATH);
    spisor_memory_release(members);
}

/** Lists the library built at path, called name, beside its declaration. */
static inline void list_built_library(install_base *base, const char *id, const char *declaration_path, const char *path,
                                      const char *name) {
    char *declaration = whole_text(declaration_path);
    cJSON *item = catalog_item(base, id, "library", NULL, "1.0.0");
    list_file(base, item, id, "1.0.0", "library.json", declaration, 1);
    list_platform_copy(base, item, id, "1.0.0", name, path);
    spisor_memory_release(declaration);
}

/** The library that draws, as a build knows it. */
typedef struct drawing_library {
    const char *declaration;
    const char *path;
    const char *name;
} drawing_library;

static const drawing_library STAND_IN_TERMINAL = {STAND_IN_TERMINAL_DECLARATION_PATH, STAND_IN_TERMINAL_PATH,
                                                  STAND_IN_TERMINAL_NAME};

static inline void list_libraries(install_base *base, const drawing_library *drawing) {
    list_built_library(base, "runtime", RUNTIME_DECLARATION_PATH, RUNTIME_PATH, RUNTIME_BINARY_NAME);
    list_built_library(base, "forebay-library", FOREBAY_LIBRARY_DECLARATION_PATH, FOREBAY_LIBRARY_PATH, FOREBAY_LIBRARY_NAME);
    list_built_library(base, "terminal-pages", drawing->declaration, drawing->path, drawing->name);
}

static inline void start_opencode_world_drawn_by(host_world *world, const char *suite, const char *label,
                                                 const char *program_path, const drawing_library *drawing) {
    start_world_at(world, suite, label);
    expect_scratch_places(world);
    list_native_spisor_host(&world->base, "1.0.0");
    list_libraries(&world->base, drawing);
    list_language_host(&world->base, "fixture-one", "native", "1.0.0",
                       "{\"entry\": \"program\", \"runtime\": \"native\"}");
    list_plugin(&world->base, FRONT_DOOR, "1.0.0", "fixture-one");
    list_loader_program(&world->base, NATIVE_VERSION, program_path);
    write_catalog(&world->base);
}

static inline void start_opencode_world(host_world *world, const char *suite, const char *label,
                                        const char *program_path) {
    start_opencode_world_drawn_by(world, suite, label, program_path, &STAND_IN_TERMINAL);
}

static inline void put_opencode(const host_world *world) {
    char *path = runtime_joined(world->bin, "opencode" EXECUTABLE_ENDING);
    copy_file(TOLD_APPLICATION_PATH, path);
    spisor_memory_release(path);
}

/** Expects an install with the loader to end with code, saying said when that is not NULL. */
static inline void expect_install(host_world *world, int code, const char *said, const char *label) {
    char *index = index_path_of(&world->base);
    const char *arguments[] = {"install", "--catalog", index, "--host", LOADER, NULL};
    program run;
    int answered = world_run(world, &run, arguments, NULL);
    if (answered != code || (said != NULL && strstr(run.err, said) == NULL)) {
        fprintf(stderr, "%s: install answered %d, expected %d and \"%s\":\n%s\n%s\n", label, answered, code,
                said == NULL ? "" : said, run.out, run.err);
        check_failures++;
    }
    program_free(&run);
    spisor_memory_release(index);
}

#endif
