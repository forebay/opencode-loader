#ifndef NEED_H
#define NEED_H

/**
 * @file
 * Whether anybody still needs this process, which keeps something for an application that is not its child: until the
 * application ends, or this process's input does, which the system closes too when whoever holds its other end is
 * killed.
 */

/** Notes the application by its id, above zero, and by when it started; whether it runs. */
int opencode_is_there(double process);

/** Whether nobody holds the other end of the input, or it is no pipe and at its end. */
int opencode_is_input_over(void);

/**
 * Waits from now on for the end of the input, in a thread that lives as long as this process; 0 when none could start.
 */
int opencode_await_input(void);

/** Whether the input or the application noted came to its end, asked from any thread. */
int opencode_is_unneeded(void);

#endif
