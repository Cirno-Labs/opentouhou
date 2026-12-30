#include "replay/retail/retail.h"

// Runs the pinned TH11 1.00a original through the canonical retail backend.
int main(int argc, char **argv)
{
    const RETAIL_PROGRAM program = {
        .exe = "th11.exe",
        .exe_sha1 = "2b1ce5fbfd2d4480b709fcfc5e75c280f518a951",
        .dll = "th11retail.dll",
    };
    return Retail_Launch(&program, argc, argv);
}
