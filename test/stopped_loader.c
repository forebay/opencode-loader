#include <stdlib.h>
#include <string.h>

#define STOPPED_BY_A_TEST 70

void program_reached(const char *step);

/** Ends the program as a power cut would once the frame has come to the step SPISOR_TEST_STOP names. */
void program_reached(const char *step) {
    const char *asked = getenv("SPISOR_TEST_STOP");
    if (asked != NULL && strcmp(asked, step) == 0) {
        _Exit(STOPPED_BY_A_TEST);
    }
}
