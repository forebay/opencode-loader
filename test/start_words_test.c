#include "start_words.h"

#include <stdio.h>

#include "check.h"

/** @file What the words typed behind `oc` start, and where OpenCode is told to have a server of its own. */

#define MOST_WORDS 8

static void expect(const char *const words[MOST_WORDS], start_kind kind, int own_service_at) {
    int count = 0;
    while (count < MOST_WORDS && words[count] != NULL) {
        count++;
    }
    start_words read = read_start_words(count, words);
    if (read.kind != kind || (kind == START_IN_THE_SERVICE && read.own_service_at != own_service_at)) {
        fprintf(stderr, "%s %s: read as %d at %d, expected %d at %d\n", count > 0 ? words[0] : "(none)",
                count > 1 ? words[1] : "", (int)read.kind, read.own_service_at, (int)kind, own_service_at);
        check_failures++;
    }
}

#define WORDS(...) ((const char *const[MOST_WORDS]){__VA_ARGS__})

int main(void) {
    expect(WORDS(NULL), START_IN_THE_SERVICE, 0);
    expect(WORDS("."), START_IN_THE_SERVICE, 0);
    expect(WORDS("--continue"), START_IN_THE_SERVICE, 0);
    expect(WORDS("--prompt", "auth"), START_IN_THE_SERVICE, 0);
    expect(WORDS("--prompt=auth", "auth", "list"), START_NO_SESSION, 0);
    expect(WORDS("run", "plant a tree"), START_IN_THE_SERVICE, 1);
    expect(WORDS("--log-level", "DEBUG", "run", "hi"), START_IN_THE_SERVICE, 3);
    expect(WORDS("mini"), START_IN_THE_SERVICE, 1);
    expect(WORDS("run", "--", "--server", "--help"), START_IN_THE_SERVICE, 1);
    expect(WORDS("--", "run"), START_IN_THE_SERVICE, 0);
    expect(WORDS("--standalone"), START_AS_TYPED, 0);
    expect(WORDS("run", "--no-standalone", "hi"), START_AS_TYPED, 0);
    expect(WORDS("serve", "--port", "1"), START_AS_TYPED, 0);
    expect(WORDS("--server", "example.com"), START_ELSEWHERE, 0);
    expect(WORDS("run", "--server=example.com", "--standalone", "hi"), START_ELSEWHERE, 0);
    expect(WORDS("auth", "list", "--server", "example.com"), START_NO_SESSION, 0);
    expect(WORDS("--session"), START_IN_THE_SERVICE, 0);
    expect(WORDS("--version"), START_NO_SESSION, 0);
    expect(WORDS("upgrade"), START_NO_SESSION, 0);
    expect(WORDS("update", "--method", "npm"), START_NO_SESSION, 0);
    expect(WORDS("run", "-h"), START_NO_SESSION, 0);
    return check_summary("start_words_test");
}
