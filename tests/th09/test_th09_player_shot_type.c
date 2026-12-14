#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th09/th09_data.h"
#include "th09/data.h"
#include "th09/player.h"

#include "core/base/memory.h"
#include "core/base/utils.h"
#include "core/host.h"
#include "core/host/null.h"
#include "core/io/reader.h"
#include "core/math/common.h"
#include "core/vfs.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

// Returns Th09Data_WriteSht's file, read into memory, and its size in
// size.
static uint8_t *M_TestFile(const char *const case_name, size_t *const size)
{
    char *const directory = TestDir_Prepare(case_name);
    Th09Data_WriteSht(directory, "test.sht");
    Th09Data_OpenFiles(directory);
    READER reader;
    CHECK(Result_Log(
        Vfs_Open(Host_GetFiles(), "test.sht", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    *size = Reader_Remaining(&reader);
    uint8_t *const bytes = Mem_Alloc(*size);
    Reader_ReadBytes(&reader, bytes, *size);
    Reader_Close(&reader);
    Th09Data_Unmount();
    Mem_Free(directory);
    return bytes;
}

static RESULT M_Read(
    const uint8_t *const bytes, const size_t size, SHOT_TYPE *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, bytes, size, nullptr);
    const RESULT result = Player_ReadShotType(&reader, out);
    Reader_Close(&reader);
    return result;
}

// Returns whether the file fails to read and leaves out empty.
static bool M_Rejects(const uint8_t *const bytes, const size_t size)
{
    SHOT_TYPE out;
    const bool failed = !Result_Ignore(M_Read(bytes, size, &out));
    return failed && out.tables == nullptr && out.table_count == 0;
}

TEST(reads_the_header_and_every_shot)
{
    size_t size = 0;
    uint8_t *const bytes = M_TestFile("reads", &size);
    SHOT_TYPE out;
    CHECK(Result_Log(M_Read(bytes, size, &out), LOG_LEVEL_ERROR));
    CHECK(out.hitbox_size == TH09_DATA_SHT_HITBOX);
    CHECK(out.graze_size == TH09_DATA_SHT_GRAZE);
    CHECK(out.near_size == TH09_DATA_SHT_NEAR);
    CHECK(out.speed == TH09_DATA_SHT_SPEED);
    CHECK(out.speed_focused == TH09_DATA_SHT_SPEED_FOCUSED);
    const float diagonal = sinf(MATH_QUARTER_PI);
    CHECK(out.speed_diagonal == diagonal * TH09_DATA_SHT_SPEED);
    CHECK(out.charge_speed == 1.0f);
    CHECK(out.charge_frames == 60.0f);
    CHECK_EQ_INT(out.table_count, 2);
    for (int32_t i = 0; i < out.table_count; i++) {
        CHECK_EQ_INT(out.tables[i].count, 1);
        const SHOT *const shot = &out.tables[i].shots[0];
        CHECK_EQ_INT(shot->damage, TH09_DATA_SHT_DAMAGE);
        CHECK_EQ_INT(shot->sound, -1);
        CHECK(shot->speed == 8.0f);
        CHECK(shot->fire == nullptr && shot->hit == nullptr);
    }
    Player_FreeShotType(&out);
    CHECK(out.tables == nullptr && out.table_count == 0);
    Mem_Free(bytes);
}

TEST(rejects_fewer_than_two_tables)
{
    size_t size = 0;
    uint8_t *const bytes = M_TestFile("one_table", &size);
    bytes[2] = 1;
    CHECK(M_Rejects(bytes, size));
    Mem_Free(bytes);
}

TEST(rejects_a_short_header_or_table_list)
{
    size_t size = 0;
    uint8_t *const bytes = M_TestFile("short", &size);
    CHECK(M_Rejects(bytes, 0x40));
    CHECK(M_Rejects(bytes, 0x42c + 8));
    Mem_Free(bytes);
}

TEST(rejects_a_callback_index_past_its_table)
{
    size_t size = 0;
    uint8_t *const bytes = M_TestFile("callback", &size);
    // The first shot's fire index, after the header and the table list.
    bytes[0x42c + 2 * 8 + 0x28] = SHOT_FIRE_COUNT;
    CHECK(M_Rejects(bytes, size));
    Mem_Free(bytes);
}

TEST(loads_a_shot_type_through_the_files)
{
    char *const directory = TestDir_Prepare("load");
    Th09Data_WriteSht(directory, "pl00.sht");
    Th09Data_OpenFiles(directory);
    SHOT_TYPE out;
    CHECK(Result_Log(Player_LoadShotType("pl00.sht", &out), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(out.table_count, 2);
    Player_FreeShotType(&out);
    CHECK(!Result_Ignore(Player_LoadShotType("pl01.sht", &out)));
    CHECK(out.tables == nullptr);
    Th09Data_Unmount();
    Mem_Free(directory);
}

// Loads every character's shot type from the retail data that $TH09_DATA
// names, or skips without it.
TEST(every_retail_shot_type_loads)
{
    const char *const dir = getenv("TH09_DATA");
    if (dir == nullptr || dir[0] == '\0') {
        TEST_SKIP("TH09_DATA names no folder of th09 1.50a");
    }
    CHECK(Result_Log(NullHost_OpenFiles(dir, nullptr), LOG_LEVEL_ERROR));
    CHECK(Result_Log(Data_Mount(), LOG_LEVEL_ERROR));
    for (size_t i = 0; i < ARRAY_SIZE(g_PlayerCharacters); i++) {
        SHOT_TYPE out;
        const char *const path = g_PlayerCharacters[i]->sht_path;
        CHECK(Result_Log(Player_LoadShotType(path, &out), LOG_LEVEL_ERROR));
        CHECK(out.table_count >= 2);
        Player_FreeShotType(&out);
    }
    Th09Data_Unmount();
}
