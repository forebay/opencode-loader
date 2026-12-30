#ifndef OPENCODE_ANSWERS_H
#define OPENCODE_ANSWERS_H

#include "program/asker.h"

/**
 * @file
 * What OpenCode's own commands tell of its background service, its sessions, its usage and its agents.
 *
 * @implNote Every command but that of the service starts the service where none runs, which other windows of OpenCode may use
 * by the time a page is left. So those go on then, and only that of the service is ended.
 */

/** Asks where the service answers: its address, or null while none runs. */
extern const spisor_program_question OPENCODE_SERVICE;

/** The most sessions OpenCode lists unasked. */
#define OPENCODE_MOST_SESSIONS 100

/** Asks for the newest sessions of the folder's project, [{id, title, updated}], title being null where there is none. */
extern const spisor_program_question OPENCODE_SESSIONS;

/** Has OpenCode delete the session whose id is given with it, and those it started. */
extern const spisor_program_question OPENCODE_SESSION_DELETION;

/** Asks for the last seven days, {sessions, tokens, cost}, cost in dollars as OpenCode counts it. */
extern const spisor_program_question OPENCODE_USAGE;

/**
 * Asks for the agents, [{id, name, model, isSelectable}]: `model` is null for one without a model of its own, and a session
 * can only begin with one that is selectable. OpenCode's own helpers are left out.
 */
extern const spisor_program_question OPENCODE_AGENTS;

#endif
