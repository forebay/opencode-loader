#include "service_refusal.h"

#include "cli/refusal.h"
#include "opencode.h"

#define UNSAID "a service of this program declined and did not say why"
#define UNSAID_FIX "report it as a fault of " LOADER_ID

cJSON *service_refusal(spisor_status status, const spisor_refusal *refusal) {
    const char *message = refusal->detail == NULL ? UNSAID : refusal->detail;
    return status == SPISOR_OUT_OF_MEMORY ? NULL : cli_refusal(&message, 1, refusal->fix == NULL ? UNSAID_FIX : refusal->fix);
}
