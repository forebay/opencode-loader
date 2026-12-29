#include "models_page.h"

#include <string.h>

#include "cli/refusal.h"
#include "front_door_provider.h"
#include "page_news.h"
#include "spisor/allocation.h"
#include "spisor/definition.h"

#define DEFAULT_ROW "default"
#define DEFAULT_QUESTION "default"
#define AGAIN_ROW "again"
#define CHOOSE_KEY "enter"
#define CLEAR_KEY "d"
#define AGAIN_KEY "r"
#define OPENCODE_KEY "o"
#define VARIANT_MARK '#'

/* How the model stands. */

typedef struct standing {
    const char *text;
    uint32_t role;
} standing;

/** The id of the model of the user's providers that name is, as OpenCode has it; NULL for a model of another provider. */
static const char *own_model(const models_page *page, const char *name) {
    size_t length = page->provider == NULL ? 0 : strlen(page->provider);
    int is_own = length > 0 && strncmp(name, page->provider, length) == 0 && name[length] == '/';
    return is_own ? name + length + 1 : NULL;
}

/** @implNote opencode-proxy lists a model by its own id where one provider alone offers it, and takes the full id too. */
static const forebay_pages_model *offered_model(const forebay_pages_offers_answer *offers, const char *id) {
    for (size_t at = 0; at < offers->provider_count; at++) {
        for (size_t index = 0; index < offers->providers[at].model_count; index++) {
            const forebay_pages_model *model = &offers->providers[at].models[index];
            if (strcmp(model->id, id) == 0 || strcmp(model->model, id) == 0) {
                return model;
            }
        }
    }
    return NULL;
}

static int have_all_said(const forebay_pages_offers_answer *offers) {
    for (size_t at = 0; at < offers->provider_count; at++) {
        if (!offers->providers[at].has_said) {
            return 0;
        }
    }
    return offers->is_read != 0;
}

/** How the model called name stands by offers, whose texts the answer borrows. */
static standing standing_of(const models_page *page, const char *name, const forebay_pages_offers_answer *offers) {
    const char *id = name == NULL ? NULL : own_model(page, name);
    const forebay_pages_model *model = id == NULL ? NULL : offered_model(offers, id);
    if (id == NULL) {
        return (standing){name == NULL ? "" : "not of your providers here", TERMINAL_ROLE_TEXT_MUTED};
    }
    if (model != NULL) {
        return (standing){model->name, TERMINAL_ROLE_TEXT};
    }
    return have_all_said(offers) ? (standing){"not offered any more", TERMINAL_ROLE_WARNING_TEXT}
                                 : (standing){"asking", TERMINAL_ROLE_TEXT_MUTED};
}

/* The page. */

static void tell_columns(const terminal_writer *writer) {
    static const char *const LABELS[] = {"", "Model", "How it stands"};
    for (size_t index = 0; index < sizeof LABELS / sizeof *LABELS; index++) {
        terminal_column column = SPISOR_INIT(terminal_column);
        column.label = LABELS[index];
        writer->column(writer->context, &column);
    }
}

static void tell_model(const models_page *page, const forebay_pages_offers_answer *offers) {
    static const terminal_key KEYS[] = {{CHOOSE_KEY, "choose from your providers"},
                                        {OPENCODE_KEY, "choose from OpenCode's"},
                                        {CLEAR_KEY, "let OpenCode decide"}};
    const char *name = page->shown.name;
    standing stands = standing_of(page, name, offers);
    const terminal_cell cells[] = {{name == NULL ? "OpenCode decides" : name, TERMINAL_ROLE_TEXT},
                                   {stands.text, stands.role}};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = DEFAULT_ROW;
    row.label = "OpenCode starts with";
    row.cells = cells;
    row.cell_count = 2;
    row.about = "A project's own opencode.json may name another one.";
    row.keys = KEYS;
    row.key_count = name == NULL ? 2 : 3;
    tell_columns(page->writer);
    page->writer->row(page->writer->context, &row);
}

/** Tells the model by what is on offer; the status of asking for that. */
static spisor_status tell_with_offers(const models_page *page) {
    const forebay_pages_definition *providers = page->shared->provider_service;
    forebay_pages_offers_answer offers = SPISOR_INIT(forebay_pages_offers_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    spisor_status status = providers->offers(providers->context, page->shared->provider_pages, &offers, &why);
    if (status == SPISOR_OK) {
        tell_model(page, &offers);
    }
    providers->release_offers_answer(providers->context, &offers);
    providers->release_refusal(providers->context, &why);
    return status;
}

static void tell_unreadable(const models_page *page, const cJSON *refusal) {
    static const terminal_key KEY = {CHOOSE_KEY, "read again"};
    terminal_row row = SPISOR_INIT(terminal_row);
    tell_refusal(page->writer, refusal, TERMINAL_ROLE_DANGER_TEXT);
    tell_columns(page->writer);
    row.id = AGAIN_ROW;
    row.label = "Read it again";
    row.keys = &KEY;
    row.key_count = 1;
    page->writer->row(page->writer->context, &row);
}

static void forget_provider(models_page *page) {
    spisor_memory_release(page->provider);
    cJSON_Delete(page->provider_refusal);
    page->provider = NULL;
    page->provider_refusal = NULL;
}

/** Reads the provider's id where a page of the plugins may have changed it; 0 when memory runs out. */
static int bring_provider(models_page *page) {
    const spisor_program_page_part *shown = page->shared->table.shown;
    int is_back_from_others = shown != NULL && shown->program != &page->program;
    if (page->provider != NULL && !is_back_from_others) {
        return 1;
    }
    forget_provider(page);
    page->provider = front_door_provider(page->shared, page->config, &page->provider_refusal);
    return page->provider != NULL || page->provider_refusal != NULL;
}

/** Adds the names that are there by offers to kept; 0 when memory runs out. */
static int keep_offered(const models_page *page, const cJSON *names, const forebay_pages_offers_answer *offers, cJSON *kept,
                        int *is_settled) {
    const cJSON *name;
    int is_whole = kept != NULL;
    *is_settled = 1;
    cJSON_ArrayForEach(name, names) {
        const char *id = own_model(page, name->valuestring);
        int is_there = id == NULL || offered_model(offers, id) != NULL;
        cJSON *copy = is_whole && is_there ? cJSON_CreateString(name->valuestring) : NULL;
        is_whole = is_whole && (!is_there || (copy != NULL && cJSON_AddItemToArray(kept, copy)));
        *is_settled = *is_settled && (is_there || have_all_said(offers));
    }
    return is_whole;
}

cJSON *models_page_still_offered(models_page *page, const cJSON *names, int *is_settled) {
    const forebay_pages_definition *providers = page->shared->provider_service;
    forebay_pages_offers_answer offers = SPISOR_INIT(forebay_pages_offers_answer);
    spisor_refusal why = SPISOR_INIT(spisor_refusal);
    cJSON *kept = cJSON_CreateArray();
    int is_whole = bring_provider(page) && providers->offers(providers->context, page->shared->provider_pages, &offers,
                                                             &why) == SPISOR_OK &&
                   keep_offered(page, names, &offers, kept, is_settled);
    providers->release_offers_answer(providers->context, &offers);
    providers->release_refusal(providers->context, &why);
    if (!is_whole) {
        cJSON_Delete(kept);
        return NULL;
    }
    return kept;
}

static spisor_status tell_read(models_page *page) {
    if (page->provider_refusal != NULL) {
        tell_refusal(page->writer, page->provider_refusal, TERMINAL_ROLE_WARNING_TEXT);
    }
    return tell_with_offers(page);
}

static spisor_status tell(void *context, const char *name) {
    models_page *page = context;
    cJSON *refusal = NULL;
    if (strcmp(name, MODELS_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    if ((!page->is_open && !sweep_config(page->home)) || !bring_provider(page)) {
        return SPISOR_OUT_OF_MEMORY;
    }
    page->is_open = 1;
    free_default_model(&page->shown);
    int is_read = read_default_model(page->home, &page->shown, &refusal);
    spisor_status status = is_read || refusal != NULL ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
    if (status == SPISOR_OK) {
        page->writer->title(page->writer->context, "Models", "");
        page->writer->key(page->writer->context, AGAIN_KEY, "look again");
        if (is_read) {
            status = tell_read(page);
        } else {
            tell_unreadable(page, refusal);
        }
    }
    tell_news(&page->news, page->writer);
    cJSON_Delete(refusal);
    return status;
}

/* The keys. */

/** Has the model be wanted, NULL for none, and the page say where that was not done; 0 when memory runs out. */
static int change_model(models_page *page, const char *wanted) {
    static const char OVERTAKEN[] = "Your settings were changed from elsewhere meanwhile, so nothing was changed here. "
                                    "Look again, then choose.";
    cJSON *refusal = NULL;
    config_change change = change_default_model(page->home, page->shown.name, wanted, &refusal);
    forget_news(&page->news);
    if (change == CONFIG_OVERTAKEN) {
        take_news(&page->news, spisor_memory_duplicate_text(OVERTAKEN), TERMINAL_ROLE_WARNING_TEXT);
    } else if (change == CONFIG_REFUSED) {
        take_news(&page->news, refusal_said(refusal), TERMINAL_ROLE_DANGER_TEXT);
    }
    cJSON_Delete(refusal);
    return change == CONFIG_CHANGED || page->news.text != NULL;
}

/** Opens the list of all models, where a picked one can be told to OpenCode; 0 when memory runs out. */
static int open_picker(models_page *page) {
    if (page->provider != NULL) {
        page->writer->go(page->writer->context, PROVIDER_PAGES "pick/" DEFAULT_QUESTION);
        return 1;
    }
    take_news(&page->news, refusal_said(page->provider_refusal), TERMINAL_ROLE_DANGER_TEXT);
    return page->news.text != NULL;
}

static spisor_status chosen(void *context, const char *name, const char *row, const char *key) {
    models_page *page = context;
    int is_done = 1;
    if (strcmp(name, MODELS_PAGE) != 0) {
        return SPISOR_MALFORMED;
    }
    forget_news(&page->news);
    if (strcmp(key, AGAIN_KEY) == 0) {
        forget_provider(page);
    } else if (strcmp(row, DEFAULT_ROW) == 0 && strcmp(key, CHOOSE_KEY) == 0) {
        is_done = open_picker(page);
    } else if (strcmp(row, DEFAULT_ROW) == 0 && strcmp(key, OPENCODE_KEY) == 0) {
        page->writer->go(page->writer->context, OPENCODE_MODELS_PAGE);
    } else if (strcmp(row, DEFAULT_ROW) == 0 && strcmp(key, CLEAR_KEY) == 0 && page->shown.name != NULL) {
        is_done = change_model(page, NULL);
    }
    return is_done ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

static spisor_status filled(void *context, const char *name, const char *field, const char *value) {
    (void)context, (void)name, (void)field, (void)value;
    return SPISOR_MALFORMED;
}

static spisor_status left(void *context, const char *name) {
    models_page *page = context;
    (void)name;
    page->is_open = 0;
    forget_news(&page->news);
    return SPISOR_OK;
}

static spisor_status draw(void *context, const char *name, const char *area, uint32_t columns, uint32_t lines) {
    (void)context, (void)name, (void)area, (void)columns, (void)lines;
    return SPISOR_OK;
}

/* What the pages of the providers tell. */

/** Has the page say that OpenCode would read what stands behind the mark in name as a variant; 0 when memory runs out. */
static int tell_unnameable(models_page *page, const char *name) {
    const char *parts[3] = {"OpenCode cannot start with ", name,
                            ", since it takes what stands behind # for a variant. Nothing was changed. Choose another one."};
    take_news(&page->news, spisor_joined_text(parts, 3), TERMINAL_ROLE_WARNING_TEXT);
    return page->news.text != NULL;
}

int models_page_take(models_page *page, const char *name) {
    return strchr(name, VARIANT_MARK) != NULL ? tell_unnameable(page, name) : change_model(page, name);
}

static spisor_status take_choice(void *context, const forebay_pages_choice *choice) {
    models_page *page = context;
    if (strcmp(choice->question, DEFAULT_QUESTION) != 0 || page->provider == NULL) {
        return SPISOR_REFUSED;
    }
    const char *parts[3] = {page->provider, "/", choice->id};
    char *wanted = spisor_joined_text(parts, 3);
    int is_taken = wanted != NULL && models_page_take(page, wanted);
    spisor_memory_release(wanted);
    return is_taken ? SPISOR_OK : SPISOR_OUT_OF_MEMORY;
}

/** @implNote Told on any thread. What is on offer is read when the page is told, so there is nothing to keep here. */
static spisor_status take_changed_offers(void *context) {
    const models_page *page = context;
    return page->writer->changed(page->writer->context);
}

void models_page_start(models_page *page, const shared_pages *shared, const runtime_config_definition *config,
                       const char *home) {
    memset(page, 0, sizeof *page);
    page->shared = shared;
    page->config = config;
    page->home = home;
    page->program = (terminal_program){(uint32_t)sizeof page->program, page, tell, chosen, filled, left, draw};
    page->chooser = (forebay_pages_chooser){(uint32_t)sizeof page->chooser, page, take_choice, take_changed_offers};
}

void models_page_end(models_page *page) {
    free_default_model(&page->shown);
    forget_provider(page);
    forget_news(&page->news);
}
