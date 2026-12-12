#include "replay/retail/retail.h"

// Runs retail th09 1.50a on the retail backend as th09retail.exe.

int main(int argc, char **argv)
{
    const RETAIL_PROGRAM program = {
        .exe = "th09.exe",
        .exe_sha1 = "89c8fdef84d25b2ee8bbd2026f8a343d7ef57c03",
        .dll = "th09retail.dll",
    };
    return Retail_Launch(&program, argc, argv);
}
