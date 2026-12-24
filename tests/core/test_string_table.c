#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/base/utils.h"
#include "core/io/reader.h"
#include "core/text/string_table.h"
#include "core/vfs.h"

#include <string.h>

typedef struct {
    VFS_SOURCE base;
    const char *text;
    const ALLOCATOR *allocator;
} M_SOURCE;

static const char *const m_Keys[] = { "TITLE", "SCORE", "NOTE" };

static const char m_Lowest[] =
    "# The title\n"
    "TITLE\tEastern \\\\ Dream\n"
    "\n"
    "SCORE\tScore %8d\r\n"
    "NOTE\tline one\\nline\\ttwo";

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    return strcmp(path, STRING_TABLE_PATH) == 0;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    const M_SOURCE *const file = (const M_SOURCE *)source;
    Reader_OpenBuffer(out, file->text, strlen(file->text), path);
    return OK;
}

static void M_List(
    const VFS_SOURCE *const source, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
}

static void M_Close(VFS_SOURCE *const source)
{
    const M_SOURCE *const file = (const M_SOURCE *)source;
    Allocator_Free(file->allocator, source, sizeof(M_SOURCE));
}

static const VFS_SOURCE_FUNCS m_Funcs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
};

static void M_Mount(
    VFS *const vfs, const ALLOCATOR *const allocator, const char *const text,
    const int32_t priority)
{
    M_SOURCE *const source = Allocator_AllocZ(allocator, sizeof(*source));
    source->base.funcs = &m_Funcs;
    source->base.name = priority == 0 ? "program" : "mod";
    source->text = text;
    source->allocator = allocator;
    Vfs_MountSource(vfs, "", &source->base, priority);
}

// Loads the copies of lowest and, unless nullptr, above into texts.
static RESULT M_Load(
    TEST_ALLOCATOR *const test, const char *const lowest,
    const char *const above, const char **const texts,
    STRING_TABLE **const storage)
{
    VFS *const vfs = Vfs_Create(&test->allocator);
    if (lowest != nullptr) {
        M_Mount(vfs, &test->allocator, lowest, 0);
    }
    if (above != nullptr) {
        M_Mount(vfs, &test->allocator, above, 10);
    }
    const RESULT result =
        StringTable_Load(vfs, m_Keys, 3, &test->allocator, texts, storage);
    Vfs_Destroy(vfs);
    return result;
}

TEST(the_lowest_copy_gives_every_text_with_its_escapes)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    CHECK(Result_Log(
        M_Load(&test, m_Lowest, nullptr, texts, &storage), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(texts[0], "Eastern \\ Dream");
    CHECK_EQ_STR(texts[1], "Score %8d");
    CHECK_EQ_STR(texts[2], "line one\nline\ttwo");
    StringTable_Free(storage);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(a_copy_above_replaces_the_keys_it_gives)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    const char *const above = "#\tcomment with a tab\nSCORE\tPoints %d\n";
    CHECK(Result_Log(
        M_Load(&test, m_Lowest, above, texts, &storage), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(texts[0], "Eastern \\ Dream");
    CHECK_EQ_STR(texts[1], "Points %d");
    StringTable_Free(storage);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(set_replaces_a_text_and_skips_unknown_keys_and_other_conversions)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    const char *const above = "SCORE\tPoints %d\n";
    CHECK(Result_Log(
        M_Load(&test, m_Lowest, above, texts, &storage), LOG_LEVEL_ERROR));
    const STRING_TABLE_OVERRIDE entries[] = {
        { "SCORE", "Top %d", "top.txt", 1 },
        { "SCORE", "Last %d", "top.txt", 2 },
        { "SCORE", "Bad %s", "top.txt", 3 },
        { "NONE", "Unknown", "top.txt", 4 },
    };
    for (size_t i = 0; i < ARRAY_SIZE(entries); i++) {
        StringTable_Set(storage, &entries[i], texts);
    }
    CHECK_EQ_STR(texts[0], "Eastern \\ Dream");
    CHECK_EQ_STR(texts[1], "Last %d");
    StringTable_Free(storage);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(a_copy_above_skips_unknown_keys_and_other_conversions)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    const char *const above =
        "LIVES\tLives\n"
        "SCORE\tPoints %s\n"
        "TITLE\tbad \\q escape\n"
        "NOTE no tab\n";
    CHECK(Result_Log(
        M_Load(&test, m_Lowest, above, texts, &storage), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(texts[0], "Eastern \\ Dream");
    CHECK_EQ_STR(texts[1], "Score %8d");
    CHECK_EQ_STR(texts[2], "line one\nline\ttwo");
    StringTable_Free(storage);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(a_copy_skips_a_bom_and_keeps_escaped_carriage_returns)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    const char *const above = "\xEF\xBB\xBFTITLE\tends in \\r\r\n";
    CHECK(Result_Log(
        M_Load(&test, m_Lowest, above, texts, &storage), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(texts[0], "ends in \r");
    StringTable_Free(storage);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(a_copy_above_keeps_the_first_text_of_a_repeated_key)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    const char *const above = "SCORE\tFirst %d\nSCORE\tSecond %d\n";
    CHECK(Result_Log(
        M_Load(&test, m_Lowest, above, texts, &storage), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(texts[1], "First %d");
    StringTable_Free(storage);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(a_repeated_key_in_the_lowest_copy_fails)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    char *const lowest = Str_Format("%s\nTITLE\tagain\n", m_Lowest);
    const RESULT result = M_Load(&test, lowest, nullptr, texts, &storage);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "line 6: TITLE") != nullptr);
    Result_Ignore(result);
    Mem_Free(lowest);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(a_key_missing_from_the_lowest_copy_fails)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    const char *const lowest = "TITLE\tDream\nSCORE\t%d\n";
    const RESULT result = M_Load(&test, lowest, m_Lowest, texts, &storage);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "no text for NOTE") != nullptr);
    Result_Ignore(result);
    CHECK(storage == nullptr);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(an_unknown_key_in_the_lowest_copy_fails)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    const RESULT result =
        M_Load(&test, "LIVES\tLives\n", nullptr, texts, &storage);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "line 1: LIVES") != nullptr);
    Result_Ignore(result);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(no_copy_at_all_fails)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    const char *texts[3] = { nullptr };
    STRING_TABLE *storage;
    const RESULT result = M_Load(&test, nullptr, nullptr, texts, &storage);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "not found") != nullptr);
    Result_Ignore(result);
    CHECK_EQ_INT(test.live_blocks, 0);
}
