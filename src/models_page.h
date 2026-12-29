#ifndef MODELS_PAGE_H
#define MODELS_PAGE_H

/** @file The page `models`: the model OpenCode starts with, picked from all the user's providers offer. */

#include "default_model.h"
#include "forebay/pages.h"
#include "page_news.h"
#include "runtime/config.h"
#include "shared_pages.h"
#include "terminal/pages.h"

#define MODELS_PAGE "models"
/** The page that picks from what OpenCode offers by itself (opencode_models_page.h). */
#define OPENCODE_MODELS_PAGE "opencode-models"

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
    /** What the last key came to. */
    page_news news;
    /** Whether it was told since it was left last. */
    int is_open;
} models_page;

/** Makes page's program and chooser; shared, config and home live until models_page_end. */
void models_page_start(models_page *page, const shared_pages *shared, const runtime_config_definition *config,
                       const char *home);

void models_page_end(models_page *page);

/**
 * Those of names, models as OpenCode lists them, that are there by what the user's providers offer now, those of all others
 * included; freed, NULL when memory runs out. *is_settled is 0 while a provider has not said yet what it offers, whose
 * models are left out until then.
 *
 * @implNote opencode-proxy goes on listing in OpenCode what a provider took back.
 */
cJSON *models_page_still_offered(models_page *page, const cJSON *names, int *is_settled);

/**
 * Has OpenCode start with the model it calls name, and the page say where that was not done; 0 when memory runs out.
 */
int models_page_take(models_page *page, const char *name);

#endif
