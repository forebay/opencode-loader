#include "start_wish.h"

#include "page_change.h"

int wish_start(start_wish *wish, const char *const *words, int count) {
    if (wish->words != NULL) {
        return 1;
    }
    wish->words = cJSON_CreateStringArray(words, count);
    if (wish->words == NULL) {
        return 0;
    }
    wish->leave(wish->context);
    return 1;
}

int wish_session(start_wish *wish, const char *id) {
    const char *const words[] = {"--session", id};
    static const char *const LAST = "--continue";
    return page_change_can_name(id) ? wish_start(wish, words, 2) : wish_start(wish, &LAST, 1);
}
