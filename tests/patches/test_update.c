#include "patches/update.h"
#include "tests/patches/patch_server.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"
#include "core/base/string.h"

#include <string.h>

#define M_ARENA_SIZE ((size_t)64 * 1024 * 1024)

static const char *const m_Games[] = { "th06" };

#define M_MAX_REPORTS 16

typedef struct {
    char *dir;
    char *server;
    char *patches;
    ARENA arena;
    PATCH_REMOTE_LIST list;
    // Hold the reports of the last update, done and total each.
    int32_t reports[M_MAX_REPORTS][2];
    int32_t report_count;
} M_CASE;

static void M_Record(
    M_CASE *const test, const int32_t done, const int32_t total)
{
    if (test->report_count < M_MAX_REPORTS) {
        test->reports[test->report_count][0] = done;
        test->reports[test->report_count][1] = total;
    }
    test->report_count++;
}

static void M_RecordStarted(
    void *const user, const PATCH_ENTRY *const patch, const int32_t files)
{
    CHECK_EQ_STR(patch->name, "p");
    M_Record(user, 0, files);
}

static void M_RecordFileDone(
    void *const user, const PATCH_ENTRY *const patch, const char *const file)
{
    M_CASE *const test = user;
    CHECK_EQ_STR(patch->name, "p");
    const int32_t last = test->report_count - 1;
    M_Record(test, test->reports[last][0] + 1, test->reports[last][1]);
}

// Prepares a server with the patch "p", whose files.txt has the given
// lines, in the directory dir. M_Close releases dir.
static M_CASE M_PrepareIn(char *const dir, const char *const files)
{
    M_CASE test = { .dir = dir };
    test.server = TestDir_Join(test.dir, "server");
    test.patches = TestDir_Join(test.dir, "patches");
    Server_AddIndex(test.server, "[p]\n");
    Server_AddPatch(test.server, "p", "");
    Server_AddFile(test.server, "p", "files.txt", files);
    return test;
}

static M_CASE M_Prepare(const char *const name, const char *const files)
{
    return M_PrepareIn(TestDir_Prepare(name), files);
}

static RESULT M_Update(M_CASE *const test, PATCH_COUNTS *const counts)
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
    const PATCH_EVENTS events = {
        .user = test,
        .patch_started = M_RecordStarted,
        .file_done = M_RecordFileDone,
    };
    const PATCH_ENTRY entry = { .name = "p" };
    test->report_count = 0;
    if (IS_OK(result)) {
        result = PatchUpdate_Patch(
            test->patches, test->list.items[0], m_Games, 1, Server_Fetch,
            &events, &entry, counts);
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

TEST(update_downloads_shared_and_game_files_only)
{
    char *const shared = Server_Entry("font.ttf", "font");
    char *const game = Server_Entry("th06/msg1.dat.jdiff", "msg");
    char *const other = Server_Entry("th07/msg1.dat.jdiff", "other");
    char *const files = Str_Format("%s%s%s", shared, game, other);
    M_CASE test = M_Prepare("download", files);
    Server_AddFile(test.server, "p", "font.ttf", "font");
    Server_AddFile(test.server, "p", "th06/msg1.dat.jdiff", "msg");
    Server_AddFile(test.server, "p", "th07/msg1.dat.jdiff", "other");
    PATCH_COUNTS counts;
    CHECK(Result_Log(M_Update(&test, &counts), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(counts.downloaded, 2);
    CHECK_EQ_INT(counts.up_to_date, 0);
    CHECK_EQ_INT(counts.removed, 0);
    M_CheckFile(&test, "p/font.ttf", "font");
    M_CheckFile(&test, "p/th06/msg1.dat.jdiff", "msg");
    CHECK(!Server_Exists(test.patches, "p/th07"));
    CHECK(Server_Exists(test.patches, "p/patch.ini"));
    char *const files_txt = Server_Read(test.patches, "p/files.txt");
    CHECK(files_txt != nullptr && strstr(files_txt, "th07/msg1") != nullptr);
    Mem_Free(files_txt);
    M_Close(&test);
    Mem_Free(files);
    Mem_Free(other);
    Mem_Free(game);
    Mem_Free(shared);
}

// Checks that the reports of the last update start at 0 of total, never go
// down, and end at last of total.
static void M_CheckReports(
    const M_CASE *const test, const int32_t last, const int32_t total)
{
    CHECK(test->report_count >= 2 && test->report_count <= M_MAX_REPORTS);
    CHECK_EQ_INT(test->reports[0][0], 0);
    for (int32_t i = 0; i < test->report_count; i++) {
        CHECK_EQ_INT(test->reports[i][1], total);
        CHECK(i == 0 || test->reports[i][0] >= test->reports[i - 1][0]);
    }
    CHECK_EQ_INT(test->reports[test->report_count - 1][0], last);
}

TEST(update_reports_the_files_as_they_arrive)
{
    char *const kept = Server_Entry("kept", "kept");
    char *const first = Server_Entry("th06/a", "a");
    char *const second = Server_Entry("th06/b", "b");
    char *const files = Str_Format("%s%s%s", kept, first, second);
    M_CASE test = M_Prepare("progress", files);
    PatchBuilder_Write(test.patches, "p/kept", "kept");
    Server_AddFile(test.server, "p", "th06/a", "a");
    Server_AddFile(test.server, "p", "th06/b", "b");
    PATCH_COUNTS counts;
    CHECK(Result_Log(M_Update(&test, &counts), LOG_LEVEL_ERROR));
    M_CheckReports(&test, 2, 2);
    CHECK(Result_Log(M_Update(&test, &counts), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(test.report_count, 0);
    M_Close(&test);
    Mem_Free(files);
    Mem_Free(second);
    Mem_Free(first);
    Mem_Free(kept);
}

TEST(update_skips_files_with_the_right_hash)
{
    char *const files = Server_Entry("th06/a.png", "image");
    M_CASE test = M_Prepare("hash_skip", files);
    PatchBuilder_Write(test.patches, "p/th06/a.png", "image");
    PATCH_COUNTS counts;
    CHECK(Result_Log(M_Update(&test, &counts), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(counts.downloaded, 0);
    CHECK_EQ_INT(counts.up_to_date, 1);
    M_CheckFile(&test, "p/th06/a.png", "image");
    M_Close(&test);
    Mem_Free(files);
}

TEST(update_replaces_a_file_with_the_wrong_hash)
{
    char *const files = Server_Entry("th06/a.png", "new");
    M_CASE test = M_Prepare("hash_replace", files);
    Server_AddFile(test.server, "p", "th06/a.png", "new");
    PatchBuilder_Write(test.patches, "p/th06/a.png", "old");
    PATCH_COUNTS counts;
    CHECK(Result_Log(M_Update(&test, &counts), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(counts.downloaded, 1);
    CHECK_EQ_INT(counts.up_to_date, 0);
    M_CheckFile(&test, "p/th06/a.png", "new");
    M_Close(&test);
    Mem_Free(files);
}

TEST(update_rejects_a_download_with_a_bad_hash)
{
    char *const good = Server_Entry("th06/good", "good");
    char *const bad = Server_Entry("th06/bad", "expected");
    char *const files = Str_Format("%s%s", good, bad);
    M_CASE test = M_Prepare("hash_bad", files);
    Server_AddFile(test.server, "p", "th06/good", "good");
    Server_AddFile(test.server, "p", "th06/bad", "corrupt");
    PatchBuilder_Write(test.patches, "p/th06/good", "old");
    PATCH_COUNTS counts;
    const RESULT result = M_Update(&test, &counts);
    CHECK(!IS_OK(result));
    CHECK(
        result.message != nullptr
        && strstr(result.message, "1 files did not arrive") != nullptr
        && strstr(result.message, "SHA-256") != nullptr);
    Result_Ignore(result);
    M_CheckReports(&test, 1, 2);
    M_CheckFile(&test, "p/th06/good", "old");
    CHECK(!Server_Exists(test.patches, "p/th06/bad"));
    CHECK(!Server_Exists(test.patches, "p/th06/good.part"));
    CHECK(!Server_Exists(test.patches, "p/th06/bad.part"));
    CHECK(!Server_Exists(test.patches, "p/files.txt"));
    M_Close(&test);
    Mem_Free(files);
    Mem_Free(bad);
    Mem_Free(good);
}

TEST(update_removes_files_that_files_txt_no_longer_lists)
{
    char *const kept = Server_Entry("th06/kept", "kept");
    char *const gone = Server_Entry("th06/gone", "old");
    char *const old = Str_Format("%s%s", kept, gone);
    M_CASE test = M_Prepare("dropped", kept);
    Server_AddFile(test.server, "p", "th06/kept", "kept");
    PatchBuilder_Write(test.patches, "p/files.txt", old);
    PatchBuilder_Write(test.patches, "p/th06/gone", "old");
    PatchBuilder_Write(test.patches, "p/th06/mine", "mine");
    PATCH_COUNTS counts;
    CHECK(Result_Log(M_Update(&test, &counts), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(counts.downloaded, 1);
    CHECK_EQ_INT(counts.removed, 1);
    CHECK(!Server_Exists(test.patches, "p/th06/gone"));
    CHECK(Server_Exists(test.patches, "p/th06/mine"));
    M_Close(&test);
    Mem_Free(old);
    Mem_Free(gone);
    Mem_Free(kept);
}

TEST(update_replaces_an_interrupted_part_file)
{
    char *const a = Server_Entry("th06/a", "a");
    char *const b = Server_Entry("th06/b", "b");
    char *const files = Str_Format("%s%s", a, b);
    M_CASE test = M_Prepare("part", files);
    Server_AddFile(test.server, "p", "th06/a", "a");
    PatchBuilder_Write(test.patches, "p/th06/a.part", "half");
    PatchBuilder_Write(test.patches, "p/th06/b", "b");
    PatchBuilder_Write(test.patches, "p/th06/b.part", "stale");
    PATCH_COUNTS counts;
    CHECK(Result_Log(M_Update(&test, &counts), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(counts.downloaded, 1);
    CHECK_EQ_INT(counts.up_to_date, 1);
    M_CheckFile(&test, "p/th06/a", "a");
    CHECK(!Server_Exists(test.patches, "p/th06/a.part"));
    CHECK(!Server_Exists(test.patches, "p/th06/b.part"));
    M_Close(&test);
    Mem_Free(files);
    Mem_Free(b);
    Mem_Free(a);
}

TEST(update_with_an_unsafe_path_fails)
{
    const char *const paths[] = { "th06/../../escape", "th06/./x", "th06\\x" };
    for (size_t i = 0; i < sizeof(paths) / sizeof(*paths); i++) {
        char *const name = Str_Format("unsafe_%zu", i);
        char *const files = Server_Entry(paths[i], "x");
        M_CASE test = M_Prepare(name, files);
        PATCH_COUNTS counts;
        const RESULT result = M_Update(&test, &counts);
        CHECK(!IS_OK(result));
        Result_Ignore(result);
        CHECK(!Server_Exists(test.patches, "escape"));
        CHECK(!Server_Exists(test.patches, "p/patch.ini"));
        M_Close(&test);
        Mem_Free(files);
        Mem_Free(name);
    }
}

TEST(update_escapes_file_urls)
{
    char *const files = Server_Entry("th06/a b%.txt", "spaced");
    M_CASE test = M_Prepare("escape", files);
    Server_AddFile(test.server, "p", "th06/a b%.txt", "spaced");
    PATCH_COUNTS counts;
    CHECK(Result_Log(M_Update(&test, &counts), LOG_LEVEL_ERROR));
    M_CheckFile(&test, "p/th06/a b%.txt", "spaced");
    M_Close(&test);
    Mem_Free(files);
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

TEST(remove_deletes_the_patch_files_and_keeps_others)
{
    char *const dir = TestDir_Prepare("remove");
    char *const a = Server_Entry("th06/a", "a");
    char *const b = Server_Entry("th06/sub/b", "b");
    char *const files = Str_Format("%s%s", a, b);
    PatchBuilder_Write(dir, "p/files.txt", files);
    PatchBuilder_Write(dir, "p/patch.ini", "");
    PatchBuilder_Write(dir, "p/th06/a", "a");
    PatchBuilder_Write(dir, "p/th06/sub/b", "b");
    PatchBuilder_Write(dir, "p/th06/sub/b.part", "b");
    PatchBuilder_Write(dir, "q/patch.ini", "");
    PatchBuilder_Write(dir, "q/th06/a", "a");
    CHECK(Result_Log(PatchUpdate_RemovePatch(dir, "p"), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(dir, "p"));
    CHECK(Server_Exists(dir, "q/th06/a"));
    PatchBuilder_Write(dir, "s/files.txt", a);
    PatchBuilder_Write(dir, "s/patch.ini", "");
    PatchBuilder_Write(dir, "s/mine.txt", "mine");
    CHECK(Result_Log(PatchUpdate_RemovePatch(dir, "s"), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(dir, "s/patch.ini"));
    CHECK(Server_Exists(dir, "s/mine.txt"));
    Mem_Free(files);
    Mem_Free(b);
    Mem_Free(a);
    Mem_Free(dir);
}

TEST(list_old_takes_thcrap_folders)
{
    char *const dir = TestDir_Prepare("old");
    PatchBuilder_Write(dir, "thpatch/lang_en/patch.js", "{}");
    PatchBuilder_Write(dir, "thpatch/repo.js", "{}");
    PatchBuilder_Write(dir, "nmlgc/base_tsa/patch.js", "{}");
    PatchBuilder_Write(dir, "en/patch.ini", "");
    PatchBuilder_Write(dir, "x/y/readme.txt", "");
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    PATCH_NAMES list;
    CHECK(Result_Log(PatchUpdate_ListOld(dir, &arena, &list), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(list.count, 2);
    if (list.count == 2) {
        CHECK_EQ_STR(list.items[0], "nmlgc/base_tsa");
        CHECK_EQ_STR(list.items[1], "thpatch/lang_en");
    }
    Arena_Free(&arena);
    Mem_Free(dir);
}

TEST(remove_old_deletes_the_listed_files_and_the_repository)
{
    char *const dir = TestDir_Prepare("remove_old");
    PatchBuilder_Write(
        dir, "r/p/files.js", "{\"th06/a\": 1, \"b\": 2, \"c\": null}");
    PatchBuilder_Write(dir, "r/p/patch.js", "{}");
    PatchBuilder_Write(dir, "r/p/th06/a", "a");
    PatchBuilder_Write(dir, "r/p/b", "b");
    PatchBuilder_Write(dir, "r/q/patch.js", "{}");
    PatchBuilder_Write(dir, "r/repo.js", "{}");
    CHECK(Result_Log(PatchUpdate_RemoveOld(dir, "r/p"), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(dir, "r/p"));
    CHECK(Server_Exists(dir, "r/repo.js"));
    PatchBuilder_Write(dir, "r/q/mine.txt", "mine");
    CHECK(Result_Log(PatchUpdate_RemoveOld(dir, "r/q"), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(dir, "r/q/patch.js"));
    CHECK(Server_Exists(dir, "r/q/mine.txt"));
    CHECK(Server_Exists(dir, "r/repo.js"));
    CHECK(Result_Log(PatchUpdate_RemoveOld(dir, "r/gone"), LOG_LEVEL_ERROR));
    PatchBuilder_Write(dir, "s/p/patch.js", "{}");
    PatchBuilder_Write(dir, "s/repo.js", "{}");
    CHECK(Result_Log(PatchUpdate_RemoveOld(dir, "s/p"), LOG_LEVEL_ERROR));
    CHECK(!Server_Exists(dir, "s"));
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
    char *const files = Server_Entry("th06/紅魔郷.msg.jdiff", "msg");
    M_CASE test = M_PrepareIn(dir, files);
    Server_AddFile(test.server, "p", "th06/紅魔郷.msg.jdiff", "msg");
    CHECK(strlen(test.patches) > 260);
    PATCH_COUNTS counts;
    CHECK(Result_Log(M_Update(&test, &counts), LOG_LEVEL_ERROR));
    CHECK_EQ_INT(counts.downloaded, 1);
    M_CheckFile(&test, "p/th06/紅魔郷.msg.jdiff", "msg");
    M_Close(&test);
    Mem_Free(files);
}
