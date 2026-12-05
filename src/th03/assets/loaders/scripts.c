#include "th03/assets/loaders/scripts.h"

#include <string.h>

static RESULT M_Parse(READER *const reader, FORMATIONS *const out)
{
    while (Reader_Remaining(reader) >= 2) {
        const uint16_t count = Reader_ReadU16(reader);
        if (count == 0) {
            return OK;
        }
        FAIL_IF(
            count > 16 || out->count >= 24,
            "ENEDAT formation capacity exceeded");
        FORMATION *const formation = &out->items[out->count++];
        formation->count = (uint8_t)count;
        for (size_t i = 0; i < count; i++) {
            ENEMY_SCRIPT *const script = &formation->scripts[i];
            script->size = Reader_ReadU8(reader);
            script->data = Reader_Borrow(reader, script->size);
            MUST(Reader_Result(reader));
        }
    }
    return FAIL("ENEDAT terminator missing");
}

RESULT Scripts_LoadFormations(
    READER *const reader, const ALLOCATOR *const allocator,
    FORMATIONS *const out)
{
    memset(out, 0, sizeof(*out));
    const uint16_t length = Reader_ReadU16(reader);
    const uint16_t reserved = Reader_ReadU16(reader);
    MUST(Reader_Result(reader));
    FAIL_IF(
        reserved != 0 || length > Reader_Remaining(reader),
        "Invalid ENEDAT header");
    uint8_t *const storage = Reader_ReadAlloc(reader, length, allocator);
    MUST(Reader_Result(reader));
    FORMATIONS formations = { .storage = storage, .storage_size = length };
    READER payload;
    Reader_OpenBuffer(&payload, storage, length, nullptr);
    const RESULT result = M_Parse(&payload, &formations);
    Reader_Close(&payload);
    if (!IS_OK(result)) {
        Allocator_Free(allocator, storage, length);
        return result;
    }
    *out = formations;
    return OK;
}

void Scripts_FreeFormations(
    FORMATIONS *const formations, const ALLOCATOR *const allocator)
{
    if (formations->storage != nullptr) {
        Allocator_Free(
            allocator, (void *)formations->storage, formations->storage_size);
    }
    memset(formations, 0, sizeof(*formations));
}
