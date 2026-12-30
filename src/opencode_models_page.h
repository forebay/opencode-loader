#ifndef OPENCODE_MODELS_PAGE_H
#define OPENCODE_MODELS_PAGE_H

/** @file The page `opencode-models`: every model OpenCode offers by itself, one of which it is to start with. */

#include "models_page.h"
#include "page_question.h"
#include "terminal/pages.h"

typedef struct opencode_models_page {
    const terminal_writer *writer;
    terminal_program program;
    spisor_program_asked_place opencode;
    page_question list;
    /** The page that opened this one and sets the model. */
    models_page *models;
} opencode_models_page;

/** Makes page's program; binary, NULL for none, environment and models live until opencode_models_page_end. */
void opencode_models_page_start(opencode_models_page *page, models_page *models, const char *binary, const cJSON *environment);

void opencode_models_page_end(opencode_models_page *page);

#endif
