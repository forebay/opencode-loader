#include <stdio.h>
#include <string.h>

#include "entry.h"
#include "spisor/file.h"

/** entry-file <OpenCode's folder> <cache>: writes the entry, and prints where. */
int main(int count, char **arguments) {
    opencode_entry entry;
    if (count != 3) {
        fputs("entry-file <OpenCode's folder> <cache>\n", stderr);
        return 2;
    }
    int is_written = opencode_make_entry(&entry, arguments[1], arguments[2]) &&
                     spisor_make_directories(entry.folder) == SPISOR_OK &&
                     spisor_replace_file(entry.file, (const uint8_t *)entry.text, strlen(entry.text)) == SPISOR_OK;
    if (is_written) {
        fputs(entry.file, stdout);
    }
    opencode_free_entry(&entry);
    return is_written ? 0 : 1;
}
