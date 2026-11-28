#include "th02/assets/demos.h"

#include "core/base/assert.h"

#include <string.h>

RESULT Demos_Read(READER *const reader, DEMO_RECORD *const out)
{
    memset(out, 0, sizeof(*out));
    MUST(Reader_Result(reader));
    FAIL_IF(
        Reader_Remaining(reader) != DEMO_INPUT_COUNT * 2,
        "Invalid demo recording size");
    for (size_t i = 0; i < DEMO_INPUT_COUNT; i++) {
        out->keys[i] = Reader_ReadU16(reader);
    }
    const RESULT result = Reader_Result(reader);
    if (!IS_OK(result)) {
        memset(out, 0, sizeof(*out));
    }
    return result;
}

RESULT Demos_Load(VFS *const files, DEMO_RECORD out[3])
{
    static const char *const paths[] = { "demo1.rec", "demo2.rec",
                                         "demo3.rec" };
    memset(out, 0, sizeof(*out) * 3);
    RESULT result = OK;
    for (size_t i = 0; i < ARRAY_SIZE(paths); i++) {
        READER reader;
        result = Vfs_Open(files, paths[i], VFS_IN_MEMORY, &reader);
        if (!IS_OK(result)) {
            break;
        }
        result = Demos_Read(&reader, &out[i]);
        Reader_Close(&reader);
        if (!IS_OK(result)) {
            break;
        }
    }
    if (!IS_OK(result)) {
        memset(out, 0, sizeof(*out) * 3);
    }
    return result;
}
