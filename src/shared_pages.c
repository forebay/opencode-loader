#include "shared_pages.h"

#include <string.h>

#include "opencode.h"
#include "service_refusal.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

/** Who makes page, NULL for a name none of them gave. */
static const terminal_program *maker_of(const shared_pages *pages, const char *page) {
    int is_plugin_page = strncmp(page, PLUGIN_PAGES, strlen(PLUGIN_PAGES)) == 0;
    int is_provider_page = strncmp(page, PROVIDER_PAGES, strlen(PROVIDER_PAGES)) == 0;
    return is_plugin_page ? pages->plugins : is_provider_page ? pages->providers : NULL;
}

static spisor_status tell(void *context, const char *page) {
    const terminal_program *maker = maker_of(context, page);
    return maker == NULL ? SPISOR_MALFORMED : maker->tell(maker->context, page);
}

static spisor_status chosen(void *context, const char *page, const char *row, const char *key) {
    const terminal_program *maker = maker_of(context, page);
    return maker == NULL ? SPISOR_MALFORMED : maker->chosen(maker->context, page, row, key);
}

static spisor_status filled(void *context, const char *page, const char *field, const char *value) {
    const terminal_program *maker = maker_of(context, page);
    return maker == NULL ? SPISOR_MALFORMED : maker->filled(maker->context, page, field, value);
}

static spisor_status left(void *context, const char *page) {
    const terminal_program *maker = maker_of(context, page);
    return maker == NULL ? SPISOR_MALFORMED : maker->left(maker->context, page);
}

static spisor_status draw(void *context, const char *page, const char *area, uint32_t columns, uint32_t lines) {
    const terminal_program *maker = maker_of(context, page);
    return maker == NULL ? SPISOR_MALFORMED : maker->draw(maker->context, page, area, columns, lines);
}

int shared_pages_find(shared_pages *pages, spisor_program *loader, cJSON **refusal) {
    memset(pages, 0, sizeof *pages);
    pages->program = (terminal_program){(uint32_t)sizeof pages->program, pages, tell, chosen, filled, left, draw};
    pages->loader = loader;
    return (pages->ui = spisor_program_service(loader, "ui", 1, refusal)) != NULL &&
           (pages->processes = spisor_program_service(loader, "processes", 2, refusal)) != NULL &&
           (pages->places = spisor_program_service(loader, "places", 1, refusal)) != NULL &&
           (pages->plugin_service = spisor_program_service(loader, "pages.0", 1, refusal)) != NULL &&
           (pages->provider_service = spisor_program_service(loader, "forebay.pages.0", 1, refusal)) != NULL;
}

static int open_plugin_pages(shared_pages *pages, runtime_pages_open_argument argument, cJSON **refusal) {
    const runtime_pages_definition *service = pages->plugin_service;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = service->open(service->context, &argument, &pages->plugin_pages, &pages->plugins, &why);
    *refusal = status == SPISOR_OK ? NULL : service_refusal(status, &why);
    service->release_refusal(service->context, &why);
    return status == SPISOR_OK;
}

static int open_provider_pages(shared_pages *pages, forebay_pages_open_argument argument, cJSON **refusal) {
    const forebay_pages_definition *service = pages->provider_service;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = service->open(service->context, &argument, &pages->provider_pages, &pages->providers, &why);
    *refusal = status == SPISOR_OK ? NULL : service_refusal(status, &why);
    service->release_refusal(service->context, &why);
    return status == SPISOR_OK;
}

int shared_pages_open(shared_pages *pages, const terminal_writer *writer, cJSON **refusal) {
    size_t count = 0;
    runtime_variable *variables = spisor_program_variables(spisor_program_environment(pages->loader), &count);
    int is_open = variables != NULL &&
                  open_plugin_pages(pages,
                                    (runtime_pages_open_argument){.size = sizeof(runtime_pages_open_argument),
                                                                  .writer = writer,
                                                                  .prefix = PLUGIN_PAGES,
                                                                  .environment = variables,
                                                                  .environment_count = count,
                                                                  .host_id = LOADER_ID},
                                    refusal) &&
                  open_provider_pages(pages,
                                      (forebay_pages_open_argument){.size = sizeof(forebay_pages_open_argument),
                                                                    .writer = writer,
                                                                    .prefix = PROVIDER_PAGES,
                                                                    .environment = variables,
                                                                    .environment_count = count,
                                                                    .host_id = LOADER_ID,
                                                                    .plugin_pages = PLUGIN_PAGES,
                                                                    .ui = pages->ui,
                                                                    .processes = pages->processes,
                                                                    .places = pages->places},
                                      refusal);
    spisor_memory_release(variables);
    return is_open;
}

void shared_pages_close(shared_pages *pages) {
    if (pages->provider_pages != NULL) {
        pages->provider_service->close(pages->provider_service->context, pages->provider_pages);
    }
    if (pages->plugin_pages != NULL) {
        pages->plugin_service->close(pages->plugin_service->context, pages->plugin_pages);
    }
}
