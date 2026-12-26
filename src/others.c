#if !defined(_WIN32)
#define _POSIX_C_SOURCE 200809L
#endif

#include "others.h"

#include <string.h>

#include "folder_path.h"
#include "opencode.h"
#include "spisor/allocation.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <dirent.h>
#include <errno.h>
#endif

/** Where the settings of this loader and of every plugin lie; OpenCode 2.5.1 and 2.6.7 have no folder of that name. */
#define SETTINGS_FOLDER "config"
#define MOST_OWN_NAMES 2

/** What of a folder in home is the loader's own, a NULL name for none. */
typedef struct own_part {
    const char *folder;
    const char *names[MOST_OWN_NAMES];
} own_part;

static const own_part OWN_PARTS[] = {
    {".", {SETTINGS_FOLDER, OPENCODE_PLUGIN_FOLDER}},
    {OPENCODE_PLUGIN_FOLDER, {LOADER_ENTRY_FILE, NULL}},
};

static int is_own(const own_part *part, const char *name) {
    int answer = strcmp(name, ".") == 0 || strcmp(name, "..") == 0;
    for (size_t index = 0; index < MOST_OWN_NAMES && !answer; index++) {
        answer = part->names[index] != NULL && strcmp(name, part->names[index]) == 0;
    }
    return answer;
}

#if defined(_WIN32)

/** The pattern of everything in folder, freed; NULL when memory runs out. */
static wchar_t *pattern_in(const char *folder) {
    char *path = path_in(folder, "*");
    int units = path == NULL ? 0 : MultiByteToWideChar(CP_UTF8, 0, path, -1, NULL, 0);
    wchar_t *wide = units == 0 ? NULL : spisor_memory_allocate((size_t)units * sizeof *wide);
    if (wide != NULL) {
        MultiByteToWideChar(CP_UTF8, 0, path, -1, wide, units);
    }
    spisor_memory_release(path);
    return wide;
}

/** @implNote A name that does not fit is longer than any of the loader's own. */
static int is_own_wide(const own_part *part, const wchar_t *wide) {
    char name[64];
    return WideCharToMultiByte(CP_UTF8, 0, wide, -1, name, sizeof name, NULL, NULL) != 0 && is_own(part, name);
}

static spisor_file_presence others_in(const own_part *part, const char *folder) {
    WIN32_FIND_DATAW found;
    wchar_t *pattern = pattern_in(folder);
    if (pattern == NULL) {
        return SPISOR_FILE_OUT_OF_MEMORY;
    }
    HANDLE search = FindFirstFileW(pattern, &found);
    DWORD error = GetLastError();
    spisor_memory_release(pattern);
    if (search == INVALID_HANDLE_VALUE) {
        return error == ERROR_PATH_NOT_FOUND || error == ERROR_FILE_NOT_FOUND ? spisor_probe_file(folder)
                                                                             : SPISOR_FILE_PRESENT;
    }
    int is_other = 0;
    do {
        is_other = !is_own_wide(part, found.cFileName);
    } while (!is_other && FindNextFileW(search, &found));
    FindClose(search);
    return is_other ? SPISOR_FILE_PRESENT : SPISOR_FILE_MISSING;
}

#else

static spisor_file_presence others_in(const own_part *part, const char *folder) {
    DIR *entries = opendir(folder);
    if (entries == NULL) {
        return errno == ENOENT ? SPISOR_FILE_MISSING : errno == ENOMEM ? SPISOR_FILE_OUT_OF_MEMORY : SPISOR_FILE_PRESENT;
    }
    int is_other = 0;
    for (struct dirent *entry = readdir(entries); entry != NULL && !is_other; entry = readdir(entries)) {
        is_other = !is_own(part, entry->d_name);
    }
    closedir(entries);
    return is_other ? SPISOR_FILE_PRESENT : SPISOR_FILE_MISSING;
}

#endif

spisor_file_presence opencode_find_others(const char *home) {
    spisor_file_presence found = SPISOR_FILE_MISSING;
    for (size_t index = 0; index < sizeof OWN_PARTS / sizeof *OWN_PARTS && found == SPISOR_FILE_MISSING; index++) {
        char *folder = path_in(home, OWN_PARTS[index].folder);
        found = folder == NULL ? SPISOR_FILE_OUT_OF_MEMORY : others_in(&OWN_PARTS[index], folder);
        spisor_memory_release(folder);
    }
    return found;
}
