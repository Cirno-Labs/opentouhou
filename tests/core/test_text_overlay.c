#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/text/text_overlay.h"
#include "core/vfs.h"

#include <string.h>

typedef struct {
    VFS_SOURCE base;
    const char *path;
    const char *text;
    const ALLOCATOR *allocator;
} M_SOURCE;

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    const M_SOURCE *const file = (const M_SOURCE *)source;
    return strcmp(path, file->path) == 0;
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
    source->base.name = priority == 0 ? "low" : "high";
    source->path = "op/_music.txt.lines";
    source->text = text;
    source->allocator = allocator;
    Vfs_MountSource(vfs, "", &source->base, priority);
}

TEST(the_highest_copy_gives_the_text_of_each_unit)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    M_Mount(vfs, &test.allocator, "0.0\tlow\n", 0);
    const char *const high =
        "\xEF\xBB\xBF# notes\n"
        "0.0\tA Dream \\\\ More\r\n"
        "\n"
        "3.12\ttwo\\nlines";
    M_Mount(vfs, &test.allocator, high, 10);
    TEXT_OVERLAY *overlay = nullptr;
    CHECK(Result_Log(
        TextOverlay_Load(vfs, "OP/_MUSIC.TXT", &test.allocator, &overlay),
        LOG_LEVEL_ERROR));
    CHECK(overlay != nullptr);
    CHECK_EQ_STR(TextOverlay_Find(overlay, "0.0"), "A Dream \\ More");
    CHECK_EQ_STR(TextOverlay_Find(overlay, "3.12"), "two\nlines");
    CHECK(TextOverlay_Find(overlay, "3.1") == nullptr);
    TextOverlay_Free(overlay);
    Vfs_Destroy(vfs);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(a_file_without_an_overlay_gives_none)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    M_Mount(vfs, &test.allocator, "0\tother\n", 0);
    TEXT_OVERLAY *overlay = nullptr;
    CHECK(Result_Log(
        TextOverlay_Load(vfs, "op/_ude.txt", &test.allocator, &overlay),
        LOG_LEVEL_ERROR));
    CHECK(overlay == nullptr);
    CHECK(TextOverlay_Find(overlay, "0") == nullptr);
    TextOverlay_Free(overlay);
    Vfs_Destroy(vfs);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(malformed_lines_are_skipped)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const char *const text =
        "1\tfirst\n"
        "1\trepeated\n"
        "2 no tab\n"
        "3\tbad \\q escape\n"
        "TITLE\tnot a unit\n"
        "4.\ttrailing dot\n"
        "5..1\tdouble dot\n"
        "6.1\tkept\n";
    M_Mount(vfs, &test.allocator, text, 0);
    TEXT_OVERLAY *overlay = nullptr;
    CHECK(Result_Log(
        TextOverlay_Load(vfs, "op/_music.txt", &test.allocator, &overlay),
        LOG_LEVEL_ERROR));
    CHECK_EQ_STR(TextOverlay_Find(overlay, "1"), "first");
    CHECK(TextOverlay_Find(overlay, "2") == nullptr);
    CHECK(TextOverlay_Find(overlay, "3") == nullptr);
    CHECK(TextOverlay_Find(overlay, "TITLE") == nullptr);
    CHECK(TextOverlay_Find(overlay, "4.") == nullptr);
    CHECK(TextOverlay_Find(overlay, "5..1") == nullptr);
    CHECK_EQ_STR(TextOverlay_Find(overlay, "6.1"), "kept");
    TextOverlay_Free(overlay);
    Vfs_Destroy(vfs);
    CHECK_EQ_INT(test.live_blocks, 0);
}
