#include "replay/retail/retail.h"

// Runs retail th08 1.00d on the retail backend as th08retail.exe.

int main(int argc, char **argv)
{
    const RETAIL_PROGRAM program = {
        .exe = "th08.exe",
        .exe_sha1 = "2044fea52667be4f61bcd78efc8f7d63fbbc244f",
        .dll = "th08retail.dll",
    };
    return Retail_Launch(&program, argc, argv);
}
