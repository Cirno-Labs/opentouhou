#include "tests/test.h"
#include "tests/test_allocator.h"

#include "core/base/memory.h"
#include "core/io/reader.h"
#include "core/vfs.h"

#include <string.h>

typedef struct {
    const char *path;
    const char *data;
    size_t size;
    bool can_stream;
} FAKE_ENTRY;

typedef struct {
    VFS_SOURCE base;
    const FAKE_ENTRY *entries;
    int32_t count;
    const ALLOCATOR *allocator;
    int32_t *close_count;
    int32_t *remove_count;
} FAKE_SOURCE;

static const FAKE_ENTRY *M_FindEntry(
    const FAKE_SOURCE *const fake, const char *const path)
{
    for (int32_t i = 0; i < fake->count; i++) {
        if (strcmp(fake->entries[i].path, path) == 0) {
            return &fake->entries[i];
        }
    }
    return nullptr;
}

static bool M_Contains(const VFS_SOURCE *const source, const char *const path)
{
    return M_FindEntry((const FAKE_SOURCE *)source, path) != nullptr;
}

static RESULT M_Open(
    VFS_SOURCE *const source, const char *const path, const VFS_MODE mode,
    READER *const out)
{
    FAKE_SOURCE *const fake = (FAKE_SOURCE *)source;
    const FAKE_ENTRY *const entry = M_FindEntry(fake, path);
    FAIL_IF(entry == nullptr, "%s: not found in %s", path, source->name);
    if (mode == VFS_STREAM && entry->can_stream) {
        Reader_OpenBuffer(out, entry->data, entry->size, nullptr);
        return OK;
    }
    void *const copy = Allocator_Alloc(fake->allocator, entry->size);
    memcpy(copy, entry->data, entry->size);
    Reader_OpenOwnedBuffer(out, copy, entry->size, fake->allocator, nullptr);
    return OK;
}

static void M_List(
    const VFS_SOURCE *const source, const char *const dir,
    void (*const visit)(void *user, const char *name), void *const user)
{
    const FAKE_SOURCE *const fake = (const FAKE_SOURCE *)source;
    const size_t length = strlen(dir);
    for (int32_t i = 0; i < fake->count; i++) {
        const char *const path = fake->entries[i].path;
        const char *const name = length == 0 ? path : path + length + 1;
        const bool in_dir = length == 0
            || (strncmp(path, dir, length) == 0 && path[length] == '/');
        if (in_dir && strchr(name, '/') == nullptr) {
            visit(user, name);
        }
    }
}

static void M_Close(VFS_SOURCE *const source)
{
    FAKE_SOURCE *const fake = (FAKE_SOURCE *)source;
    if (fake->close_count != nullptr) {
        (*fake->close_count)++;
    }
    Allocator_Free(fake->allocator, fake, sizeof(*fake));
}

static const VFS_SOURCE_FUNCS m_Funcs = {
    .contains = M_Contains,
    .open = M_Open,
    .list = M_List,
    .close = M_Close,
};

static VFS_SOURCE *M_CreateFake(
    const ALLOCATOR *const allocator, const char *const name,
    const FAKE_ENTRY *const entries, const int32_t count,
    int32_t *const close_count)
{
    FAKE_SOURCE *const fake = Allocator_AllocZ(allocator, sizeof(*fake));
    fake->base.funcs = &m_Funcs;
    fake->base.name = name;
    fake->entries = entries;
    fake->count = count;
    fake->allocator = allocator;
    fake->close_count = close_count;
    return &fake->base;
}

static bool M_ReadsAs(READER *const reader, const char *const expected)
{
    const size_t size = Reader_Size(reader);
    char *const buffer = Mem_Alloc(size + 1);
    Reader_ReadBytes(reader, buffer, size);
    buffer[size] = '\0';
    const bool matches = strcmp(buffer, expected) == 0;
    Mem_Free(buffer);
    return matches && Result_Ignore(Reader_Result(reader));
}

TEST(a_higher_priority_source_wins)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY low[] = { { "data/a.txt", "low", 3, true } };
    const FAKE_ENTRY high[] = { { "data/a.txt", "high", 4, true } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "low", low, 1, nullptr), 0);
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "high", high, 1, nullptr), 10);

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(vfs, "data/a.txt", VFS_IN_MEMORY, &reader), LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "high"));
    Reader_Close(&reader);
    Vfs_Destroy(vfs);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(a_later_mount_wins_an_equal_priority)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY first[] = { { "data/a.txt", "first", 5, true } };
    const FAKE_ENTRY second[] = { { "data/a.txt", "second", 6, true } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "first", first, 1, nullptr), 5);
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "second", second, 1, nullptr),
        5);

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(vfs, "data/a.txt", VFS_IN_MEMORY, &reader), LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "second"));
    Reader_Close(&reader);
    Vfs_Destroy(vfs);
}

TEST(a_stream_open_never_fails_when_a_source_cannot_stream)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY entries[] = { { "archive/x.dat", "packed", 6, false } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "archive", entries, 1, nullptr),
        0);

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(vfs, "archive/x.dat", VFS_STREAM, &reader), LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "packed"));
    Reader_Close(&reader);
    Vfs_Destroy(vfs);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(destroy_closes_every_source_exactly_once)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY a[] = { { "a.txt", "a", 1, true } };
    const FAKE_ENTRY b[] = { { "b.txt", "b", 1, true } };
    int32_t closed_a = 0;
    int32_t closed_b = 0;
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "a", a, 1, &closed_a), 0);
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "b", b, 1, &closed_b), 1);
    Vfs_Destroy(vfs);
    CHECK_EQ_INT(closed_a, 1);
    CHECK_EQ_INT(closed_b, 1);
    CHECK_EQ_INT(test.live_blocks, 0);
}

static RESULT M_UppercaseHook(
    void *const context, const char *const path, READER *const file)
{
    int32_t *const calls = context;
    (*calls)++;
    const size_t size = Reader_Size(file);
    char *const upper = Mem_Alloc(size);
    Reader_ReadBytes(file, upper, size);
    for (size_t i = 0; i < size; i++) {
        if (upper[i] >= 'a' && upper[i] <= 'z') {
            upper[i] = (char)(upper[i] - 'a' + 'A');
        }
    }
    FAIL_IF(!IS_OK(Reader_Result(file)), "%s: cannot read for the hook", path);
    Reader_Close(file);
    Reader_OpenOwnedBuffer(file, upper, size, &g_HeapAllocator, nullptr);
    return OK;
}

TEST(the_hook_runs_for_in_memory_opens_and_can_replace_content)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY entries[] = { { "a.txt", "hello", 5, true } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "a", entries, 1, nullptr), 0);
    int32_t calls = 0;
    Vfs_SetHook(vfs, M_UppercaseHook, &calls);

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(vfs, "a.txt", VFS_IN_MEMORY, &reader), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(calls, 1);
    CHECK(M_ReadsAs(&reader, "HELLO"));
    Reader_Close(&reader);
    Vfs_Destroy(vfs);
}

TEST(the_hook_does_not_run_for_stream_opens)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY entries[] = { { "a.txt", "hello", 5, true } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "a", entries, 1, nullptr), 0);
    int32_t calls = 0;
    Vfs_SetHook(vfs, M_UppercaseHook, &calls);

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(vfs, "a.txt", VFS_STREAM, &reader), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(calls, 0);
    CHECK(M_ReadsAs(&reader, "hello"));
    Reader_Close(&reader);
    Vfs_Destroy(vfs);
}

static RESULT M_FailingHook(
    [[maybe_unused]] void *const context, const char *const path,
    [[maybe_unused]] READER *const file)
{
    return FAIL("%s: the hook refuses", path);
}

TEST(a_failing_hook_fails_the_open_and_closes_the_reader)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY entries[] = { { "a.txt", "hello", 5, true } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "a", entries, 1, nullptr), 0);
    Vfs_SetHook(vfs, M_FailingHook, nullptr);

    READER reader;
    const RESULT result = Vfs_Open(vfs, "a.txt", VFS_IN_MEMORY, &reader);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    Vfs_Destroy(vfs);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(paths_normalize_case_and_separators)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY entries[] = { { "bgm/th06_01.wav", "x", 1, true } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "a", entries, 1, nullptr), 0);

    CHECK(Vfs_Exists(vfs, "bgm/th06_01.wav"));
    CHECK(Vfs_Exists(vfs, "BGM\\TH06_01.WAV"));
    CHECK(Vfs_Exists(vfs, "//bgm///th06_01.wav"));
    CHECK(!Vfs_Exists(vfs, "bgm/missing.wav"));
    Vfs_Destroy(vfs);
}

TEST(a_double_dot_component_is_rejected)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);

    CHECK(!Vfs_Exists(vfs, "data/../secret.txt"));
    READER reader;
    const RESULT result =
        Vfs_Open(vfs, "data/../secret.txt", VFS_STREAM, &reader);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    Vfs_Destroy(vfs);
}

TEST(an_absolute_path_is_rejected)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);

    CHECK(!Vfs_Exists(vfs, "C:/windows/system32"));
    Vfs_Destroy(vfs);
}

TEST(a_missing_file_names_the_path_and_the_sources)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY entries[] = { { "a.txt", "x", 1, true } };
    Vfs_MountSource(
        vfs, "",
        M_CreateFake(&test.allocator, "紅魔郷CM.DAT", entries, 1, nullptr), 0);

    READER reader;
    const RESULT result = Vfs_Open(vfs, "Missing.TXT", VFS_IN_MEMORY, &reader);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "Missing.TXT") != nullptr);
    CHECK(strstr(result.message, "missing.txt") != nullptr);
    CHECK(strstr(result.message, "紅魔郷CM.DAT") != nullptr);
    Result_Ignore(result);
    Vfs_Destroy(vfs);
}

static RESULT M_WriteUnused(
    VFS_SOURCE *source, const char *path, const void *data, size_t size)
{
    return FAIL("write not expected");
}

static RESULT M_RemoveFailed(VFS_SOURCE *source, const char *path)
{
    return FAIL("removal denied");
}

static RESULT M_RemoveCount(VFS_SOURCE *const source, const char *path)
{
    FAKE_SOURCE *const fake = (FAKE_SOURCE *)source;
    (*fake->remove_count)++;
    return OK;
}

TEST(removal_does_not_fall_back_from_an_unsupported_or_failing_source)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    for (int32_t failure = 0; failure < 2; failure++) {
        VFS *const vfs = Vfs_Create(&test.allocator);
        int32_t removed = 0;
        VFS_SOURCE_FUNCS low_funcs = m_Funcs;
        low_funcs.write = M_WriteUnused;
        low_funcs.remove = M_RemoveCount;
        VFS_SOURCE *const low =
            M_CreateFake(&test.allocator, "lower", nullptr, 0, nullptr);
        low->funcs = &low_funcs;
        ((FAKE_SOURCE *)low)->remove_count = &removed;
        Vfs_MountSource(vfs, "", low, -1);
        VFS_SOURCE_FUNCS funcs = m_Funcs;
        funcs.write = M_WriteUnused;
        funcs.remove = failure != 0 ? M_RemoveFailed : nullptr;
        VFS_SOURCE *const source =
            M_CreateFake(&test.allocator, "writable", nullptr, 0, nullptr);
        source->funcs = &funcs;
        Vfs_MountSource(vfs, "", source, 0);
        const RESULT result = Vfs_Remove(vfs, "missing.dat");
        CHECK(!IS_OK(result));
        const char *const message = result.message;
        CHECK(
            strstr(
                message,
                failure != 0 ? "removal denied" : "does not support removal")
            != nullptr);
        Result_Ignore(result);
        CHECK_EQ_INT(removed, 0);
        Vfs_Destroy(vfs);
    }
    CHECK_EQ_INT(test.live_blocks, 0);
}

typedef struct {
    char seen[64];
    int32_t fail_at;
    int32_t count;
} M_EACH;

static RESULT M_VisitEach(
    void *const user, const char *const source_name, READER *const file)
{
    M_EACH *const each = user;
    each->count++;
    FAIL_IF(each->count == each->fail_at, "stop at %s", source_name);
    const size_t length = strlen(each->seen);
    const size_t size = Reader_Size(file);
    Reader_ReadBytes(file, each->seen + length, size);
    each->seen[length + size] = '\0';
    return Reader_Result(file);
}

TEST(open_each_visits_from_the_lowest_priority_up_in_mount_order)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY b[] = { { "a.txt", "b", 1, true } };
    const FAKE_ENTRY c[] = { { "a.txt", "c", 1, true } };
    const FAKE_ENTRY a[] = { { "a.txt", "a", 1, true } };
    const FAKE_ENTRY none[] = { { "other.txt", "x", 1, true } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "b", b, 1, nullptr), 5);
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "n", none, 1, nullptr), 1);
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "c", c, 1, nullptr), 5);
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "a", a, 1, nullptr), -3);

    M_EACH each = { .fail_at = -1 };
    CHECK(Result_Log(
        Vfs_OpenEach(vfs, "A.TXT", VFS_IN_MEMORY, M_VisitEach, &each),
        LOG_LEVEL_ERROR));
    CHECK_EQ_STR(each.seen, "abc");

    M_EACH missing = { .fail_at = -1 };
    CHECK(Result_Log(
        Vfs_OpenEach(vfs, "gone.txt", VFS_STREAM, M_VisitEach, &missing),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(missing.count, 0);

    M_EACH stop = { .fail_at = 2 };
    const RESULT result =
        Vfs_OpenEach(vfs, "a.txt", VFS_IN_MEMORY, M_VisitEach, &stop);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "stop at b") != nullptr);
    Result_Ignore(result);
    CHECK_EQ_INT(stop.count, 2);
    CHECK_EQ_STR(stop.seen, "a");

    Vfs_Destroy(vfs);
    CHECK_EQ_INT(test.live_blocks, 0);
}

static void M_JoinNames(void *const user, const char *const name)
{
    char *const joined = user;
    strcat(joined, name);
    strcat(joined, ";");
}

TEST(a_hidden_path_skips_the_sources_at_or_below_its_priority)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY data[] = {
        { "save.dat", "data", 4, true },
        { "keep.dat", "keep", 4, true },
    };
    const FAKE_ENTRY low[] = { { "save.dat", "low", 3, true } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "data", data, 2, nullptr), 0);
    Vfs_Hide(vfs, "Save.dat", 0);
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "low", low, 1, nullptr), -1);

    CHECK(!Vfs_Exists(vfs, "SAVE.DAT"));
    CHECK(Vfs_Exists(vfs, "KEEP.DAT"));
    READER reader;
    const RESULT result = Vfs_Open(vfs, "save.dat", VFS_STREAM, &reader);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    M_EACH each = { .fail_at = -1 };
    CHECK(Result_Log(
        Vfs_OpenEach(vfs, "save.dat", VFS_IN_MEMORY, M_VisitEach, &each),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(each.count, 0);
    char listed[64] = "";
    Vfs_List(vfs, "", M_JoinNames, listed);
    CHECK_EQ_STR(listed, "keep.dat;");

    Vfs_Destroy(vfs);
    CHECK_EQ_INT(test.live_blocks, 0);
}

TEST(a_higher_priority_source_still_serves_a_hidden_path)
{
    TEST_ALLOCATOR test;
    TestAllocator_Init(&test);
    VFS *const vfs = Vfs_Create(&test.allocator);
    const FAKE_ENTRY data[] = { { "dir/save.dat", "data", 4, true } };
    const FAKE_ENTRY staged[] = { { "dir/save.dat", "staged", 6, true } };
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "data", data, 1, nullptr), 0);
    Vfs_Hide(vfs, "dir\\SAVE.DAT", 0);
    Vfs_MountSource(
        vfs, "", M_CreateFake(&test.allocator, "staged", staged, 1, nullptr),
        1);

    READER reader;
    CHECK(Result_Log(
        Vfs_Open(vfs, "dir/save.dat", VFS_IN_MEMORY, &reader),
        LOG_LEVEL_ERROR));
    CHECK(M_ReadsAs(&reader, "staged"));
    Reader_Close(&reader);
    M_EACH each = { .fail_at = -1 };
    CHECK(Result_Log(
        Vfs_OpenEach(vfs, "dir/save.dat", VFS_IN_MEMORY, M_VisitEach, &each),
        LOG_LEVEL_ERROR));
    CHECK_EQ_STR(each.seen, "staged");
    char listed[64] = "";
    Vfs_List(vfs, "dir", M_JoinNames, listed);
    CHECK_EQ_STR(listed, "save.dat;");

    Vfs_Destroy(vfs);
    CHECK_EQ_INT(test.live_blocks, 0);
}
