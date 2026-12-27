#include "patches/format.h"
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
    char *const path = Str_Format("%s/newest/th06/p.zip", test->server);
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
        PatchCatalog_Load(url, "th06", Server_Fetch, &test->arena, &catalog);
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
        PatchUpdate_IsCurrent(test->patches, "th06", test->list.items[0]);
    Arena_Free(&test->arena);
    return current;
}

// Downloads "p" from the list that M_Load filled, and frees the arena of
// the list. Takes the result of M_Load.
static RESULT M_Download(M_CASE *const test, RESULT result)
{
    const PATCH_EVENTS events = {
        .user = test,
        .patch_started = M_RecordStarted,
        .patch_progress = M_RecordProgress,
    };
    const PATCH_ENTRY entry = { .name = "p" };
    memset(test->events, 0, sizeof(test->events));
    if (IS_OK(result)) {
        result = PatchUpdate_Patch(
            test->patches, "th06", test->list.items[0], Server_Fetch, &events,
            &entry);
    }
    Arena_Free(&test->arena);
    return result;
}

static RESULT M_Update(M_CASE *const test)
{
    return M_Download(test, M_Load(test));
}

static void M_Close(M_CASE *const test)
{
    Mem_Free(test->patches);
    Mem_Free(test->server);
    Mem_Free(test->dir);
}

// Checks that the installed archive of "p" has the title title.
static void M_CheckTitle(const M_CASE *const test, const char *const title)
{
    char *const game_dir = TestDir_Join(test->patches, "th06");
    ARENA arena;
    Arena_Create(&arena, "title", M_ARENA_SIZE);
    const PATCH_MANIFEST *manifest = nullptr;
    CHECK(Result_Log(
        PatchFormat_LoadPatch(game_dir, "p", &arena, &manifest),
        LOG_LEVEL_ERROR));
    CHECK(manifest != nullptr && strcmp(manifest->title, title) == 0);
    Arena_Free(&arena);
    Mem_Free(game_dir);
}

// Installs an archive of "p" with the title "Old", from a server of its
// own.
static void M_InstallOld(M_CASE *const test)
{
    char *const server = test->server;
    test->server = TestDir_Join(test->dir, "old_server");
    Server_AddFile(test->server, "p", "patch.ini", "title = Old\n");
    CHECK(Result_Log(M_Update(test), LOG_LEVEL_ERROR));
    Mem_Free(test->server);
    test->server = server;
}

// Checks that an update fails with a message that holds message when
// change alters the server after the listing was read, and that it keeps
// the old archive of "p".
static void M_CheckFailsAndKeeps(
    M_CASE *const test, void (*const change)(const M_CASE *),
    const char *const message)
{
    M_InstallOld(test);
    const RESULT loaded = M_Load(test);
    change(test);
    const RESULT result = M_Download(test, loaded);
    CHECK(!IS_OK(result));
    CHECK(result.message != nullptr && strstr(result.message, message));
    Result_Ignore(result);
    M_CheckTitle(test, "Old");
    CHECK(!Server_Exists(test->patches, "th06/p.zip.part"));
}

static void M_RemoveArchive(const M_CASE *const test)
{
    char *const path = Str_Format("%s/newest/th06/p.zip", test->server);
    CHECK(Result_Log(File_Remove(path), LOG_LEVEL_ERROR));
    Mem_Free(path);
}

static void M_WriteNestedArchive(const M_CASE *const test)
{
    const ZIP_BUILDER_ENTRY entries[] = {
        { .name = "p/patch.ini", .data = "", .size = 0 },
        { .name = "th06/a", .data = "a", .size = 1 },
    };
    M_WriteArchive(test, entries, 2);
}

static void M_WriteText(const M_CASE *const test)
{
    PatchBuilder_Write(test->server, "newest/th06/p.zip", "not a zip");
}

TEST(update_puts_the_archive_in_the_game_folder)
{
    M_CASE test = M_Prepare("update");
    Server_AddFile(test.server, "p", "th06/a.msg.jdiff", "a");
    Server_AddFile(test.server, "p", "fonts/b.ttf", "b");
    M_InstallOld(&test);
    CHECK(Result_Log(M_Update(&test), LOG_LEVEL_ERROR));
    CHECK_EQ_STR(test.events, "sp");
    M_CheckTitle(&test, "Patch p");
    CHECK(!Server_Exists(test.patches, "th06/p"));
    CHECK(!Server_Exists(test.patches, "th06/p.zip.part"));
    M_Close(&test);
}

TEST(update_keeps_the_stamp_of_the_archive)
{
    M_CASE test = M_Prepare("stamp");
    CHECK(!M_IsCurrent(&test));
    CHECK(Result_Log(M_Update(&test), LOG_LEVEL_ERROR));
    char *const stamp = Server_Read(test.patches, "th06/p" PATCH_STAMP_SUFFIX);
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
    M_InstallOld(&test);
    PatchBuilder_Write(
        test.server, "newest/th06/index.html", "<a href=\"p.zip\">p.zip</a>\n");
    CHECK(Result_Log(M_Update(&test), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(test.patches, "th06/p" PATCH_STAMP_SUFFIX));
    CHECK(!M_IsCurrent(&test));
    M_Close(&test);
}

TEST(update_replaces_a_leftover_part_file)
{
    M_CASE test = M_Prepare("part");
    PatchBuilder_Write(test.patches, "th06/p.zip.part", "half");
    CHECK(Result_Log(M_Update(&test), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(test.patches, "th06/p.zip.part"));
    M_CheckTitle(&test, "Patch p");
    M_Close(&test);
}

TEST(update_without_the_archive_keeps_the_old_one)
{
    M_CASE test = M_Prepare("no_archive");
    M_CheckFailsAndKeeps(&test, M_RemoveArchive, "p.zip");
    M_Close(&test);
}

TEST(update_of_an_archive_without_patch_ini_at_its_root_fails)
{
    M_CASE test = M_Prepare("no_patch_ini");
    M_CheckFailsAndKeeps(&test, M_WriteNestedArchive, "there is no patch.ini");
    M_Close(&test);
}

TEST(update_of_a_file_that_is_no_archive_fails)
{
    M_CASE test = M_Prepare("not_zip");
    M_CheckFailsAndKeeps(&test, M_WriteText, "too short");
    M_Close(&test);
}

TEST(list_installed_takes_archives_and_folders_with_patch_ini)
{
    char *const dir = TestDir_Prepare("installed");
    PatchBuilder_Write(dir, "th06/b/patch.ini", "");
    PatchBuilder_Write(dir, "th06/a.zip", "");
    PatchBuilder_Write(dir, "th06/a.stamp", "");
    PatchBuilder_Write(dir, "th06/b.zip", "");
    PatchBuilder_Write(dir, "th06/c/readme.txt", "no patch");
    PatchBuilder_Write(dir, "th06/d.zip.part", "");
    PatchBuilder_Write(dir, "th07/e.zip", "");
    PatchBuilder_Write(dir, "f/patch.ini", "");
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    PATCH_NAMES list;
    CHECK(Result_Log(
        PatchUpdate_ListInstalled(dir, "th06", &arena, &list),
        LOG_LEVEL_ERROR));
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
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    PATCH_NAMES list;
    CHECK(Result_Log(
        PatchUpdate_ListInstalled(dir, "th06", &arena, &list),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(list.count, 0);
    Arena_Free(&arena);
    Mem_Free(dir);
}

TEST(remove_deletes_the_archive_and_keeps_folders)
{
    char *const dir = TestDir_Prepare("remove");
    PatchBuilder_Write(dir, "th06/p.zip", "");
    PatchBuilder_Write(dir, "th06/p" PATCH_STAMP_SUFFIX, "");
    PatchBuilder_Write(dir, "th06/p/patch.ini", "");
    PatchBuilder_Write(dir, "th06/q.zip", "");
    PatchBuilder_Write(dir, "th07/p.zip", "");
    CHECK(
        Result_Log(PatchUpdate_RemovePatch(dir, "th06", "p"), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(dir, "th06/p.zip"));
    CHECK(!Server_Exists(dir, "th06/p" PATCH_STAMP_SUFFIX));
    CHECK(Server_Exists(dir, "th06/p/patch.ini"));
    CHECK(Server_Exists(dir, "th06/q.zip"));
    CHECK(Server_Exists(dir, "th07/p.zip"));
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
    M_CheckTitle(&test, "Patch p");
    M_Close(&test);
}
