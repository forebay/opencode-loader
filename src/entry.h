#ifndef ENTRY_H
#define ENTRY_H

/** The file OpenCode loads as a plugin, the folder it lies in, and what it holds. */
typedef struct opencode_entry {
    char *folder;
    char *file;
    char *text;
} opencode_entry;

/**
 * Fills entry for OpenCode's folder home and the installed versions in cache, both absolute; 0 when memory runs out.
 * opencode_free_entry frees it either way.
 */
int opencode_make_entry(opencode_entry *entry, const char *home, const char *cache);

void opencode_free_entry(opencode_entry *entry);

#endif
