#ifndef STAND_IN_TERMINAL_H
#define STAND_IN_TERMINAL_H

#if defined(_WIN32)
#define STAND_IN_TERMINAL_API __declspec(dllexport)
#else
#define STAND_IN_TERMINAL_API __attribute__((visibility("default")))
#endif

STAND_IN_TERMINAL_API const void *terminal_pages_table(void);
STAND_IN_TERMINAL_API const char *terminal_pages_contracts(void);

#endif
