#include "version.h"

#include <stdio.h>
#include <string.h>

#define DIGITS "0123456789"
#define PATIENCE_MILLISECONDS 10000

typedef struct version_number {
    unsigned major;
    unsigned minor;
    unsigned patch;
} version_number;

static int read_number(const char *text, version_number *number) {
    return sscanf(text, "%6u.%6u.%6u", &number->major, &number->minor, &number->patch) == 3;
}

/** One built from source calls itself 0.0.0. */
static int is_released(const version_number *number) {
    return number->major != 0 || number->minor != 0 || number->patch != 0;
}

static cJSON *read_version(const spisor_program_asked_place *place, const cli_quiet_answer *said, cJSON **refusal) {
    (void)place, (void)refusal;
    char text[32];
    version_number number;
    const char *told = said->output + strcspn(said->output, DIGITS);
    if (said->exit_code != 0 || !read_number(told, &number) || !is_released(&number)) {
        return cJSON_CreateNull();
    }
    snprintf(text, sizeof text, "%u.%u.%u", number.major, number.minor, number.patch);
    return cJSON_CreateString(text);
}

static const char *const WORDS[] = {"--version", NULL};

const spisor_program_question OPENCODE_VERSION = {WORDS, PATIENCE_MILLISECONDS, read_version, 0, 0};

int opencode_is_too_old(const char *version) {
    version_number found = {0, 0, 0};
    version_number oldest = {0, 0, 0};
    if (!read_number(version, &found) || !read_number(OPENCODE_OLDEST_VERSION, &oldest)) {
        return 0;
    }
    if (found.major != oldest.major) {
        return found.major < oldest.major;
    }
    return found.minor != oldest.minor ? found.minor < oldest.minor : found.patch < oldest.patch;
}
