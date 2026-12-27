#include "othpatch/main.h"
#include "othpatch/version.h"

#include "core/io/path.h"

#include <unistd.h>

int main(const int argc, char **const argv)
{
    FILE *const in = isatty(STDIN_FILENO) ? stdin : nullptr;
    const MAIN_OUTPUT output =
        isatty(STDOUT_FILENO) ? MAIN_OUTPUT_TERMINAL : MAIN_OUTPUT_FILE;
    return Main_Run(
        argc, argv, OTHPATCH_VERSION, Path_GetExeDir(), in, stdout, output);
}
