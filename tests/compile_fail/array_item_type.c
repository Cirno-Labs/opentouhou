// Compiles as it is, and fails to compile with BREAK defined, because it
// then passes an array an item of another type.
#include "core/base/array.h"
#include "core/base/memory.h"

typedef struct {
    int32_t id;
} SPRITE;

typedef struct {
    float x;
} POINT;

static void M_Use(void)
{
    ARRAY(SPRITE) sprites;
    Array_Create(&sprites, &g_HeapAllocator);
#ifdef BREAK
    Array_Append(&sprites, ((POINT) { 1.0f }));
#else
    Array_Append(&sprites, ((SPRITE) { 1 }));
#endif
    Array_Free(&sprites);
}
