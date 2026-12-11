#include "tests/test.h"
#include "th08/replay.h"

#include "core/base/memory.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static REPLAY_FILE *M_Decode(const uint8_t *const bytes, const size_t size)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    REPLAY_FILE *file = nullptr;
    const RESULT result = Replay_Load(&reader, &file);
    Reader_Close(&reader);
    if (!IS_OK(result)) {
        Result_Ignore(result);
        return nullptr;
    }
    return file;
}

static uint8_t *M_Encode(const REPLAY_FILE *const file, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(IS_OK(Replay_Write(&writer, file)));
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return bytes;
}

// Decodes every replay in $TH08_REPLAYS and writes each back, which must
// give the same bytes.
TEST(every_retail_replay_decodes_and_writes_back_unchanged)
{
    const char *const dir = getenv("TH08_REPLAYS");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH08_REPLAYS names no folder of th08 replays");
    }
    FILE_LIST list;
    CHECK(IS_OK(File_ListDir(dir, &g_HeapAllocator, &list)));
    int32_t count = 0;
    for (int32_t i = 0; i < list.count; i++) {
        const char *const name = list.items[i];
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".rpy") != 0) {
            continue;
        }
        char path[1024];
        snprintf(path, sizeof(path), "%s/%s", dir, name);
        READER reader;
        CHECK(IS_OK(Reader_OpenFile(&reader, path)));
        const size_t size = Reader_Remaining(&reader);
        uint8_t *const bytes =
            Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
        Reader_Close(&reader);
        REPLAY_FILE *const file = M_Decode(bytes, size);
        if (file == nullptr) {
            TEST_FAIL("%s does not decode", name);
            Mem_Free(bytes);
            continue;
        }
        size_t written_size = 0;
        uint8_t *const written = M_Encode(file, &written_size);
        size_t same = 0;
        while (same < size && same < written_size
               && written[same] == bytes[same]) {
            same++;
        }
        if (same != size || written_size != size) {
            TEST_FAIL(
                "%s writes back %zu bytes for %zu, first change at 0x%zx", name,
                written_size, size, same);
        }
        Mem_Free(written);
        Replay_Free(file);
        Mem_Free(bytes);
        count++;
    }
    File_FreeList(&list);
    CHECK(count > 0);
}
