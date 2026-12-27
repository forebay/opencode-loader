#if !defined(_WIN32)
#define _XOPEN_SOURCE 700
#endif

#include "desktop_app.h"

#include <string.h>

#include "folder_path.h"
#include "spisor/allocation.h"
#include "spisor/file.h"

#if !defined(_WIN32)
#include <errno.h>
#include <limits.h>
#include <stdlib.h>

#ifndef PATH_MAX
#define PATH_MAX 4096 /* POSIX lets limits.h leave it out */
#endif
#endif

#define MOST_STEPS 5
/** Stands in the steps to a file for the name of the program itself. */
#define OWN_NAME "<own name>"

/**
 * A file only the package of the desktop app has, by the steps to it from the program, which lies in folder unless
 * NULL.
 */
typedef struct mark {
    const char *folder;
    const char *steps[MOST_STEPS];
} mark;

/** The first two are how 2.6.7 tells the two apart itself; the last is its Electron packages, up to 2.5.1 at least. */
static const mark MARKS[] = {
    {"bin", {"..", "share", OWN_NAME, "apparmor-profile", NULL}},
    {"bin", {"..", "share", OWN_NAME, "opencode-cli", NULL}},
    {"MacOS", {"..", "Resources", "opencode-cli", NULL}},
    {NULL, {"resources", "app.asar", NULL}},
};

static const char *last_name(const char *path) {
    const char *name = path;
    for (const char *at = path; *at != '\0'; at++) {
        name = *at == '/' || (IS_WINDOWS && *at == '\\') ? at + 1 : name;
    }
    return name;
}

/** Whether the file of one mark is there, seen from the program in folder. */
static spisor_file_presence find_mark(const mark *searched, const char *folder, const char *program) {
    const char *segments[MOST_STEPS + 1] = {folder};
    size_t count = 1;
    for (; searched->steps[count - 1] != NULL; count++) {
        const char *step = searched->steps[count - 1];
        segments[count] = strcmp(step, OWN_NAME) == 0 ? last_name(program) : step;
    }
    char *path = spisor_path_join(IS_WINDOWS, segments, count);
    spisor_file_presence presence = path == NULL ? SPISOR_FILE_OUT_OF_MEMORY : spisor_probe_file(path);
    spisor_memory_release(path);
    return presence;
}

static int is_settled(spisor_file_presence presence) {
    return presence == SPISOR_FILE_PRESENT || presence == SPISOR_FILE_OUT_OF_MEMORY;
}

static int has_a_mark(const char *program, int *out_of_memory) {
    char *folder = path_in(program, "..");
    spisor_file_presence presence = folder == NULL ? SPISOR_FILE_OUT_OF_MEMORY : SPISOR_FILE_MISSING;
    for (size_t index = 0; index < sizeof MARKS / sizeof *MARKS && !is_settled(presence); index++) {
        const char *wanted = MARKS[index].folder;
        if (wanted == NULL || strcmp(last_name(folder), wanted) == 0) {
            presence = find_mark(&MARKS[index], folder, program);
        }
    }
    spisor_memory_release(folder);
    *out_of_memory = presence == SPISOR_FILE_OUT_OF_MEMORY;
    return presence == SPISOR_FILE_PRESENT;
}

#if defined(_WIN32)

static int is_script(const char *program) {
    const char *ending = strrchr(last_name(program), '.');
    return ending != NULL && (_stricmp(ending, ".cmd") == 0 || _stricmp(ending, ".bat") == 0);
}

/** @implNote No installer of OpenCode makes a link on Windows, but npm writes a script, which may lie beside the app. */
int opencode_is_desktop_app(const char *program, int *out_of_memory) {
    *out_of_memory = 0;
    return !is_script(program) && has_a_mark(program, out_of_memory);
}

#else

int opencode_is_desktop_app(const char *program, int *out_of_memory) {
    char resolved[PATH_MAX];
    if (realpath(program, resolved) == NULL) {
        *out_of_memory = errno == ENOMEM;
        return 0;
    }
    return has_a_mark(resolved, out_of_memory);
}

#endif
