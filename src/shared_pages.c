#include "shared_pages.h"

#include "opencode.h"
#include "program/service_refusal.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

const terminal_program *shared_pages_prepare(void *context, cJSON **refusal) {
    shared_pages *pages = context;
    pages->environment = spisor_program_environment(pages->loader);
    int is_found = (pages->ui = spisor_program_service(pages->loader, "ui", 1, refusal)) != NULL &&
                   (pages->processes = spisor_program_service(pages->loader, "processes.2", 1, refusal)) != NULL &&
                   (pages->places = spisor_program_service(pages->loader, "places", 1, refusal)) != NULL &&
                   (pages->plugin_service = spisor_program_service(pages->loader, "pages.0", 1, refusal)) != NULL &&
                   (pages->provider_service = spisor_program_service(pages->loader, "forebay.pages.0", 1, refusal)) != NULL;
    spisor_program_start_page_table(&pages->table);
    return is_found ? &pages->table.program : NULL;
}

static int open_plugin_pages(shared_pages *pages, runtime_pages_open_argument argument, cJSON **refusal) {
    const runtime_pages_definition *service = pages->plugin_service;
    const terminal_program *program = NULL;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = service->open(service->context, &argument, &pages->plugin_pages, &program, &why);
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    service->release_refusal(service->context, &why);
    return status == SPISOR_OK && spisor_program_add_page_part(&pages->table, (spisor_program_page_part){PLUGIN_PAGES, program});
}

static int open_provider_pages(shared_pages *pages, forebay_pages_open_argument argument, cJSON **refusal) {
    const forebay_pages_definition *service = pages->provider_service;
    const terminal_program *program = NULL;
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = service->open(service->context, &argument, &pages->provider_pages, &program, &why);
    *refusal = status == SPISOR_OK ? NULL : spisor_program_service_refusal(LOADER_COMMAND, status, &why);
    service->release_refusal(service->context, &why);
    return status == SPISOR_OK &&
           spisor_program_add_page_part(&pages->table, (spisor_program_page_part){PROVIDER_PAGES, program});
}

int shared_pages_open(void *context, const terminal_writer *writer, cJSON **refusal) {
    shared_pages *pages = context;
    size_t count = 0;
    runtime_variable *variables = spisor_program_variables(pages->environment, &count);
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
                                                                    .chooser = pages->chooser,
                                                                    .ui = pages->ui,
                                                                    .processes = pages->processes,
                                                                    .places = pages->places},
                                      refusal);
    spisor_memory_release(variables);
    return is_open;
}

void shared_pages_close(void *context, int is_signalled) {
    const shared_pages *pages = context;
    (void)is_signalled;
    if (pages->provider_pages != NULL) {
        pages->provider_service->close(pages->provider_service->context, pages->provider_pages);
    }
    if (pages->plugin_pages != NULL) {
        pages->plugin_service->close(pages->plugin_service->context, pages->plugin_pages);
    }
}
