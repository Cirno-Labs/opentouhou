#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/th11/th11_data.h"
#include "th11/data.h"
#include "th11/player/shot_type.h"

#include "core/archive.h"
#include "core/base/memory.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

#define M_LISTS_OFFSET 0x268
#define M_SHOT_SIZE 0x34
#define M_LIST_LIMIT 25

typedef struct {
    const char *name;
    int32_t lists;
    int32_t shots;
    int32_t power_levels;
    int32_t power_unit;
    float speed;
    float speed_diagonal;
} M_RETAIL;

static uint8_t m_Bytes[4096];
static size_t m_Size;
static size_t m_Offsets[M_LIST_LIMIT];
static const SHOT_TYPE m_Empty = {};
static const size_t m_TruncatedSizes[] = { 0, 1, 2, 0x20, 0x267, 0x268, 0x277 };
static const uint32_t m_InvalidOffsets[] = { 0, 0x268, 0x277, UINT32_MAX };
static const size_t m_CallbackOffsets[] = { 36, 40, 44, 48 };
static const int32_t m_ListCounts[] = { 1, 10, 18, 25 };
static const M_RETAIL m_Retail[] = {
    { "pl00a.sht", 10, 60, 4, 20, 4.5f, 3.18198061f },
    { "pl00b.sht", 10, 40, 4, 20, 4.5f, 3.18198061f },
    { "pl00c.sht", 10, 80, 4, 20, 4.5f, 3.18198061f },
    { "pl01a.sht", 18, 324, 8, 12, 5.0f, 3.53553391f },
    { "pl01b.sht", 25, 122, 4, 20, 5.0f, 3.53553391f },
    { "pl01c.sht", 10, 40, 4, 20, 5.0f, 3.53553391f },
};

static void M_WriteU16(const size_t offset, const uint16_t value)
{
    m_Bytes[offset] = (uint8_t)value;
    m_Bytes[offset + 1] = (uint8_t)(value >> 8);
}

static void M_WriteU32(const size_t offset, const uint32_t value)
{
    for (size_t i = 0; i < 4; i++) {
        m_Bytes[offset + i] = (uint8_t)(value >> (i * 8));
    }
}

static void M_WriteF32(const size_t offset, const float value)
{
    uint32_t bits;
    memcpy(&bits, &value, sizeof(bits));
    M_WriteU32(offset, bits);
}

static void M_Build(const int32_t list_count)
{
    memset(m_Bytes, 0, sizeof(m_Bytes));
    M_WriteU16(0, 0x1234);
    M_WriteU16(2, (uint16_t)list_count);
    M_WriteF32(4, 3.25f);
    M_WriteF32(8, 24.5f);
    M_WriteF32(12, 16.75f);
    M_WriteF32(0x10, 4.5f);
    M_WriteF32(0x14, 2.25f);
    M_WriteF32(0x18, 3.125f);
    M_WriteF32(0x1c, 1.625f);
    M_WriteU32(0x20, 8);
    M_WriteU32(0x24, 100);
    for (int32_t i = 0; i < SHOT_OPTION_PLACE_COUNT; i++) {
        M_WriteF32(0x28 + (size_t)i * 8, i + 0.25f);
        M_WriteF32(0x2c + (size_t)i * 8, -i - 0.5f);
    }
    m_Size = M_LISTS_OFFSET + (size_t)list_count * 8;
    for (int32_t i = 0; i < list_count; i++) {
        const size_t at = m_Size;
        m_Offsets[i] = at;
        M_WriteU32(M_LISTS_OFFSET + (size_t)i * 8, (uint32_t)at);
        M_WriteU32(M_LISTS_OFFSET + (size_t)i * 8 + 4, UINT32_MAX);
        m_Bytes[at] = 3;
        m_Bytes[at + 1] = 0xfe;
        M_WriteU16(at + 2, (uint16_t)-123);
        M_WriteF32(at + 4, 1.25f);
        M_WriteF32(at + 8, -2.5f);
        M_WriteF32(at + 12, 4.75f);
        M_WriteF32(at + 16, 5.125f);
        M_WriteF32(at + 20, 1000.0f);
        M_WriteF32(at + 24, 9.5f);
        m_Bytes[at + 28] = (uint8_t)(i % 9);
        m_Bytes[at + 29] = 0xfe;
        M_WriteU16(at + 30, (uint16_t)(i + 2));
        M_WriteU16(at + 32, (uint16_t)-2);
        M_WriteU16(at + 34, (uint16_t)-1);
        M_WriteU32(at + 36, (uint32_t)(i % SHOT_FIRE_COUNT));
        M_WriteU32(at + 40, (uint32_t)((i + 1) % SHOT_MOVE_COUNT));
        m_Size += M_SHOT_SIZE;
        m_Bytes[m_Size++] = 0xff;
    }
}

static RESULT M_Read(SHOT_TYPE *const out)
{
    READER reader;
    Reader_OpenBuffer(&reader, m_Bytes, m_Size, "authored.sht");
    const RESULT result = Player_ReadShotType(&reader, out);
    Reader_Close(&reader);
    return result;
}

static void M_CheckEmpty(const SHOT_TYPE *const shot_type)
{
    CHECK(memcmp(shot_type, &m_Empty, sizeof(*shot_type)) == 0);
}

static void M_CheckFailure(void)
{
    SHOT_TYPE shot_type;
    memset(&shot_type, 0xa5, sizeof(shot_type));
    CHECK(!IS_OK(M_Read(&shot_type)));
    M_CheckEmpty(&shot_type);
    Player_FreeShotType(&shot_type);
    M_CheckEmpty(&shot_type);
}

TEST(reads_header_and_every_partner_coordinate_without_recomputing_speeds)
{
    M_Build(10);
    SHOT_TYPE shot_type;
    CHECK(Result_Log(M_Read(&shot_type), LOG_LEVEL_ERROR));
    CHECK(shot_type.hit_width == 3.25f);
    CHECK(shot_type.graze_width == 24.5f);
    CHECK(shot_type.item_width == 16.75f);
    CHECK(shot_type.speed == 4.5f);
    CHECK(shot_type.speed_focused == 2.25f);
    CHECK(shot_type.speed_diagonal == 3.125f);
    CHECK(shot_type.speed_diagonal_focused == 1.625f);
    CHECK_EQ_INT(shot_type.power_levels, 8);
    CHECK_EQ_INT(shot_type.power_unit, 100);
    for (int32_t i = 0; i < SHOT_OPTION_PLACE_COUNT; i++) {
        CHECK(shot_type.options[i].x == i + 0.25f);
        CHECK(shot_type.options[i].y == -i - 0.5f);
    }
    Player_FreeShotType(&shot_type);
    M_CheckEmpty(&shot_type);
}

TEST(preserves_variable_list_order_signed_fields_and_callback_indices)
{
    for (size_t n = 0; n < sizeof(m_ListCounts) / sizeof(*m_ListCounts); n++) {
        const int32_t count = m_ListCounts[n];
        M_Build(count);
        SHOT_TYPE shot_type;
        CHECK(Result_Log(M_Read(&shot_type), LOG_LEVEL_ERROR));
        CHECK_EQ_INT(shot_type.list_count, count);
        for (int32_t i = 0; i < shot_type.list_count; i++) {
            CHECK_EQ_INT(shot_type.lists[i].count, 1);
            const SHOT *const shot = &shot_type.lists[i].shots[0];
            CHECK_EQ_INT(shot->period, 3);
            CHECK_EQ_INT(shot->phase, -2);
            CHECK_EQ_INT(shot->damage, -123);
            CHECK(shot->offset_x == 1.25f);
            CHECK(shot->offset_y == -2.5f);
            CHECK(shot->width == 4.75f);
            CHECK(shot->height == 5.125f);
            CHECK(shot->angle == 1000.0f);
            CHECK(shot->speed == 9.5f);
            CHECK_EQ_INT(shot->option, i % 9);
            CHECK_EQ_INT(shot->kind, 0xfe);
            CHECK_EQ_INT(shot->script, i + 2);
            CHECK_EQ_INT(shot->hit_script, -2);
            CHECK_EQ_INT(shot->sound, -1);
            CHECK_EQ_INT(shot->on_fire, i % SHOT_FIRE_COUNT);
            CHECK_EQ_INT(shot->on_update, (i + 1) % SHOT_MOVE_COUNT);
            CHECK_EQ_INT(shot->other_callback, 0);
            CHECK_EQ_INT(shot->on_hit, 0);
        }
        Player_FreeShotType(&shot_type);
    }
}

TEST(accepts_single_byte_negative_terminators_and_empty_or_shared_lists)
{
    M_Build(3);
    m_Bytes[m_Offsets[0]] = 0x80;
    M_WriteU32(M_LISTS_OFFSET + 8, (uint32_t)m_Offsets[0]);
    m_Bytes[m_Size - 1] = 0x81;
    SHOT_TYPE shot_type;
    CHECK(Result_Log(M_Read(&shot_type), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(shot_type.lists[0].count, 0);
    CHECK_EQ_INT(shot_type.lists[1].count, 0);
    CHECK_EQ_INT(shot_type.lists[2].count, 1);
    Player_FreeShotType(&shot_type);
    Player_FreeShotType(&shot_type);
    M_CheckEmpty(&shot_type);
}

TEST(owns_lists_after_the_reader_buffer_changes)
{
    M_Build(2);
    SHOT_TYPE shot_type;
    CHECK(Result_Log(M_Read(&shot_type), LOG_LEVEL_ERROR));
    memset(m_Bytes, 0, sizeof(m_Bytes));
    CHECK_EQ_INT(shot_type.lists[1].shots[0].script, 3);
    CHECK(shot_type.options[71].x == 71.25f);
    Player_FreeShotType(&shot_type);
}

TEST(rejects_truncated_headers_and_directories_without_retaining_state)
{
    for (size_t i = 0; i < sizeof(m_TruncatedSizes) / sizeof(*m_TruncatedSizes);
         i++) {
        M_Build(2);
        m_Size = m_TruncatedSizes[i];
        M_CheckFailure();
    }
    M_Build(1);
    M_WriteU16(2, UINT16_MAX);
    M_CheckFailure();
}

TEST(rejects_offsets_in_headers_and_outside_the_file)
{
    M_Build(2);
    for (size_t i = 0; i < sizeof(m_InvalidOffsets) / sizeof(*m_InvalidOffsets);
         i++) {
        M_WriteU32(M_LISTS_OFFSET + 8, m_InvalidOffsets[i]);
        M_CheckFailure();
    }
    M_WriteU32(M_LISTS_OFFSET + 8, (uint32_t)m_Size);
    M_CheckFailure();
}

TEST(rejects_missing_terminators_and_partial_descriptors)
{
    M_Build(1);
    m_Size--;
    M_CheckFailure();
    M_Build(1);
    m_Size -= 8;
    M_CheckFailure();
}

TEST(rejects_zero_period_and_invalid_option_indices)
{
    M_Build(2);
    const size_t at = m_Offsets[1];
    m_Bytes[at] = 0;
    M_CheckFailure();
    m_Bytes[at] = 1;
    m_Bytes[at + 28] = 0xff;
    M_CheckFailure();
    m_Bytes[at + 28] = 9;
    M_CheckFailure();
}

TEST(rejects_out_of_domain_callbacks_after_reading_an_earlier_list)
{
    for (size_t i = 0;
         i < sizeof(m_CallbackOffsets) / sizeof(*m_CallbackOffsets); i++) {
        M_Build(2);
        M_WriteU32(m_Offsets[1] + m_CallbackOffsets[i], UINT32_MAX);
        M_CheckFailure();
    }
    M_Build(1);
    M_WriteU32(m_Offsets[0] + 36, 5);
    M_CheckFailure();
    M_WriteU32(m_Offsets[0] + 36, 0);
    M_WriteU32(m_Offsets[0] + 40, 5);
    M_CheckFailure();
    M_WriteU32(m_Offsets[0] + 40, 0);
    M_WriteU32(m_Offsets[0] + 44, 1);
    M_CheckFailure();
    M_WriteU32(m_Offsets[0] + 44, 0);
    M_WriteU32(m_Offsets[0] + 48, 1);
    M_CheckFailure();
}

TEST(rejects_invalid_power_limits_and_empty_directories)
{
    M_Build(1);
    M_WriteU16(2, 0);
    M_CheckFailure();
    M_Build(1);
    M_WriteU32(0x20, UINT32_MAX);
    M_CheckFailure();
    M_WriteU32(0x20, 9);
    M_CheckFailure();
    M_WriteU32(0x20, 8);
    M_WriteU32(0x24, 0);
    M_CheckFailure();
    M_WriteU32(0x24, UINT32_MAX);
    M_CheckFailure();
    M_WriteU32(0x24, INT32_MAX);
    M_CheckFailure();
}

TEST(loads_through_files_and_clears_a_missing_file_output)
{
    char *const directory = TestDir_Prepare("shot_type");
    M_Build(18);
    Th11Data_WriteFile(directory, "authored.sht", m_Bytes, m_Size);
    Th11Data_OpenFiles(directory);
    SHOT_TYPE shot_type;
    CHECK(Result_Log(
        Player_LoadShotType("authored.sht", &shot_type), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(shot_type.list_count, 18);
    Player_FreeShotType(&shot_type);
    memset(&shot_type, 0xa5, sizeof(shot_type));
    CHECK(!IS_OK(Player_LoadShotType("missing.sht", &shot_type)));
    M_CheckEmpty(&shot_type);
    Th11Data_Unmount();
    Mem_Free(directory);
}

TEST(loads_every_retail_shot_type_from_the_actual_archive_inventory)
{
    READER reader;
    CHECK(Result_Log(Th11Data_OpenRetailArchive(&reader), LOG_LEVEL_ERROR));
    ARCHIVE *archive;
    CHECK(Result_Log(
        Archive_Open(&g_DataFormat, &reader, &g_HeapAllocator, &archive),
        LOG_LEVEL_ERROR));
    CHECK(Result_Log(Th11Data_MountRetail(), LOG_LEVEL_ERROR));
    int32_t files = 0;
    int32_t shots = 0;
    uint32_t found = 0;
    for (int32_t i = 0; i < Archive_GetCount(archive); i++) {
        const char *const name =
            ArchiveEntry_GetName(Archive_GetEntry(archive, i));
        const size_t length = strlen(name);
        if (length < 4 || strcmp(name + length - 4, ".sht") != 0) {
            continue;
        }
        SHOT_TYPE shot_type;
        if (!Result_Log(
                Player_LoadShotType(name, &shot_type), LOG_LEVEL_ERROR)) {
            TEST_FAIL("cannot load retail shot type %s", name);
            continue;
        }
        files++;
        const M_RETAIL *expected = nullptr;
        for (size_t j = 0; j < sizeof(m_Retail) / sizeof(*m_Retail); j++) {
            if (strcmp(name, m_Retail[j].name) == 0) {
                found |= 1u << j;
                expected = &m_Retail[j];
            }
        }
        int32_t file_shots = 0;
        for (int32_t list = 0; list < shot_type.list_count; list++) {
            file_shots += shot_type.lists[list].count;
        }
        shots += file_shots;
        CHECK(expected != nullptr);
        if (expected != nullptr) {
            CHECK_EQ_INT(shot_type.list_count, expected->lists);
            CHECK_EQ_INT(file_shots, expected->shots);
            CHECK_EQ_INT(shot_type.power_levels, expected->power_levels);
            CHECK_EQ_INT(shot_type.power_unit, expected->power_unit);
            CHECK(shot_type.speed == expected->speed);
            CHECK(shot_type.speed_diagonal == expected->speed_diagonal);
            CHECK(shot_type.speed_focused == 2.0f);
            CHECK(shot_type.speed_diagonal_focused == 1.41421354f);
        }
        printf(
            "%s: %d lists, %d shots, levels %d, unit %d, speeds %.9g %.9g %.9g "
            "%.9g\n",
            name, shot_type.list_count, file_shots, shot_type.power_levels,
            shot_type.power_unit, shot_type.speed, shot_type.speed_focused,
            shot_type.speed_diagonal, shot_type.speed_diagonal_focused);
        Player_FreeShotType(&shot_type);
        M_CheckEmpty(&shot_type);
    }
    CHECK_EQ_INT(files, 6);
    CHECK_EQ_INT(found, 0x3f);
    CHECK_EQ_INT(shots, 666);
    printf("SHT inventory: %d files loaded, %d shots\n", files, shots);
    Th11Data_Unmount();
    Archive_Close(archive);
}
