#ifndef SHARED_PAGES_H
#define SHARED_PAGES_H

/** @file The pages every loader shows: those about plugins, which spisor makes, and those about providers, forebay's. */

#include "forebay/pages.h"
#include "program/page_table.h"
#include "program/program.h"
#include "runtime/pages.h"

/** What the names of spisor's pages and of forebay's begin with here. */
#define PLUGIN_PAGES "spisor/"
#define PROVIDER_PAGES "forebay/"

typedef struct shared_pages {
    /** The program whose pages they are, set by who shows them. */
    spisor_program *loader;
    /** Takes the model picked on `pick/<question>`; it lives until close. */
    const forebay_pages_chooser *chooser;
    /** The environment of the program. */
    const cJSON *environment;
    spisor_program_page_table table;
    const runtime_pages_definition *plugin_service;
    const forebay_pages_definition *provider_service;
    runtime_pages_handle *plugin_pages;
    forebay_pages_handle *provider_pages;
    const runtime_ui_definition *ui;
    const runtime_processes_definition *processes;
    const runtime_places_definition *places;
} shared_pages;

/** The calls of spisor_program_shown_pages (program/pages.h), context being a shared_pages. */
const terminal_program *shared_pages_prepare(void *context, cJSON **refusal);
int shared_pages_open(void *context, const terminal_writer *writer, cJSON **refusal);
void shared_pages_close(void *context, int is_signalled);

#endif
