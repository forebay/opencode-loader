#include "page_news.h"

#include <ctype.h>
#include <string.h>

#include "spisor/allocation.h"

#define NO_MEMORY "Memory ran out. Close something else, then try again."

void forget_news(page_news *news) {
    spisor_memory_release(news->text);
    news->text = NULL;
}

void take_news(page_news *news, char *text, uint32_t role) {
    forget_news(news);
    news->text = text;
    news->role = role;
}

void tell_news(const page_news *news, const terminal_writer *writer) {
    if (news->text != NULL) {
        writer->status(writer->context, news->text, news->role);
    }
}

char *refusal_said(const cJSON *refusal) {
    const char *message = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "message"));
    const char *fix = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "fix"));
    const char *parts[] = {message, ". ", fix, "."};
    char *said = message == NULL || fix == NULL ? NULL : spisor_joined_text(parts, sizeof parts / sizeof *parts);
    if (said != NULL) {
        char *begun = said + strlen(message) + strlen(". ");
        *begun = (char)toupper((unsigned char)*begun);
    }
    return said;
}

void tell_refusal(const terminal_writer *writer, const cJSON *refusal, uint32_t role) {
    char *said = refusal_said(refusal);
    writer->text(writer->context, said == NULL ? NO_MEMORY : said, role);
    spisor_memory_release(said);
}
