#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "need.h"

#include <stddef.h>

#include "program/running_process.h"
#include "spisor/mutex.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <unistd.h>
#endif

static spisor_mutex guard = SPISOR_MUTEX_INIT;
static int is_over;
/** Set once, before any thread asks. */
static double application;
static double application_start;

static void end_the_input(void) {
    spisor_mutex_lock(&guard);
    is_over = 1;
    spisor_mutex_unlock(&guard);
}

static int is_input_over(void) {
    spisor_mutex_lock(&guard);
    int answer = is_over;
    spisor_mutex_unlock(&guard);
    return answer;
}

static int is_application_there(void) {
    return spisor_program_process_still_runs(application, application_start);
}

int opencode_is_there(double process) {
    application = process;
    application_start = spisor_program_process_start(process);
    return is_application_there();
}

int opencode_is_unneeded(void) {
    return is_input_over() || !is_application_there();
}

#if defined(_WIN32)

static int is_more_input(void) {
    char ignored[64];
    DWORD count = 0;
    return ReadFile(GetStdHandle(STD_INPUT_HANDLE), ignored, sizeof ignored, &count, NULL) && count > 0;
}

int opencode_is_input_over(void) {
    HANDLE input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (GetFileType(input) == FILE_TYPE_PIPE) {
        return !PeekNamedPipe(input, NULL, 0, NULL, NULL, NULL);
    }
    return !GetConsoleMode(input, &mode) && !is_more_input();
}

static DWORD WINAPI await_the_input(void *unused) {
    (void)unused;
    while (is_more_input()) {
    }
    end_the_input();
    return 0;
}

static int start(LPTHREAD_START_ROUTINE wait) {
    HANDLE thread = CreateThread(NULL, 0, wait, NULL, 0, NULL);
    return thread != NULL && CloseHandle(thread);
}

#else

/** Waits for more input, one that does not block included; 0 at its end. */
static int is_more_input(void) {
    char ignored[64];
    for (;;) {
        ssize_t count = read(0, ignored, sizeof ignored);
        if (count >= 0 || (errno != EINTR && errno != EAGAIN && errno != EWOULDBLOCK)) {
            return count > 0;
        }
        struct pollfd input = {0, POLLIN, 0};
        (void)poll(&input, 1, -1);
    }
}

int opencode_is_input_over(void) {
    struct pollfd input = {0, POLLIN, 0};
    return poll(&input, 1, 0) > 0 && !is_more_input();
}

static void *await_the_input(void *unused) {
    (void)unused;
    while (is_more_input()) {
    }
    end_the_input();
    return NULL;
}

static int start(void *(*wait)(void *)) {
    pthread_t thread;
    return pthread_create(&thread, NULL, wait, NULL) == 0 && pthread_detach(thread) == 0;
}

#endif

int opencode_await_input(void) {
    return start(await_the_input);
}
