#pragma once

#include "core/base/utils.h"

#include <stdio.h>

// Writes messages to the standard error stream, and to the log file when
// one is set, one line each, with the level and the source position.

typedef enum {
    LOG_LEVEL_DEBUG,
    LOG_LEVEL_INFO,
    LOG_LEVEL_WARNING,
    LOG_LEVEL_ERROR,
} LOG_LEVEL;

#define LOG_DEBUG(...)                                                         \
    Log_Message(LOG_LEVEL_DEBUG, __FILE__, __LINE__, __VA_ARGS__)
#define LOG_INFO(...)                                                          \
    Log_Message(LOG_LEVEL_INFO, __FILE__, __LINE__, __VA_ARGS__)
#define LOG_WARNING(...)                                                       \
    Log_Message(LOG_LEVEL_WARNING, __FILE__, __LINE__, __VA_ARGS__)
#define LOG_ERROR(...)                                                         \
    Log_Message(LOG_LEVEL_ERROR, __FILE__, __LINE__, __VA_ARGS__)

// Logs a message, runs the fatal handler and aborts the program.
#define LOG_FATAL(...) Log_Fatal(__FILE__, __LINE__, __VA_ARGS__)

// Receives a fatal error before the program aborts: the message without
// its level, and its source position.
typedef void (*LOG_FATAL_HANDLER)(
    const char *message, const char *file, int line);

// Sets the function that Log_Fatal runs after it writes the message and
// before it aborts the program, or none for nullptr. The handler runs at
// most once.
void Log_SetFatalHandler(LOG_FATAL_HANDLER handler);

// Sets the stream that each line is also written to, flushed line by line,
// or none for nullptr. The log never closes the file.
void Log_SetFile(FILE *file);

// Sets the lowest level that is written; the default is LOG_LEVEL_INFO.
void Log_SetMinLevel(LOG_LEVEL level);
LOG_LEVEL Log_GetMinLevel(void);

// Writes one message with a printf-style format. The LOG_ macros call it with
// the source position.
PRINTF_FORMAT(4, 5)
void Log_Message(
    LOG_LEVEL level, const char *file, int line, const char *fmt, ...);

// Writes one message regardless of the minimum level, runs the fatal
// handler and aborts the program.
PRINTF_FORMAT(3, 4)
[[noreturn]] void Log_Fatal(const char *file, int line, const char *fmt, ...);
