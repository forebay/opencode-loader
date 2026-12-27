#include "loader_world.h"

/**
 * @file
 * The keeper as OpenCode's entry starts it: with a pipe as its input and the id of OpenCode, read by its output. Its
 * layers are the stand-in, which is told by files what to do and writes down what it was asked.
 */

#define SUITE "keeper"
#define WAITING_WORD "--wait"
#define WAITING_MILLISECONDS 300000
#define SAID_MILLISECONDS 60000
#define LEAVING_TEXT "1500"
#define LEAVING_FOREVER "600000"
#define INTERRUPTED_CODE 130
#define ID_SIZE 32

#if defined(_WIN32)
typedef HANDLE held_end;
#else
typedef int held_end;
#endif

static const char *own_path;

/** A keeper, what it is kept for and the end of its input that OpenCode holds. Its output is a file unless named. */
typedef struct kept {
    host_world world;
    child_process application;
    held_end input;
    char input_path[1200];
    char output_path[1200];
    program run;
} kept;

#if defined(_WIN32)

static void hold_input(kept *keeper, const char *label) {
    snprintf(keeper->input_path, sizeof keeper->input_path, "\\\\.\\pipe\\keeper-test-%lu-%s",
             (unsigned long)GetCurrentProcessId(), label);
    keeper->input = CreateNamedPipeA(keeper->input_path, PIPE_ACCESS_OUTBOUND, PIPE_TYPE_BYTE, 1, 0, 0, 0, NULL);
    CHECK(keeper->input != INVALID_HANDLE_VALUE);
}

static void end_input(kept *keeper) {
    CloseHandle(keeper->input);
}

/** Has the keeper write into a pipe that this process reads. */
static held_end hold_output(kept *keeper) {
    snprintf(keeper->output_path, sizeof keeper->output_path, "%s-output", keeper->input_path);
    held_end output = CreateNamedPipeA(keeper->output_path, PIPE_ACCESS_INBOUND, PIPE_TYPE_BYTE, 1, 0, 4096, 0, NULL);
    CHECK(output != INVALID_HANDLE_VALUE);
    return output;
}

static void drop_output(held_end output) {
    CloseHandle(output);
}

/** Ctrl+C as a terminal sends it, which this process has to share the console of the keeper for. */
static void interrupt_keeper(const kept *keeper) {
    FreeConsole();
    CHECK(AttachConsole((DWORD)keeper->run.child.pid));
    SetConsoleCtrlHandler(NULL, TRUE);
    CHECK(GenerateConsoleCtrlEvent(CTRL_C_EVENT, 0));
    runtime_pause_milliseconds(200);
    FreeConsole();
    SetConsoleCtrlHandler(NULL, FALSE);
}

/** Ends OpenCode and leaves it as its parent does that never asks for its end. */
static void end_application_unreaped(const kept *keeper) {
    CHECK(TerminateProcess(keeper->application.handle, 9));
}

/** Has the programs this one starts hear Ctrl+C, which one started in the background passes on being deaf to. */
static void let_programs_be_interrupted(void) {
    SetConsoleCtrlHandler(NULL, FALSE);
}

#else

static void hold_input(kept *keeper, const char *label) {
    snprintf(keeper->input_path, sizeof keeper->input_path, "%s/%s.input", keeper->world.base.root, label);
    CHECK(mkfifo(keeper->input_path, 0600) == 0);
    keeper->input = open(keeper->input_path, O_RDWR | O_CLOEXEC);
    CHECK(keeper->input >= 0);
}

static void end_input(kept *keeper) {
    close(keeper->input);
}

/** Has the keeper write into a pipe that this process reads. */
static held_end hold_output(kept *keeper) {
    snprintf(keeper->output_path, sizeof keeper->output_path, "%s/keeper.output", keeper->world.base.root);
    CHECK(mkfifo(keeper->output_path, 0600) == 0);
    held_end output = open(keeper->output_path, O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    CHECK(output >= 0);
    return output;
}

static void drop_output(held_end output) {
    close(output);
}

static void interrupt_keeper(const kept *keeper) {
    CHECK(kill((pid_t)keeper->run.child.pid, SIGINT) == 0);
}

/** Ends OpenCode and leaves it as its parent does that never asks for its end. */
static void end_application_unreaped(const kept *keeper) {
    CHECK(kill((pid_t)keeper->application.pid, SIGKILL) == 0);
}

static void let_programs_be_interrupted(void) {
    signal(SIGINT, SIG_DFL);
}

#endif

static void tell(const kept *keeper, const char *name, const char *text) {
    char path[64];
    snprintf(path, sizeof path, "stand-in/%s", name);
    write_in(keeper->world.base.state, path, text);
}

/** What the stand-in was asked, freed; empty for nothing. */
static char *asked_of(const kept *keeper) {
    char *text = text_in(keeper->world.base.state, "stand-in/asked");
    return text == NULL ? copy_text("") : text;
}

static void expect_asked(const kept *keeper, const char *expected, const char *label) {
    char *asked = asked_of(keeper);
    check_text(asked, expected, label);
    spisor_memory_release(asked);
}

/** Expects the stand-in to have been opened, told to hold for OpenCode, and then what leaving says. */
static void expect_held(const kept *keeper, const char *leaving, const char *label) {
    char expected[128];
    snprintf(expected, sizeof expected, "opened\nheld for %ld\n%s", keeper->application.pid, leaving);
    expect_asked(keeper, expected, label);
}

/** The loader at program_path installed, and an OpenCode that runs. */
static void prepare_keeper(kept *keeper, const char *label, const char *program_path) {
    const char *arguments[] = {WAITING_WORD};
    memset(keeper, 0, sizeof *keeper);
    start_opencode_world(&keeper->world, SUITE, label, program_path);
    put_opencode(&keeper->world);
    expect_install(&keeper->world, 0, NULL, label);
    keeper->application = start_child(own_path, arguments, 1, 0, NULL);
    CHECK(keeper->application.pid != 0);
    tell(keeper, "serving", "{}");
    hold_input(keeper, label);
}

/** Starts the starter with the NULL-ended arguments and the file at input as its input, in a console of its own. */
static void start_with_input(kept *keeper, const char *const *arguments, const char *input) {
    host_world *world = &keeper->world;
    char label[32];
    snprintf(label, sizeof label, "run-%d", ++world->runs);
    prepare_program(&keeper->run, world->streams, label);
    snprintf(keeper->run.in_path, sizeof keeper->run.in_path, "%s", input);
    if (keeper->output_path[0] != 0) {
        snprintf(keeper->run.out_path, sizeof keeper->run.out_path, "%s", keeper->output_path);
    }
    char *starter = starter_path_of(world);
    cJSON *list = strings_of(arguments);
    cJSON *environment = world_environment(world);
    program_start(&keeper->run, starter, list, environment, world->base.root, 0);
    cJSON_Delete(environment);
    cJSON_Delete(list);
    spisor_memory_release(starter);
}

static void start_keeper_reading(kept *keeper, const char *input) {
    char id[ID_SIZE];
    snprintf(id, sizeof id, "%ld", keeper->application.pid);
    const char *arguments[] = {LOADER, "session", "--for", id, NULL};
    start_with_input(keeper, arguments, input);
}

static void start_keeper(kept *keeper) {
    start_keeper_reading(keeper, keeper->input_path);
}

/** What the file at path holds, freed, its lines ended as the keeper wrote them and not as Windows has them. */
static char *lines_of(const char *path) {
    char *text = read_text_file(path);
    char *kept = text;
    for (const char *at = text; *at != 0; at++) {
        if (*at != '\r') {
            *kept++ = *at;
        }
    }
    *kept = 0;
    return text;
}

static int is_in_file(const char *path, const char *text, double milliseconds) {
    double since = runtime_now_milliseconds();
    for (;;) {
        char *now = lines_of(path);
        int is_there = strcmp(now, text) == 0;
        spisor_memory_release(now);
        if (is_there || runtime_now_milliseconds() - since > milliseconds) {
            return is_there;
        }
        runtime_pause_milliseconds(20);
    }
}

/** Expects the keeper to have said said, no more and no less, within the time it may take. */
static void expect_said(const kept *keeper, const char *said, const char *label) {
    if (!is_in_file(keeper->run.out_path, said, SAID_MILLISECONDS)) {
        char *out = lines_of(keeper->run.out_path);
        char *err = read_text_file(keeper->run.err_path);
        fprintf(stderr, "%s: said \"%s\", expected \"%s\": %s\n", label, out, said, err);
        spisor_memory_release(err);
        spisor_memory_release(out);
        check_failures++;
    }
}

static size_t looks_of(const kept *keeper) {
    char *looks = text_in(keeper->world.base.state, "stand-in/looks");
    size_t count = looks == NULL ? 0 : strlen(looks);
    spisor_memory_release(looks);
    return count;
}

/**
 * Waits for a look that began after this was called and for what the keeper made of it, which the next look follows.
 */
static void await_a_look(const kept *keeper, const char *label) {
    size_t awaited = looks_of(keeper) + 2;
    double since = runtime_now_milliseconds();
    while (looks_of(keeper) < awaited && runtime_now_milliseconds() - since < SAID_MILLISECONDS) {
        runtime_pause_milliseconds(20);
    }
    if (looks_of(keeper) < awaited) {
        fprintf(stderr, "%s: the keeper looks no more\n", label);
        check_failures++;
    }
}

/** Expects the keeper to say nothing beyond said once it looked after its layers. */
static void expect_only_said(const kept *keeper, const char *said, const char *label) {
    await_a_look(keeper, label);
    expect_said(keeper, said, label);
}

static void await_opening(const kept *keeper) {
    char *path = runtime_joined(keeper->world.base.state, "stand-in/asked");
    CHECK(is_in_file(path, "opening\n", SAID_MILLISECONDS));
    spisor_memory_release(path);
}

static void expect_end(kept *keeper, int code, const char *said, const char *label) {
    int answered = program_finish(&keeper->run, START_TIMEOUT);
    char *out = lines_of(keeper->run.out_path);
    if (answered != code || strcmp(out, said) != 0) {
        fprintf(stderr, "%s: ended with %d and \"%s\", expected %d and \"%s\": %s\n", label, answered, out, code, said,
                keeper->run.err);
        check_failures++;
    }
    spisor_memory_release(out);
}

static void finish_keeper(kept *keeper) {
    program_free(&keeper->run);
    kill_child(&keeper->application);
    release_child(&keeper->application);
    finish_world(&keeper->world);
}

static void it_says_ready_once_and_ends_with_its_input(void) {
    kept keeper;
    prepare_keeper(&keeper, "input", KEEPING_LOADER_PATH);
    tell(&keeper, "leaving", LEAVING_TEXT);
    start_keeper(&keeper);
    expect_said(&keeper, "ready\n", "once it holds them");
    expect_held(&keeper, "", "once it is ready");
    expect_only_said(&keeper, "ready\n", "while nothing changes");
    end_input(&keeper);
    expect_end(&keeper, 0, "ready\n", "by its input");
    expect_held(&keeper, "left in their time\n", "by its input");
    finish_keeper(&keeper);
}

/** A layer warns from the thread that opens and from one that watches, and the entry reads both as errors. */
static void what_a_layer_warns_of_goes_to_the_errors(void) {
    kept keeper;
    prepare_keeper(&keeper, "warned", KEEPING_LOADER_PATH);
    start_keeper(&keeper);
    expect_said(&keeper, "ready\n", "with layers that warn");
    end_input(&keeper);
    expect_end(&keeper, 0, "ready\n", "with layers that warn");
    expect_contains(keeper.run.err, "a layer warns as it opens", "from the thread that opens");
    expect_contains(keeper.run.err, "a layer warns while it runs", "from the thread that watches");
    expect_contains(keeper.run.err, "\nfix: look at the layer", "what mends it, on a line of its own");
    finish_keeper(&keeper);
}

static void it_says_what_serves_anew_and_what_serves_elsewhere(void) {
    kept keeper;
    prepare_keeper(&keeper, "changed", KEEPING_LOADER_PATH);
    tell(&keeper, "serving", "{\"one\": 1}");
    start_keeper(&keeper);
    expect_said(&keeper, "ready\n", "with one that serves");
    expect_only_said(&keeper, "ready\n", "with the same one");
    tell(&keeper, "serving", "{\"one\": 1, \"two\": 1}");
    expect_said(&keeper, "ready\nchanged\n", "a second one");
    tell(&keeper, "serving", "{\"one\": 2, \"two\": 1}");
    expect_said(&keeper, "ready\nchanged\nchanged\n", "the first one elsewhere");
    tell(&keeper, "serving", "{\"one\": 2}");
    expect_only_said(&keeper, "ready\nchanged\nchanged\n", "the second one gone");
    tell(&keeper, "serving", "");
    expect_only_said(&keeper, "ready\nchanged\nchanged\n", "while it cannot be told");
    tell(&keeper, "serving", "{\"one\": 2, \"two\": 1}");
    expect_said(&keeper, "ready\nchanged\nchanged\nchanged\n", "the second one back");
    end_input(&keeper);
    expect_end(&keeper, 0, "ready\nchanged\nchanged\nchanged\n", "after the changes");
    finish_keeper(&keeper);
}

/** Something OpenCode started may hold the keeper's input open longer than OpenCode runs. */
static void it_ends_with_opencode(void) {
    kept keeper;
    prepare_keeper(&keeper, "application", KEEPING_LOADER_PATH);
    tell(&keeper, "leaving", LEAVING_TEXT);
    start_keeper(&keeper);
    expect_said(&keeper, "ready\n", "beside OpenCode");
    kill_child(&keeper.application);
    expect_end(&keeper, 0, "ready\n", "by OpenCode");
    expect_held(&keeper, "left in their time\n", "by OpenCode");
    end_input(&keeper);
    finish_keeper(&keeper);
}

/** The system keeps the id of a process that ended until its parent asks, which some never do. */
static void it_ends_with_an_opencode_nobody_reaped(void) {
    kept keeper;
    prepare_keeper(&keeper, "unreaped", KEEPING_LOADER_PATH);
    start_keeper(&keeper);
    expect_said(&keeper, "ready\n", "beside an OpenCode nobody reaps");
    end_application_unreaped(&keeper);
    expect_end(&keeper, 0, "ready\n", "by an OpenCode nobody reaped");
    expect_held(&keeper, "left in their time\n", "by an OpenCode nobody reaped");
    end_input(&keeper);
    finish_keeper(&keeper);
}

static void a_signal_ends_it_and_waits_for_no_layer(void) {
    kept keeper;
    prepare_keeper(&keeper, "signal", KEEPING_LOADER_PATH);
    tell(&keeper, "leaving", LEAVING_FOREVER);
    start_keeper(&keeper);
    expect_said(&keeper, "ready\n", "before the signal");
    interrupt_keeper(&keeper);
    expect_end(&keeper, INTERRUPTED_CODE, "ready\n", "by a signal");
    expect_held(&keeper, "left at once\n", "by a signal");
    end_input(&keeper);
    finish_keeper(&keeper);
}

static void it_holds_on_when_nobody_reads_it(void) {
    kept keeper;
    prepare_keeper(&keeper, "unread", KEEPING_LOADER_PATH);
    held_end output = hold_output(&keeper);
    start_keeper(&keeper);
    await_a_look(&keeper, "before its reader goes");
    drop_output(output);
    tell(&keeper, "serving", "{\"one\": 1}");
    await_a_look(&keeper, "with a change nobody reads");
    await_a_look(&keeper, "after a change nobody reads");
    expect_held(&keeper, "", "while nobody reads it");
    end_input(&keeper);
    CHECK(program_wait(&keeper.run, START_TIMEOUT));
    CHECK(keeper.run.exit_code == 0);
    expect_held(&keeper, "left in their time\n", "with its input, unread");
    finish_keeper(&keeper);
}

/** The end of the input asks the wait that opens for its end and leaves a layer that leaves its time. */
static void its_input_ends_an_opening_and_no_leaving(void) {
    kept keeper;
    prepare_keeper(&keeper, "opening-input", KEEPING_LOADER_PATH);
    tell(&keeper, "opens", "wait");
    tell(&keeper, "leaving", LEAVING_TEXT);
    start_keeper(&keeper);
    await_opening(&keeper);
    end_input(&keeper);
    expect_end(&keeper, 0, "", "its input over while it opens");
    CHECK(keeper.run.err[0] == 0);
    expect_asked(&keeper, "opening\nleft in their time\n", "its input over while it opens");
    finish_keeper(&keeper);
}

static void a_signal_ends_an_opening_and_a_leaving(void) {
    kept keeper;
    prepare_keeper(&keeper, "opening-signal", KEEPING_LOADER_PATH);
    tell(&keeper, "opens", "wait");
    tell(&keeper, "leaving", LEAVING_FOREVER);
    start_keeper(&keeper);
    await_opening(&keeper);
    interrupt_keeper(&keeper);
    expect_end(&keeper, INTERRUPTED_CODE, "", "a signal while it opens");
    expect_asked(&keeper, "opening\nleft at once\n", "a signal while it opens");
    end_input(&keeper);
    finish_keeper(&keeper);
}

/** A signal that comes once the input is over still ends what leaves. */
static void a_signal_ends_a_leaving_its_input_began(void) {
    kept keeper;
    prepare_keeper(&keeper, "leaving-signal", KEEPING_LOADER_PATH);
    tell(&keeper, "leaving", LEAVING_FOREVER);
    start_keeper(&keeper);
    expect_said(&keeper, "ready\n", "before its input is over");
    end_input(&keeper);
    runtime_pause_milliseconds(1000);
    interrupt_keeper(&keeper);
    expect_end(&keeper, INTERRUPTED_CODE, "ready\n", "a signal while they leave");
    expect_held(&keeper, "left at once\n", "a signal while they leave");
    finish_keeper(&keeper);
}

static void layers_that_do_not_open_are_refused(void) {
    kept keeper;
    prepare_keeper(&keeper, "refused", KEEPING_LOADER_PATH);
    tell(&keeper, "opens", "refuse");
    start_keeper(&keeper);
    expect_end(&keeper, 1, "", "layers that do not open");
    expect_contains(keeper.run.err, "the stand-in opens nothing", "layers that do not open");
    end_input(&keeper);
    finish_keeper(&keeper);
}

/** What went wrong is told although nobody needs the layers any more: only a stop is none. */
static void layers_that_break_as_they_are_stopped_are_refused(void) {
    kept keeper;
    prepare_keeper(&keeper, "broken", KEEPING_LOADER_PATH);
    tell(&keeper, "opens", "break");
    start_keeper(&keeper);
    await_opening(&keeper);
    end_input(&keeper);
    expect_end(&keeper, 1, "", "layers that break");
    expect_contains(keeper.run.err, "the stand-in opens nothing", "layers that break");
    finish_keeper(&keeper);
}

static void it_keeps_nothing_for_nobody(void) {
    kept keeper;
    prepare_keeper(&keeper, "nobody", KEEPING_LOADER_PATH);
    start_keeper_reading(&keeper, "");
    expect_end(&keeper, 1, "", "its input over from the start");
    expect_contains(keeper.run.err, "its input is closed", "its input over from the start");
    program_free(&keeper.run);
    kill_child(&keeper.application);
    start_keeper(&keeper);
    expect_end(&keeper, 0, "", "OpenCode gone from the start");
    CHECK(keeper.run.err[0] == 0);
    expect_asked(&keeper, "", "for nobody");
    end_input(&keeper);
    finish_keeper(&keeper);
}

static void it_has_to_be_told_for_whom(void) {
    static const char *const MISUSES[][5] = {{LOADER, "session", NULL},
                                             {LOADER, "session", "--for", NULL},
                                             {LOADER, "session", "--for", "0", NULL},
                                             {LOADER, "session", "--for", "12x", NULL},
                                             {LOADER, "session", "--of", "12", NULL}};
    kept keeper;
    prepare_keeper(&keeper, "misused", KEEPING_LOADER_PATH);
    for (size_t index = 0; index < sizeof MISUSES / sizeof *MISUSES; index++) {
        start_with_input(&keeper, MISUSES[index], keeper.input_path);
        expect_end(&keeper, 2, "", "misused");
        expect_contains(keeper.run.err, "--for", "misused");
        program_free(&keeper.run);
        end_input(&keeper);
        char label[ID_SIZE];
        snprintf(label, sizeof label, "misused-%d", (int)index);
        hold_input(&keeper, label);
    }
    start_keeper(&keeper);
    expect_said(&keeper, "ready\n", "used rightly");
    end_input(&keeper);
    expect_end(&keeper, 0, "ready\n", "used rightly");
    finish_keeper(&keeper);
}

static void the_loader_that_is_shipped_cannot_keep_yet(void) {
    kept keeper;
    prepare_keeper(&keeper, "shipped", LOADER_PATH);
    start_keeper(&keeper);
    expect_end(&keeper, 1, "", "the shipped loader");
    expect_contains(keeper.run.err, "cannot run the providers beside OpenCode yet", "the shipped loader");
    end_input(&keeper);
    finish_keeper(&keeper);
}

typedef struct keeper_case {
    const char *name;
    void (*prove)(void);
} keeper_case;

#define CASE(function) {#function, function}

int main(int count, char **arguments) {
    static const keeper_case CASES[] = {
        CASE(it_says_ready_once_and_ends_with_its_input),
        CASE(what_a_layer_warns_of_goes_to_the_errors),
        CASE(it_says_what_serves_anew_and_what_serves_elsewhere),
        CASE(it_ends_with_opencode),
        CASE(it_ends_with_an_opencode_nobody_reaped),
        CASE(a_signal_ends_it_and_waits_for_no_layer),
        CASE(it_holds_on_when_nobody_reads_it),
        CASE(its_input_ends_an_opening_and_no_leaving),
        CASE(a_signal_ends_an_opening_and_a_leaving),
        CASE(a_signal_ends_a_leaving_its_input_began),
        CASE(layers_that_do_not_open_are_refused),
        CASE(layers_that_break_as_they_are_stopped_are_refused),
        CASE(it_keeps_nothing_for_nobody),
        CASE(it_has_to_be_told_for_whom),
        CASE(the_loader_that_is_shipped_cannot_keep_yet),
    };
    own_path = arguments[0];
    if (count > 1 && strcmp(arguments[1], WAITING_WORD) == 0) {
        runtime_pause_milliseconds(WAITING_MILLISECONDS);
        return 0;
    }
    let_programs_be_interrupted();
    for (size_t index = 0; index < sizeof CASES / sizeof *CASES; index++) {
        if (count < 2 || strcmp(arguments[1], CASES[index].name) == 0) {
            CASES[index].prove();
        }
    }
    return check_summary("keeper_test");
}
