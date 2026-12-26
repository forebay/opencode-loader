#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "need.h"

#include <stddef.h>
#include <stdint.h>

#include "spisor/mutex.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <errno.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <time.h>
#include <unistd.h>
#endif

static spisor_mutex guard = SPISOR_MUTEX_INIT;
static int is_over;
static double awaited;

static void end_the_need(void) {
    spisor_mutex_lock(&guard);
    is_over = 1;
    spisor_mutex_unlock(&guard);
}

int opencode_is_unneeded(void) {
    spisor_mutex_lock(&guard);
    int answer = is_over;
    spisor_mutex_unlock(&guard);
    return answer;
}

#if defined(_WIN32)

/** Whether process ran for all of milliseconds; one this process may not look at counts as running. */
static int runs_for(double process, DWORD milliseconds) {
    HANDLE handle = OpenProcess(SYNCHRONIZE, FALSE, (DWORD)process);
    if (handle == NULL) {
        return GetLastError() == ERROR_ACCESS_DENIED;
    }
    DWORD waited = WaitForSingleObject(handle, milliseconds);
    CloseHandle(handle);
    return waited != WAIT_OBJECT_0;
}

int opencode_is_running(double process) {
    return process <= UINT32_MAX && runs_for(process, 0);
}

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
    end_the_need();
    return 0;
}

/** One that may not be looked at is left to the end of the input. */
static DWORD WINAPI await_the_application(void *unused) {
    (void)unused;
    if (!runs_for(awaited, INFINITE)) {
        end_the_need();
    }
    return 0;
}

static int start(LPTHREAD_START_ROUTINE wait) {
    HANDLE thread = CreateThread(NULL, 0, wait, NULL, 0, NULL);
    return thread != NULL && CloseHandle(thread);
}

#else

#define LOOK_NANOSECONDS 100000000L

/** @implNote One that ended and was never reaped still counts, but the system has closed its end of the input. */
int opencode_is_running(double process) {
    return process <= INT32_MAX && (kill((pid_t)process, 0) == 0 || errno == EPERM);
}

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
    end_the_need();
    return NULL;
}

static void *await_the_application(void *unused) {
    (void)unused;
    while (opencode_is_running(awaited)) {
        nanosleep(&(struct timespec){0, LOOK_NANOSECONDS}, NULL);
    }
    end_the_need();
    return NULL;
}

static int start(void *(*wait)(void *)) {
    pthread_t thread;
    return pthread_create(&thread, NULL, wait, NULL) == 0 && pthread_detach(thread) == 0;
}

#endif

int opencode_await_ends(double application) {
    awaited = application;
    return start(await_the_application) && start(await_the_input);
}
