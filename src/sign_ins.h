#ifndef SIGN_INS_H
#define SIGN_INS_H

#include "program/asker.h"

/** @file What OpenCode says of the user's sign-ins, by its own commands. None of them tells a secret, and none is read. */

/**
 * Asks for the sign-ins, an array of {service, name, isStored, account, label, method, isUsed} in the order OpenCode has
 * them: a saved account of the service, called `label`, or a variable of that name, whose account is null as its method is.
 * OpenCode uses the first one of a service.
 *
 * @implNote OpenCode starts its shared background service for this, so it is asked once the page stands. `auth export` and
 * `GET /api/credential` would tell which account is used too, but with the secrets.
 */
extern const spisor_program_question OPENCODE_SIGN_INS;

/** Has OpenCode use another saved account, asked with sign_in_words; true once it does. */
extern const spisor_program_question OPENCODE_ACCOUNT_SWITCH;

/** Whether sign_in is a saved account that sign_in_words can name to OpenCode. */
int can_name_account(const cJSON *sign_in);

/**
 * Has OpenCode forget a saved account, asked with sign_in_words; true once it did.
 *
 * @implNote From 2.6.7 on it also has the provider end the sign-in, where that offers a way.
 */
extern const spisor_program_question OPENCODE_SIGN_OUT;

/** The service and the account of sign_in, for the two above, freed by the caller; NULL when memory runs out. */
cJSON *sign_in_words(const cJSON *sign_in);

#endif
