#include "tests/test.h"
#include "th09/data.h"
#include "th09/replay.h"

#include "core/base/memory.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"
#include "core/vfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static RESULT M_Decode(
    const uint8_t *const bytes, const size_t size, REPLAY_FILE **const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    const RESULT result = Replay_Load(&reader, out);
    Reader_Close(&reader);
    return result;
}

static uint8_t *M_Encode(const REPLAY_FILE *const file, size_t *const size)
{
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    CHECK(Result_Log(Replay_Write(&writer, file), LOG_LEVEL_ERROR));
    uint8_t *const bytes = Writer_TakeBuffer(&writer, size);
    Result_Ignore(Writer_Close(&writer));
    return bytes;
}

// Decodes size bytes of the replay name and writes them back, which must
// give the same bytes. Returns whether both steps work.
static bool M_RoundTrips(
    const char *const name, const uint8_t *const bytes, const size_t size)
{
    REPLAY_FILE *file = nullptr;
    if (!Result_Log(M_Decode(bytes, size, &file), LOG_LEVEL_ERROR)) {
        TEST_FAIL("%s does not decode", name);
        return false;
    }
    size_t written_size = 0;
    uint8_t *const written = M_Encode(file, &written_size);
    size_t same = 0;
    while (same < size && same < written_size && written[same] == bytes[same]) {
        same++;
    }
    const bool equal = same == size && written_size == size;
    if (!equal) {
        TEST_FAIL(
            "%s writes back %zu bytes for %zu, first change at 0x%zx", name,
            written_size, size, same);
    }
    Mem_Free(written);
    Replay_Free(file);
    return equal;
}

// Returns the folder of the retail data that $TH09_DATA names, or skips
// the test when it is unset.
static const char *M_GetRetailDir(void)
{
    const char *const dir = getenv("TH09_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH09_DATA names no folder of th09 1.50a");
    }
    return dir;
}

TEST(the_demo_replays_of_th09_dat_write_back_unchanged)
{
    const char *const dir = M_GetRetailDir();
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    for (int32_t i = 0; i < 3; i++) {
        char name[32];
        snprintf(name, sizeof(name), "demo/demorpy%d.rpy", i);
        READER reader;
        CHECK(Result_Log(
            Vfs_Open(Host_GetFiles(), name, VFS_IN_MEMORY, &reader),
            LOG_LEVEL_ERROR));
        const size_t size = Reader_Remaining(&reader);
        uint8_t *const bytes =
            Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
        Reader_Close(&reader);
        CHECK(M_RoundTrips(name, bytes, size));
        Mem_Free(bytes);
    }
    NullHost_CloseFiles();
}

// Decodes every replay in $TH09_DATA/replay and writes each back.
TEST(the_saved_replays_write_back_unchanged)
{
    const char *const dir = M_GetRetailDir();
    char replays[1024];
    snprintf(replays, sizeof(replays), "%s/replay", dir);
    FILE_LIST list;
    if (!Result_Ignore(File_ListDir(replays, &g_HeapAllocator, &list))) {
        TEST_SKIP("TH09_DATA holds no replay folder");
    }
    int32_t count = 0;
    for (int32_t i = 0; i < list.count; i++) {
        const char *const name = list.items[i];
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".rpy") != 0) {
            continue;
        }
        char path[1100];
        snprintf(path, sizeof(path), "%s/%s", replays, name);
        READER reader;
        CHECK(IS_OK(Reader_OpenFile(&reader, path)));
        const size_t size = Reader_Remaining(&reader);
        uint8_t *const bytes =
            Reader_ReadAlloc(&reader, size, &g_HeapAllocator);
        Reader_Close(&reader);
        M_RoundTrips(name, bytes, size);
        Mem_Free(bytes);
        count++;
    }
    File_FreeList(&list);
    printf("%d replays\n", count);
}
