#ifndef SERVICE_REFUSAL_H
#define SERVICE_REFUSAL_H

#include "cJSON.h"
#include "spisor/status.h"

/** The {message, fix} of a service that declined with status, why it did in refusal; NULL when memory ran out, there or here. */
cJSON *service_refusal(spisor_status status, const spisor_refusal *refusal);

#endif
