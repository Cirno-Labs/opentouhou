#include "tests/tha1_builder.h"
#include "th11/data.h"

#include "core/base/memory.h"

#include <stdio.h>

#ifdef _WIN32
    #include <fcntl.h>
    #include <io.h>
#endif

int main(int argc, char **argv)
{
#ifdef _WIN32
    if (_setmode(_fileno(stdout), _O_BINARY) == -1) {
        return 2;
    }
#endif
    uint8_t binary[4096];
    for (size_t i = 0; i < sizeof(binary); i++) {
        binary[i] = (uint8_t)(i + i / 256);
    }
    const THA1_BUILDER_FILE file = {
        .name = argc > 1 ? "authored.bin" : "th11_0100a.ver",
        .data = binary,
        .size = sizeof(binary),
        .raw = true,
    };
    size_t size;
    uint8_t *const data =
        Tha1Builder_Build(&file, 1, g_DataFormat.context, &size);
    const bool written = fwrite(data, 1, size, stdout) == size;
    Allocator_Free(&g_HeapAllocator, data, size);
    return written && fflush(stdout) == 0 ? 0 : 2;
}
