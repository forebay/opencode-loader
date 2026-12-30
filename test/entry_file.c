#include <stdio.h>
#include <string.h>

#include "cli/output.h"
#include "entry.h"
#include "spisor/file.h"

#if defined(_WIN32)
#include <wchar.h>

#include "cli/arguments.h"
#endif

/** entry-file <OpenCode's folder> <cache>: writes the entry, and prints where. */
static int run(int count, char **arguments) {
    opencode_entry entry;
    if (count != 3) {
        fputs("entry-file <OpenCode's folder> <cache>\n", stderr);
        return 2;
    }
    int is_written = opencode_make_entry(&entry, arguments[1], arguments[2]) &&
                     spisor_make_directories(entry.folder) == SPISOR_OK &&
                     spisor_replace_file(entry.file, (const uint8_t *)entry.text, strlen(entry.text)) == SPISOR_OK;
    if (is_written) {
        cli_write(0, entry.file);
    }
    opencode_free_entry(&entry);
    return is_written ? 0 : 1;
}

#if defined(_WIN32)

int wmain(int count, wchar_t **wide) {
    char **arguments = cli_utf8_arguments(count, wide);
    int code = arguments == NULL ? CLI_EXIT_MISUSED : run(count, arguments);
    cli_free_arguments(arguments, count);
    return code;
}

#else

int main(int count, char **arguments) {
    return run(count, arguments);
}

#endif
