#include "session_words.h"

#include <stdio.h>
#include <string.h>

#include "clock.h"
#include "spisor/allocation.h"

#define MINUTE INT64_C(60000)
#define HOUR (60 * MINUTE)
#define DAY (24 * HOUR)
/** The last moment a date of JavaScript can be, in milliseconds since 1970. */
#define LATEST_MOMENT 8.64e15
/** How much of an id's end tells two sessions apart, since OpenCode's ids begin with the time. */
#define ID_END 6

const char *session_title(const cJSON *session) {
    const char *title = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(session, "title"));
    return title == NULL ? "Untitled session" : title;
}

void session_age(char text[SESSION_AGE_SIZE], const cJSON *session) {
    double updated = cJSON_GetNumberValue(cJSON_GetObjectItemCaseSensitive(session, "updated"));
    if (!(updated >= 0 && updated <= LATEST_MOMENT)) {
        snprintf(text, SESSION_AGE_SIZE, "at an unknown time");
        return;
    }
    int64_t passed = now_milliseconds() - (int64_t)updated;
    int64_t unit = passed >= DAY ? DAY : passed >= HOUR ? HOUR : MINUTE;
    const char *name = unit == DAY ? "day" : unit == HOUR ? "hour" : "minute";
    long long count = (long long)(passed / unit);
    if (passed < MINUTE) {
        snprintf(text, SESSION_AGE_SIZE, "just now");
    } else {
        snprintf(text, SESSION_AGE_SIZE, "%lld %s%s ago", count, name, count == 1 ? "" : "s");
    }
}

static const char *id_of(const cJSON *session) {
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(session, "id"));
}

static int reads_the_same(const cJSON *one, const cJSON *other) {
    char ages[2][SESSION_AGE_SIZE];
    if (strcmp(session_title(one), session_title(other)) != 0) {
        return 0;
    }
    session_age(ages[0], one);
    session_age(ages[1], other);
    return strcmp(ages[0], ages[1]) == 0;
}

static int has_double(const cJSON *session, const cJSON *sessions) {
    const cJSON *other;
    cJSON_ArrayForEach(other, sessions) {
        if (strcmp(id_of(other), id_of(session)) != 0 && reads_the_same(session, other)) {
            return 1;
        }
    }
    return 0;
}

char *session_label(const cJSON *session, const cJSON *sessions) {
    size_t length = strlen(id_of(session));
    const char *parts[] = {session_title(session), " (its id ends in ", id_of(session) + (length > ID_END ? length - ID_END : 0),
                           ")"};
    return spisor_joined_text(parts, has_double(session, sessions) ? 4 : 1);
}
