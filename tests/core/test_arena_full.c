#include "core/base/arena.h"

#include <stdlib.h>

int main(void)
{
    ARENA arena;
    Arena_Create(&arena, "test", 256);
    Arena_Alloc(&arena, 200);
    Arena_Alloc(&arena, 57);
    Arena_Free(&arena);
    return EXIT_SUCCESS;
}
