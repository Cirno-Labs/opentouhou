#include "tests/test.h"
#include "th09/saves.h"

#include "core/base/memory.h"
#include "core/io/file.h"
#include "core/io/reader.h"
#include "core/io/writer.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define M_HEADER_SIZE 0x18
#define M_TH9K_SIZE 12
#define M_GAME_VERSION_SIZE 0x1c

static HIGH_SCORE_LIST m_Lists[SCORE_DIFFICULTY_COUNT][SCORE_CHARACTER_COUNT];

static uint32_t M_Get32(const uint8_t *const data, const int32_t at)
{
    return (uint32_t)data[at] | (uint32_t)data[at + 1] << 8
        | (uint32_t)data[at + 2] << 16 | (uint32_t)data[at + 3] << 24;
}

static RESULT M_ReadFile(const char *const path, SCORE_FILE *const out)
{
    READER reader;
    MUST(Reader_OpenFile(&reader, path));
    const RESULT result = Saves_LoadScoreFile(&reader, out);
    Reader_Close(&reader);
    return result;
}

static RESULT M_ReadBytes(
    const uint8_t *const data, const size_t size, SCORE_FILE *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, data, size, nullptr);
    return Saves_LoadScoreFile(&reader, out);
}

// Finds the order of the three chunks that the original saved in a random
// order. Returns whether each came once.
static bool M_FindOrder(
    const SCORE_FILE *const file, SAVES_CHUNK order[SAVES_CHUNK_COUNT])
{
    const uint32_t magics[] = { HIGH_SCORE_MAGIC, 0x4d4e534c, 0x54534c50 };
    int32_t placed = 0;
    int32_t at = M_HEADER_SIZE;
    while (at + 8 <= file->size && placed <= SAVES_CHUNK_COUNT) {
        const uint32_t magic = M_Get32(file->data, at);
        for (int32_t i = 0; i < SAVES_CHUNK_COUNT; i++) {
            const SAVES_CHUNK chunk = (SAVES_CHUNK)i;
            const bool repeat = placed > 0 && order[placed - 1] == chunk;
            if (magic == magics[i] && !repeat && placed < SAVES_CHUNK_COUNT) {
                order[placed++] = chunk;
            }
        }
        at += (int32_t)(M_Get32(file->data, at + 4) & 0xffff);
    }
    return placed == SAVES_CHUNK_COUNT;
}

// Reads $TH09_DATA/score.dat, a file the original wrote, then writes its
// records again and checks that the unpacked records come back the same.
// The TH9K and game version chunks are left out: the original fills their
// padding from the stack, and the game version chunk names the executable
// that wrote the file.
TEST(the_score_file_of_the_game_round_trips)
{
    const char *const dir = getenv("TH09_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH09_DATA names no folder of th09 1.50a");
    }
    char path[1024];
    snprintf(path, sizeof(path), "%s/score.dat", dir);
    if (!File_Exists(path)) {
        TEST_SKIP("TH09_DATA holds no score.dat");
    }
    SCORE_FILE file;
    CHECK(Result_Log(M_ReadFile(path, &file), LOG_LEVEL_ERROR));
    LAST_NAME last_name;
    PLAY_STATS play_stats = {};
    Saves_LoadHighScoreLists(&file, m_Lists);
    CHECK(Saves_LoadLastName(&file, &last_name));
    Saves_LoadPlayStats(&file, &play_stats);
    SAVES_CHUNK order[SAVES_CHUNK_COUNT] = {};
    CHECK(M_FindOrder(&file, order));
    const SAVES_PROGRESS progress = {
        .last_name = &last_name,
        .play_stats = &play_stats,
    };
    WRITER writer;
    Writer_OpenBuffer(&writer, &g_HeapAllocator, nullptr);
    Saves_WriteScoreFile(
        &writer, &file, m_Lists, &progress, order, file.data[1], file.data[6]);
    size_t size = 0;
    uint8_t *const data = Writer_TakeBuffer(&writer, &size);
    Result_Ignore(Writer_Close(&writer));
    SCORE_FILE again;
    CHECK(Result_Log(M_ReadBytes(data, size, &again), LOG_LEVEL_ERROR));
    Mem_Free(data);
    // The header differs only in the checksum and the packed size, which
    // depend on the LZSS encoder.
    CHECK_EQ_INT(again.size, file.size);
    CHECK(memcmp(again.data, file.data, 2) == 0);
    CHECK(memcmp(again.data + 4, file.data + 4, 0x10) == 0);
    const int32_t start = M_HEADER_SIZE + M_TH9K_SIZE;
    const int32_t end = file.size - M_GAME_VERSION_SIZE;
    const size_t records = (size_t)(end - start);
    CHECK(memcmp(again.data + start, file.data + start, records) == 0);
    CHECK_EQ_INT(M_Get32(file.data, end), 0x4d535256);
    Saves_FreeScoreFile(&again);
    Saves_FreeScoreFile(&file);
}
