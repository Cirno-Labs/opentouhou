#pragma once

#include "core/base/result.h"

// Runs other programs and captures their output, for tools that shell
// out to an external command.

// Runs the program at args[0] with the arguments args, a list that ends
// with nullptr, and waits until it ends. On success, output holds its
// standard output, NUL-terminated, and status its exit status; Mem_Free
// releases output. On failure, output is nullptr.
RESULT Process_Run(const char *const *args, char **output, int *status);
