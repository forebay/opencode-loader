#include "session_words.h"

#include <stdint.h>
#include <stdio.h>
#include <time.h>

#define MINUTE INT64_C(60000)
#define HOUR (60 * MINUTE)
#define DAY (24 * HOUR)

const char *session_title(const cJSON *session) {
    const char *title = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(session, "title"));
    return title == NULL ? "Untitled session" : title;
}

static int64_t now_milliseconds(void) {
    struct timespec now;
    timespec_get(&now, TIME_UTC);
    return (int64_t)now.tv_sec * 1000 + now.tv_nsec / 1000000;
}

void session_age(char text[SESSION_AGE_SIZE], const cJSON *session) {
    int64_t passed = now_milliseconds() - (int64_t)cJSON_GetObjectItemCaseSensitive(session, "updated")->valuedouble;
    int64_t unit = passed >= DAY ? DAY : passed >= HOUR ? HOUR : MINUTE;
    const char *name = unit == DAY ? "day" : unit == HOUR ? "hour" : "minute";
    long long count = (long long)(passed / unit);
    if (passed < MINUTE) {
        snprintf(text, SESSION_AGE_SIZE, "just now");
    } else {
        snprintf(text, SESSION_AGE_SIZE, "%lld %s%s ago", count, name, count == 1 ? "" : "s");
    }
}
