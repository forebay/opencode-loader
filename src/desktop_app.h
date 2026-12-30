#ifndef DESKTOP_APP_H
#define DESKTOP_APP_H

/**
 * Whether program, for a link the file it leads to, is OpenCode's desktop app, which opens a window whatever it is told. It is
 * known by files of its package beside it, as starting it to ask would open that window. 0 for no, and with
 * *out_of_memory set when memory runs out.
 *
 * @implNote An AppImage has nothing beside it, so one that is named as the command is taken for the command line.
 */
int opencode_is_desktop_app(const char *program, int *out_of_memory);

#endif
