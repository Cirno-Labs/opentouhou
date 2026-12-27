#include "replay/retail/retail.h"

// Runs retail th095 1.02a on the retail backend as th095retail.exe.

int main(int argc, char **argv)
{
    const RETAIL_PROGRAM program = {
        .exe = "th095.exe",
        .exe_sha1 = "83721747012171dd69d442573f8167b856054246",
        .dll = "th095retail.dll",
    };
    return Retail_Launch(&program, argc, argv);
}
