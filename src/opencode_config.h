#ifndef OPENCODE_CONFIG_H
#define OPENCODE_CONFIG_H

/**
 * @file
 * The user's own settings of OpenCode, opencode.json and opencode.jsonc in its folder, read and changed so that every byte
 * nobody asked about stays. Comments and trailing commas are taken, as OpenCode takes them.
 */

#include <stddef.h>

#include "cJSON.h"

#define CONFIG_FILE_COUNT 2

/** One file: what it holds, NULL where it is not there, and what it is to hold, NULL while nothing changes. */
typedef struct config_file {
    char *path;
    char *bytes;
    size_t length;
    cJSON *settings;
    char *edited;
    size_t edited_length;
} config_file;

/** Both files in the order OpenCode reads them, so a member of the last one counts. It makes the last where there is none. */
typedef struct opencode_config {
    config_file files[CONFIG_FILE_COUNT];
} opencode_config;

typedef enum config_change {
    CONFIG_CHANGED,
    /** The files hold something else by now than was read of them, so nothing was written. */
    CONFIG_OVERTAKEN,
    CONFIG_REFUSED
} config_change;

/** Sets *refusal to say what of the file at path; always 0. */
int refuse_config(const char *path, const char *what, const char *fix, cJSON **refusal);

/**
 * Deletes what a program of ours that was ended while it wrote a file of home left beside it; 0 when memory runs out. A
 * file that is a link is written beside what it leads to, where this does not look.
 */
int sweep_config(const char *home);

/** Reads both files of home, for free_config whatever comes back; 0 with *refusal set, or with it NULL when memory runs out. */
int read_config(const char *home, opencode_config *config, cJSON **refusal);

void free_config(opencode_config *config);

/** Has file hold value under member once write_config is through; 0 as read_config. */
int set_in_config(config_file *file, const char *member, const cJSON *value, cJSON **refusal);

/** Has file hold member no more, however often it does; 0 as read_config. */
int remove_from_config(config_file *file, const char *member, cJSON **refusal);

/**
 * Writes what was set and removed: every file or none, the one that counts last, so that it still says what it said where
 * nothing is left to put the first back with. REFUSED as read_config, with `unwritten` said of the file that could not be
 * written. What sweep_config deletes goes before. A change another program makes in the last moment before a file is
 * replaced is lost.
 */
config_change write_config(const opencode_config *config, const char *unwritten, cJSON **refusal);

#endif
