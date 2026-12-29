#ifndef MODELS_PAGE_H
#define MODELS_PAGE_H

/** @file The page `models`: the model OpenCode starts with, picked from all the user's providers offer. */

#include "default_model.h"
#include "forebay/pages.h"
#include "runtime/config.h"
#include "shared_pages.h"
#include "terminal/pages.h"

#define MODELS_PAGE "models"

typedef struct models_page {
    /** The pages it stands among, whose services and providers it asks. */
    const shared_pages *shared;
    const runtime_config_definition *config;
    /** OpenCode's folder. */
    const char *home;
    const terminal_writer *writer;
    terminal_program program;
    /** What `pick/` tells of a picked model. */
    forebay_pages_chooser chooser;
    /** The model the user was shown last. */
    default_model shown;
    /** The provider OpenCode lists the picked models under, NULL while it is not known, and why it cannot be. */
    char *provider;
    cJSON *provider_refusal;
    /** What the last key came to, NULL for nothing to say, and its terminal_role. */
    char *news;
    uint32_t news_role;
    /** Whether it was told since it was left last. */
    int is_open;
} models_page;

/** Makes page's program and chooser; shared, config and home live until models_page_end. */
void models_page_start(models_page *page, const shared_pages *shared, const runtime_config_definition *config,
                       const char *home);

void models_page_end(models_page *page);

#endif
