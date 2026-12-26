#ifndef NEED_H
#define NEED_H

/**
 * @file
 * Whether anybody still needs this process, which keeps something for an application that is not its child: until the
 * application ends, or this process's input does, which the system closes too when whoever holds its other end is
 * killed.
 */

/** Whether process, an id above zero, runs. */
int opencode_is_running(double process);

/** Whether nobody holds the other end of the input, or it is no pipe and at its end. */
int opencode_is_input_over(void);

/** Waits from now on, in threads that live as long as this process, for both ends; 0 when no thread could start. */
int opencode_await_ends(double application);

/** Whether one of them came, asked from any thread. */
int opencode_is_unneeded(void);

#endif
