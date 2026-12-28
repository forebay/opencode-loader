#ifndef SHARED_PAGES_H
#define SHARED_PAGES_H

/** @file The pages every loader shows: those about plugins, which spisor makes, and those about providers, forebay's. */

#include "forebay/pages.h"
#include "program/program.h"
#include "runtime/pages.h"

/** What the names of spisor's pages and of forebay's begin with here. */
#define PLUGIN_PAGES "spisor/"
#define PROVIDER_PAGES "forebay/"

typedef struct shared_pages {
    /** What the terminal is opened with; it passes each page on to who makes it, so it stays where it is until then. */
    terminal_program program;
    spisor_program *loader;
    const runtime_pages_definition *plugin_service;
    const forebay_pages_definition *provider_service;
    runtime_pages_handle *plugin_pages;
    forebay_pages_handle *provider_pages;
    const terminal_program *plugins;
    const terminal_program *providers;
    const runtime_ui_definition *ui;
    const runtime_processes_definition *processes;
    const runtime_places_definition *places;
} shared_pages;

/** Finds the services the pages come from, before a terminal is opened; 0 with *refusal set. */
int shared_pages_find(shared_pages *pages, spisor_program *loader, cJSON **refusal);

/** Opens the pages in the terminal of writer; 0 with *refusal set. Either way they are closed with shared_pages_close. */
int shared_pages_open(shared_pages *pages, const terminal_writer *writer, cJSON **refusal);

/** Closes what was opened, before the terminal is closed. */
void shared_pages_close(shared_pages *pages);

#endif
