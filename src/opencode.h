#ifndef OPENCODE_H
#define OPENCODE_H

/**
 * @file
 * The names OpenCode gives its command, its folders and its variables, and those this loader puts beside them.
 */

#define OPENCODE_BINARY "opencode"
#define OPENCODE_CONFIG_VARIABLE "OPENCODE_CONFIG_DIR"
#define OPENCODE_CONFIG_NAME "opencode"
#define OPENCODE_PLUGIN_FOLDER "plugins"

#define LOADER_ID "opencode-loader"
/** The plugin that brings the models of the user's providers into OpenCode. */
#define FRONT_DOOR_PLUGIN "opencode-proxy"
/** The command the user types. */
#define LOADER_COMMAND "oc"
/** Names OpenCode's folder for this loader alone, before what OpenCode itself reads. */
#define LOADER_HOME_VARIABLE "HUB_OPENCODE_DIR"
#define LOADER_ENTRY_FILE "spisor-" LOADER_ID ".js"

/** The host that runs opencode-proxy, which is written in TypeScript, inside OpenCode. */
#define FRONT_DOOR_HOST "typescript-host"

#endif
