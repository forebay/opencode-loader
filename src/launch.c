#include "launch.h"

#include "cli/output.h"
#include "cli/refusal.h"
#include "cli/run_command.h"
#include "cli/stops.h"
#include "cli/terminal_question.h"
#include "layers.h"
#include "opencode.h"
#include "register.h"
#include "spisor/allocation.h"
#include "start_words.h"
#include "thread.h"
#include "version.h"

/** One start: OpenCode at `binary` with `arguments`, for the user whose environment `users` is. */
typedef struct opencode_start {
    spisor_program *program;
    const char *binary;
    cJSON *arguments;
    spisor_program_layers_launch launch;
    spisor_program_users_environment users;
    opencode_layers *layers;
    /** Asks for the version of OpenCode while the layers open; NULL where nobody needs it. */
    spisor_program_asker *version;
} opencode_start;

int opencode_refuse_start(cJSON *refusal) {
    const char *message = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "message"));
    const char *fix = cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(refusal, "fix"));
    const char *fixes[] = {fix == NULL ? "" : fix, fix == NULL ? "" : "; ",
                           "`" OPENCODE_BINARY "` starts OpenCode without the providers you set up for " LOADER_COMMAND};
    const char *messages[] = {message, ". OpenCode was not started"};
    char *way_out = message == NULL ? NULL : spisor_joined_text(fixes, 3);
    cJSON *told = way_out == NULL ? NULL : cli_refusal(messages, 2, way_out);
    spisor_memory_release(way_out);
    cJSON_Delete(refusal);
    return cli_refuse_printably(told);
}

/* What the layers ask and tell. */

static spisor_status say(void *context, const char *line, const char *fix, uint32_t is_passing) {
    if (is_passing) {
        spisor_program_say_passing(context, line, fix);
    } else {
        spisor_program_say(context, line, fix);
    }
    return SPISOR_OK;
}

static spisor_status end_wait_when_stopped(void *context, uint32_t wait) {
    (void)context, (void)wait;
    return cli_stop_code() != 0 ? SPISOR_REFUSED : SPISOR_OK;
}

/* The run. */

static void hold_layers(double process, void *context) {
    const opencode_start *start = context;
    if (start->layers != NULL) {
        opencode_hold_layers_for(start->layers, process);
    }
}

/** The environment OpenCode gets, freed: the user's own with the note of this launch; NULL as a refusal says. */
static cJSON *environment_of(const opencode_start *start, cJSON **refusal) {
    cJSON *environment = cJSON_Duplicate(start->users.variables, 1);
    int is_whole = environment != NULL && spisor_program_add_launch_note(start->program, &start->launch, environment,
                                                                         start->users.variables, NULL, refusal);
    if (!is_whole) {
        cJSON_Delete(environment);
        return NULL;
    }
    return environment;
}

/** Runs OpenCode, which has the terminal's stops to itself meanwhile; the exit code, its own or that of a refusal. */
static int run_opencode(opencode_start *start) {
    cJSON *refusal = NULL;
    int code = 0;
    const cli_child_watch watch = {hold_layers, start};
    cJSON *environment = environment_of(start, &refusal);
    int has_run = environment != NULL &&
                  cli_run_command(start->binary, start->arguments, environment, &watch, &code, &refusal);
    cJSON_Delete(environment);
    return has_run ? code : opencode_refuse_start(refusal);
}

/** Runs OpenCode unless a stop was asked for right before. */
static int run_unstopped(opencode_start *start) {
    cli_give_stops_back();
    int code = cli_stop_code();
    code = code != 0 ? code : run_opencode(start);
    cli_take_stops();
    return code;
}

/** Says once more what OpenCode may have drawn over. */
static void say_again(const opencode_start *start) {
    if (cli_error_is_terminal()) {
        spisor_program_say_again(start->program);
    }
}

static int refuse_without_front_door(void) {
    static const char *const MISSING =
        FRONT_DOOR_PLUGIN ", which brings the models of your providers into OpenCode, is switched on but not installed";
    return opencode_refuse_start(cli_refusal(&MISSING, 1, "run the install of " LOADER_ID " again"));
}

static int refuse_unknown_front_door(void) {
    static const char *const UNKNOWN = LOADER_COMMAND " could not see which of your providers are there";
    return opencode_refuse_start(cli_refusal(&UNKNOWN, 1, "start it again"));
}

/* The version. */

#define STOP_LOOK_MILLISECONDS 50
/** How long a wait may be before nothing said looks like a program that hangs. */
#define SILENT_MILLISECONDS 2000

static void overlook(void *context) {
    (void)context;
}

/** Waits for the version, or for a stop. */
static void wait_for_version(const opencode_start *start) {
    double silent_until = runtime_clock_milliseconds() + SILENT_MILLISECONDS;
    int is_told = 0;
    while (!spisor_program_wait_for_asker(start->version, STOP_LOOK_MILLISECONDS) && cli_stop_code() == 0) {
        if (!is_told && runtime_clock_milliseconds() >= silent_until) {
            spisor_program_say_passing(start->program, "OpenCode has not said yet which version it is, still waiting", NULL);
            is_told = 1;
        }
    }
}

static int refuse_too_old(const char *version) {
    const char *message[] = {"OpenCode ", version, " is too old for " LOADER_COMMAND ", which needs " OPENCODE_OLDEST_VERSION
                                                  " or newer"};
    return opencode_refuse_start(cli_refusal(message, 3, "update it with `" OPENCODE_BINARY " upgrade`"));
}

/** The exit code of a refusal or a stop; 0 for an OpenCode that is new enough or whose version nobody can tell. */
static int check_version(const opencode_start *start) {
    spisor_program_answer known;
    wait_for_version(start);
    if (!spisor_program_look_at_answer(start->version, &known)) {
        return opencode_refuse_start(NULL);
    }
    const char *version = cJSON_GetStringValue(known.value);
    int code = version != NULL && opencode_is_too_old(version) ? refuse_too_old(version) : cli_stop_code();
    spisor_program_free_answer(&known);
    return code;
}

static int run_when_new_enough(opencode_start *start, int (*run)(opencode_start *start)) {
    int code = check_version(start);
    return code != 0 ? code : run(start);
}

static int run_in_layers(opencode_start *start) {
    opencode_front_door front_door = opencode_look_for_front_door(start->layers);
    if (front_door == OPENCODE_FRONT_DOOR_NOT_INSTALLED) {
        return refuse_without_front_door();
    }
    if (front_door == OPENCODE_FRONT_DOOR_UNKNOWN) {
        return refuse_unknown_front_door();
    }
    if (front_door == OPENCODE_FRONT_DOOR_OFF) {
        spisor_program_say(start->program,
                           "OpenCode starts with its own providers alone: you switched off " FRONT_DOOR_PLUGIN
                           ", which brings in those you set up for " LOADER_COMMAND,
                           "switch it on under `oc loader plugins`");
    }
    int code = run_unstopped(start);
    say_again(start);
    return code;
}

static int run_beside_providers(opencode_start *start) {
    const runtime_layers_caller caller = {sizeof caller, start->program, say, end_wait_when_stopped};
    cJSON *refusal = NULL;
    cli_take_stops();
    spisor_program_layers_outcome outcome = opencode_open_layers(start->program, 0, &caller, &start->layers, &refusal);
    int code = outcome == SPISOR_PROGRAM_LAYERS_FAILED ? opencode_refuse_start(refusal) : cli_stop_code();
    if (outcome == SPISOR_PROGRAM_LAYERS_FORMED) {
        code = code != 0 ? code : run_when_new_enough(start, run_in_layers);
        opencode_close_layers(start->layers);
    }
    cli_give_stops_back();
    return code;
}

/* What a launch around this one left. */

/** The names as a list with commas, freed; NULL when memory runs out. */
static char *listed(const cJSON *names) {
    char *list = spisor_memory_duplicate_text("");
    const cJSON *name;
    cJSON_ArrayForEach(name, names) {
        const char *parts[] = {list, name == names->child ? "" : ", ", name->valuestring};
        char *longer = list == NULL ? NULL : spisor_joined_text(parts, 3);
        spisor_memory_release(list);
        list = longer;
    }
    return list;
}

/** Tells the variables OpenCode gets as the program around this one had them; 0 when memory runs out. */
static int say_what_is_kept(const opencode_start *start) {
    static const char UNREADABLE[] = "What the program around this one changed in the environment cannot be read, so OpenCode "
                                     "gets every variable as it is here";
    if (start->users.is_note_unreadable) {
        spisor_program_say(start->program, UNREADABLE, "start " LOADER_COMMAND " in a terminal of its own");
        return 1;
    }
    if (cJSON_GetArraySize(start->users.kept) == 0) {
        return 1;
    }
    char *names = listed(start->users.kept);
    const char *parts[] = {"OpenCode gets these variables as the program around this one set them, which noted only their names: ",
                           names};
    char *said = names == NULL ? NULL : spisor_joined_text(parts, 2);
    if (said != NULL) {
        spisor_program_say(start->program, said, "start " LOADER_COMMAND " in a terminal of its own to have your own");
    }
    spisor_memory_release(said);
    spisor_memory_release(names);
    return said != NULL;
}

/* What was typed. */

/** The words OpenCode gets, freed: those typed, and that it is to have a server of its own where they leave that open. */
static cJSON *arguments_of(start_words read, int count, const char *const *words) {
    cJSON *arguments = cJSON_CreateStringArray(words, count);
    cJSON *own_service = read.kind == START_IN_THE_SERVICE ? cJSON_CreateString(OPENCODE_OWN_SERVICE) : NULL;
    if (read.kind != START_IN_THE_SERVICE || cJSON_InsertItemInArray(arguments, read.own_service_at, own_service)) {
        return arguments;
    }
    cJSON_Delete(own_service);
    cJSON_Delete(arguments);
    return NULL;
}

/** Runs OpenCode beside the user's providers, or where they are already, once its version is asked for. */
static int run_with_session(opencode_start *start, start_kind kind) {
    cJSON *refusal = NULL;
    if (kind == START_ELSEWHERE) {
        spisor_program_say(start->program, "OpenCode uses the server you named, and the providers that server has", NULL);
        return run_when_new_enough(start, run_opencode);
    }
    return opencode_mend_entry(start->program, start->users.variables, &refusal) ? run_beside_providers(start)
                                                                                 : opencode_refuse_start(refusal);
}

static int run_read(opencode_start *start, start_kind kind) {
    if (kind == START_NO_SESSION) {
        return run_opencode(start);
    }
    const spisor_program_asked_place place = {start->binary, start->users.variables, NULL, NULL, overlook};
    start->version = spisor_program_open_asker(&place, &OPENCODE_VERSION);
    if (start->version == NULL) {
        return opencode_refuse_start(NULL);
    }
    (void)spisor_program_ask(start->version, NULL);
    int code = run_with_session(start, kind);
    spisor_program_close_asker(start->version);
    return code;
}

/** @implNote What was typed is not repeated in a refusal, since it may be a secret. */
int opencode_launch(spisor_program *program, const char *binary, int count, const char *const *words) {
    cJSON *refusal = NULL;
    start_words read = read_start_words(count, words);
    opencode_start start = {.program = program,
                            .binary = binary,
                            .arguments = arguments_of(read, count, words),
                            .launch = {LOADER_ID, LOADER_COMMAND, spisor_program_environment(program), 0}};
    int is_ready = start.arguments != NULL &&
                   spisor_program_find_users_environment(program, &start.launch, &start.users, &refusal) && say_what_is_kept(&start);
    cli_outlive_readers();
    int code = is_ready ? run_read(&start, read.kind) : opencode_refuse_start(refusal);
    spisor_program_free_users_environment(&start.users);
    cJSON_Delete(start.arguments);
    return code;
}
