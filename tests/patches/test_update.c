#include "patches/update.h"
#include "tests/patches/patch_server.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/zip_builder.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/file.h"

#include <string.h>

#define M_ARENA_SIZE ((size_t)64 * 1024 * 1024)

typedef struct {
    char *dir;
    char *server;
    char *patches;
    ARENA arena;
    PATCH_REMOTE_LIST list;
    // Holds the events of the last update, one letter each.
    char events[64];
} M_CASE;

static void M_Note(M_CASE *const test, const char letter)
{
    const size_t length = strlen(test->events);
    if (length + 1 < sizeof(test->events)) {
        test->events[length] = letter;
    }
}

static void M_RecordStarted(void *const user, const PATCH_ENTRY *const patch)
{
    CHECK_EQ_STR(patch->name, "p");
    M_Note(user, 's');
}

static void M_RecordProgress(
    void *const user, const PATCH_ENTRY *const patch, const size_t received,
    const size_t size)
{
    CHECK_EQ_STR(patch->name, "p");
    CHECK(received == size);
    M_Note(user, 'p');
}

// Prepares a server with the patch "p" in the directory dir. M_Close
// releases dir.
static M_CASE M_PrepareIn(char *const dir)
{
    M_CASE test = { .dir = dir };
    test.server = TestDir_Join(test.dir, "server");
    test.patches = TestDir_Join(test.dir, "patches");
    Server_AddPatch(test.server, "p", "");
    return test;
}

static M_CASE M_Prepare(const char *const name)
{
    return M_PrepareIn(TestDir_Prepare(name));
}

// Replaces the archive of "p" on the server with one of the given entries.
static void M_WriteArchive(
    const M_CASE *const test, const ZIP_BUILDER_ENTRY *const entries,
    const int count)
{
    const ZIP_BUILDER_ARCHIVE archive = ZipBuilder_Build(entries, count);
    char *const path = Str_Format("%s/newest/p.zip", test->server);
    TestDir_Write(path, archive.data, archive.size);
    Mem_Free(path);
    Mem_Free(archive.data);
}

// Loads the server into test->list, which holds "p" on success. M_Update
// and M_IsCurrent free the arena of the list.
static RESULT M_Load(M_CASE *const test)
{
    Arena_Create(&test->arena, "test", M_ARENA_SIZE);
    Array_Create(&test->list, Arena_Allocator(&test->arena));
    char *const url = Server_Url(test->server);
    const PATCH_CATALOG *catalog;
    RESULT result =
        PatchCatalog_Load(url, Server_Fetch, &test->arena, &catalog);
    Mem_Free(url);
    if (IS_OK(result)) {
        result = PatchCatalog_AddPatch(catalog, "p", &test->list);
    }
    return result;
}

static bool M_IsCurrent(M_CASE *const test)
{
    CHECK(Result_Log(M_Load(test), LOG_LEVEL_ERROR));
    const bool current =
        PatchUpdate_IsCurrent(test->patches, test->list.items[0]);
    Arena_Free(&test->arena);
    return current;
}

static RESULT M_Update(M_CASE *const test)
{
    RESULT result = M_Load(test);
    const PATCH_EVENTS events = {
        .user = test,
        .patch_started = M_RecordStarted,
        .patch_progress = M_RecordProgress,
    };
    const PATCH_ENTRY entry = { .name = "p" };
    memset(test->events, 0, sizeof(test->events));
    if (IS_OK(result)) {
        result = PatchUpdate_Patch(
            test->patches, test->list.items[0], Server_Fetch, &events, &entry);
    }
    Arena_Free(&test->arena);
    return result;
}

static void M_Close(M_CASE *const test)
{
    Mem_Free(test->patches);
    Mem_Free(test->server);
    Mem_Free(test->dir);
}

static void M_CheckFile(
    const M_CASE *const test, const char *const path, const char *const content)
{
    char *const data = Server_Read(test->patches, path);
    CHECK_EQ_STR(data, content);
    Mem_Free(data);
}

// Checks that the update fails with a message that holds message, and
// that it keeps the old folder of "p".
static void M_CheckFailsAndKeeps(M_CASE *const test, const char *const message)
{
    PatchBuilder_Write(test->patches, "p/patch.ini", "old");
    const RESULT result = M_Update(test);
    CHECK(!IS_OK(result));
    CHECK(result.message != nullptr && strstr(result.message, message));
    Result_Ignore(result);
    M_CheckFile(test, "p/patch.ini", "old");
    CHECK(!Server_Exists(test->patches, "p.new"));
}

TEST(update_puts_the_archive_in_place_of_the_folder)
{
    M_CASE test = M_Prepare("update");
    Server_AddFile(test.server, "p", "th06/a.msg.jdiff", "a");
    Server_AddFile(test.server, "p", "fonts/b.ttf", "b");
    PatchBuilder_Write(test.patches, "p/th06/stale.txt", "stale");
    CHECK(Result_Log(M_Update(&test), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(test.events, "sp");
    M_CheckFile(&test, "p/patch.ini", "title = Patch p\n");
    M_CheckFile(&test, "p/th06/a.msg.jdiff", "a");
    M_CheckFile(&test, "p/fonts/b.ttf", "b");
    CHECK(!Server_Exists(test.patches, "p/th06/stale.txt"));
    M_Close(&test);
}

TEST(update_keeps_the_stamp_of_the_archive)
{
    M_CASE test = M_Prepare("stamp");
    CHECK(!M_IsCurrent(&test));
    CHECK(Result_Log(M_Update(&test), LOG_LEVEL_ERROR));
    char *const stamp = Server_Read(test.patches, "p/" PATCH_STAMP_FILE);
    CHECK(stamp != nullptr && Str_StartsWith(stamp, "27-Dec-2026 10:00 "));
    Mem_Free(stamp);
    CHECK(M_IsCurrent(&test));
    Server_AddFile(test.server, "p", "th06/a.msg.jdiff", "a");
    CHECK(!M_IsCurrent(&test));
    M_Close(&test);
}

TEST(patch_without_a_stamp_is_never_current)
{
    M_CASE test = M_Prepare("no_stamp");
    PatchBuilder_Write(
        test.server, "newest/index.html", "<a href=\"p.zip\">p.zip</a>\n");
    CHECK(Result_Log(M_Update(&test), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(test.patches, "p/" PATCH_STAMP_FILE));
    CHECK(!M_IsCurrent(&test));
    M_Close(&test);
}

TEST(update_replaces_a_leftover_staged_folder)
{
    M_CASE test = M_Prepare("staged");
    PatchBuilder_Write(test.patches, "p.new/half.txt", "half");
    CHECK(Result_Log(M_Update(&test), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(test.patches, "p.new"));
    CHECK(!Server_Exists(test.patches, "p/half.txt"));
    M_CheckFile(&test, "p/patch.ini", "title = Patch p\n");
    M_Close(&test);
}

TEST(update_without_the_archive_keeps_the_folder)
{
    M_CASE test = M_Prepare("no_archive");
    char *const path = Str_Format("%s/newest/p.zip", test.server);
    CHECK(Result_Log(File_Remove(path), LOG_LEVEL_ERROR));
    Mem_Free(path);
    M_CheckFailsAndKeeps(&test, "p.zip");
    M_Close(&test);
}

TEST(update_of_an_entry_outside_the_folder_fails)
{
    M_CASE test = M_Prepare("outside");
    const ZIP_BUILDER_ENTRY entries[] = {
        { .name = "p/patch.ini", .data = "", .size = 0 },
        { .name = "q/patch.ini", .data = "", .size = 0 },
    };
    M_WriteArchive(&test, entries, 2);
    M_CheckFailsAndKeeps(&test, "q/patch.ini is outside p/");
    M_Close(&test);
}

TEST(update_of_an_unsafe_path_fails)
{
    M_CASE test = M_Prepare("unsafe");
    const ZIP_BUILDER_ENTRY entries[] = {
        { .name = "p/patch.ini", .data = "", .size = 0 },
        { .name = "p/../x", .data = "x", .size = 1 },
    };
    M_WriteArchive(&test, entries, 2);
    M_CheckFailsAndKeeps(&test, "p/../x is not a valid path");
    CHECK(!Server_Exists(test.patches, "x"));
    M_Close(&test);
}

TEST(update_of_an_archive_without_patch_ini_fails)
{
    M_CASE test = M_Prepare("no_patch_ini");
    const ZIP_BUILDER_ENTRY entries[] = {
        { .name = "p/", .data = "", .size = 0 },
        { .name = "p/th06/a", .data = "a", .size = 1 },
    };
    M_WriteArchive(&test, entries, 2);
    M_CheckFailsAndKeeps(&test, "there is no p/patch.ini");
    M_Close(&test);
}

TEST(list_installed_takes_folders_with_patch_ini)
{
    char *const dir = TestDir_Prepare("installed");
    PatchBuilder_Write(dir, "b/patch.ini", "");
    PatchBuilder_Write(dir, "a/patch.ini", "");
    PatchBuilder_Write(dir, "c/readme.txt", "no patch");
    PatchBuilder_Write(dir, "r/x/patch.js", "{}");
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    PATCH_NAMES list;
    CHECK(Result_Log(
        PatchUpdate_ListInstalled(dir, &arena, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(list.count, 2);
    if (list.count == 2) {
        CHECK_EQ_STR(list.items[0], "a");
        CHECK_EQ_STR(list.items[1], "b");
    }
    Arena_Free(&arena);
    Mem_Free(dir);
}

TEST(list_installed_of_a_missing_folder_is_empty)
{
    char *const dir = TestDir_Prepare("installed_missing");
    char *const missing = TestDir_Join(dir, "missing");
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    PATCH_NAMES list;
    CHECK(Result_Log(
        PatchUpdate_ListInstalled(missing, &arena, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(list.count, 0);
    Arena_Free(&arena);
    Mem_Free(missing);
    Mem_Free(dir);
}

TEST(remove_deletes_the_patch_folder_and_keeps_others)
{
    char *const dir = TestDir_Prepare("remove");
    PatchBuilder_Write(dir, "p/patch.ini", "");
    PatchBuilder_Write(dir, "p/th06/sub/b", "b");
    PatchBuilder_Write(dir, "q/patch.ini", "");
    PatchBuilder_Write(dir, "q/th06/a", "a");
    CHECK(Result_Log(PatchUpdate_RemovePatch(dir, "p"), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(dir, "p"));
    CHECK(Server_Exists(dir, "q/th06/a"));
    Mem_Free(dir);
}

TEST(update_writes_below_a_folder_longer_than_max_path)
{
    char *dir = TestDir_Prepare("long_path");
    for (int i = 0; i < 8; i++) {
        char *const deeper = TestDir_Join(dir, "a_directory_with_a_long_name");
        Mem_Free(dir);
        dir = deeper;
    }
    M_CASE test = M_PrepareIn(dir);
    Server_AddFile(test.server, "p", "th06/紅魔郷.msg.jdiff", "msg");
    CHECK(strlen(test.patches) > 260);
    CHECK(Result_Log(M_Update(&test), LOG_LEVEL_ERROR));
    M_CheckFile(&test, "p/th06/紅魔郷.msg.jdiff", "msg");
    M_Close(&test);
}
