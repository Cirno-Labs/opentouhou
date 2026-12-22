#include "replay/retail/retail.h"

// Runs retail th10 1.00a on the retail backend as th10retail.exe.

int main(int argc, char **argv)
{
    const RETAIL_PROGRAM program = {
        .exe = "th10.exe",
        .exe_sha1 = "a2011f30d6c3ec02cbccc2e457d856ae1b8d9082",
        .dll = "th10retail.dll",
    };
    return Retail_Launch(&program, argc, argv);
}
