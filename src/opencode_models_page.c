#include "opencode_models_page.h"

#include <string.h>

#include "opencode_models.h"
#include "page_news.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

#define CHOOSE_KEY "enter"
#define AGAIN_KEY "r"

/** Whether name is a model of the provider that before, NULL for none, is one of. */
static int has_same_provider(const char *name, const char *before) {
    size_t length = strcspn(name, "/") + 1;
    return before != NULL && strncmp(name, before, length) == 0;
}

/** Tells the provider of name and that its models follow; 0 when memory runs out. */
static int tell_provider(const terminal_writer *writer, const char *name) {
    terminal_column column = SPISOR_INIT(terminal_column);
    char *provider = spisor_memory_duplicate_text(name);
    if (provider == NULL) {
        return 0;
    }
    provider[strcspn(provider, "/")] = '\0';
    writer->heading(writer->context, provider);
    column.label = "Model";
    writer->column(writer->context, &column);
    spisor_memory_release(provider);
    return 1;
}

static void tell_model(const terminal_writer *writer, const char *name) {
    static const terminal_key CHOOSE = {CHOOSE_KEY, "start with this one"};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = name;
    row.label = strchr(name, '/') + 1;
    row.keys = &CHOOSE;
    row.key_count = 1;
    writer->row(writer->context, &row);
}

static int tell_models(const terminal_writer *writer, const cJSON *names) {
    const cJSON *name;
    const char *before = NULL;
    if (cJSON_GetArraySize(names) == 0) {
        writer->text(writer->context, "OpenCode offers no model here. Sign in to a service first.", TERMINAL_ROLE_TEXT_MUTED);
        return 1;
    }
    writer->search(writer->context, "Search the models");
    cJSON_ArrayForEach(name, names) {
        if (!has_same_provider(name->valuestring, before) && !tell_provider(writer, name->valuestring)) {
            return 0;
        }
        tell_model(writer, name->valuestring);
        before = name->valuestring;
    }
    return 1;
}

static int tell_known(const terminal_writer *writer, const spisor_program_answer *known) {
    const cJSON *names = page_question_value(known);
    if (known->state == SPISOR_PROGRAM_ASKING_FAILED) {
        tell_refusal(writer, known->refusal, TERMINAL_ROLE_DANGER_TEXT);
    } else if (names == NULL) {
        writer->text(writer->context, "Asking OpenCode, which starts its background service for this.", TERMINAL_ROLE_TEXT_MUTED);
    }
    return names == NULL || tell_models(writer, names);
}

static spisor_status tell(void *context, const char *name) {
    opencode_models_page *page = context;
    spisor_program_answer known;
    if (strcmp(name, OPENCODE_MODELS_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    page->writer->title(page->writer->context, "Models OpenCode offers", "");
    if (page->opencode.binary == NULL) {
        page->writer->text(page->writer->context,
                           "OpenCode's command line was not found, and it alone knows them. Install it, and open a new terminal.",
                           TERMINAL_ROLE_WARNING_TEXT);
        return SPISOR_OK;
    }
    page->writer->key(page->writer->context, AGAIN_KEY, "look again");
    if (!page_question_bring(&page->list, &page->opencode, &OPENCODE_MODELS, &known)) {
        return SPISOR_OUT_OF_MEMORY;
    }
    int is_whole = tell_known(page->writer, &known);
    spisor_program_free_answer(&known);
    return is_whole ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

static spisor_status chosen(void *context, const char *name, const char *row, const char *key) {
    opencode_models_page *page = context;
    if (strcmp(name, OPENCODE_MODELS_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    if (strcmp(key, AGAIN_KEY) == 0) {
        page_question_again(&page->list);
    } else if (strcmp(key, CHOOSE_KEY) == 0) {
        return models_page_take(page->models, row) ? page->writer->back(page->writer->context) : SPISOR_OUT_OF_MEMORY;
    }
    return SPISOR_OK;
}

static spisor_status filled(void *context, const char *name, const char *field, const char *value) {
    (void)context, (void)name, (void)field, (void)value;
    return SPISOR_MALFORMED;
}

static spisor_status left(void *context, const char *name) {
    opencode_models_page *page = context;
    (void)name;
    page_question_leave(&page->list);
    return SPISOR_OK;
}

static spisor_status draw(void *context, const char *name, const char *area, uint32_t columns, uint32_t lines) {
    (void)context, (void)name, (void)area, (void)columns, (void)lines;
    return SPISOR_OK;
}

static void take_answer(void *context) {
    const opencode_models_page *page = context;
    page->writer->changed(page->writer->context);
}

void opencode_models_page_start(opencode_models_page *page, models_page *models, const char *binary, const cJSON *environment) {
    memset(page, 0, sizeof *page);
    page->models = models;
    page->opencode = (spisor_program_asked_place){binary, environment, NULL, page, take_answer};
    page->program = (terminal_program){(uint32_t)sizeof page->program, page, tell, chosen, filled, left, draw};
}

void opencode_models_page_end(opencode_models_page *page) {
    page_question_end(&page->list);
}
