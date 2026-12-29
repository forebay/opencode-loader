#ifndef SAID_ERRORS_H
#define SAID_ERRORS_H

/** @file What the code under test prints on standard error, kept in a file for as long as a test asks. */

#include <stdio.h>
#include <string.h>

#include "check.h"

#if defined(_WIN32)
#include <io.h>
#define COPY_HANDLE _dup
#define PUT_HANDLE _dup2
#define CLOSE_HANDLE _close
#define HANDLE_OF _fileno
#else
#include <unistd.h>
#define COPY_HANDLE dup
#define PUT_HANDLE dup2
#define CLOSE_HANDLE close
#define HANDLE_OF fileno
#endif

static int terminal_errors;

static void begin_said_errors(const char *path) {
    FILE *file = fopen(path, "wb");
    fflush(stderr);
    terminal_errors = COPY_HANDLE(HANDLE_OF(stderr));
    CHECK(file != NULL && terminal_errors >= 0 && PUT_HANDLE(HANDLE_OF(file), HANDLE_OF(stderr)) >= 0);
    if (file != NULL) {
        fclose(file);
    }
}

/** Puts standard error back and reads what was printed, each line ended by a line feed alone. */
static void end_said_errors(const char *path, char *said, size_t size) {
    size_t length = 0;
    fflush(stderr);
    CHECK(PUT_HANDLE(terminal_errors, HANDLE_OF(stderr)) >= 0);
    CLOSE_HANDLE(terminal_errors);
    FILE *file = fopen(path, "rb");
    for (int next = file == NULL ? EOF : fgetc(file); next != EOF && length + 1 < size; next = fgetc(file)) {
        if (next != '\r') {
            said[length++] = (char)next;
        }
    }
    said[length] = '\0';
    if (file != NULL) {
        fclose(file);
    }
}

#endif
