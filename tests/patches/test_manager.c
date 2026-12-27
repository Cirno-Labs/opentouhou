#include "patches/manager.h"
#include "tests/patches/patch_server.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/io/file.h"

#include <stdarg.h>
#include <string.h>

static const char *const m_Games[] = { "th06" };

typedef struct {
    char *dir;
    char *server;
    char *patches;
    PATCH_MANAGER *manager;
    // Holds the events of the test, one line each.
    char *log;
} M_CASE;

PRINTF_FORMAT(2, 3)
static void M_Log(M_CASE *const test, const char *const fmt, ...)
{
    va_list args;
    va_start(args, fmt);
    char *const line = Str_FormatV(fmt, args);
    va_end(args);
    char *const longer = Str_Format("%s%s\n", test->log, line);
    Mem_Free(line);
    Mem_Free(test->log);
    test->log = longer;
}

static void M_Started(void *const user, const PATCH_ENTRY *const patch)
{
    M_Log(user, "started %s (%s)", patch->name, patch->title);
}

static void M_Current(void *const user, const PATCH_ENTRY *const patch)
{
    M_Log(user, "current %s", patch->name);
}

static void M_Done(void *const user, const PATCH_ENTRY *const patch)
{
    M_Log(user, "done %s", patch->name);
}

static void M_Failed(
    void *const user, const PATCH_ENTRY *const patch, const char *const reason)
{
    M_Log(user, "failed %s: %s", patch->name, reason);
}

static void M_Queued(void *const user, const PATCH_ENTRY *const patch)
{
    M_Log(user, "queued %s", patch->name);
}

static void M_Kept(
    void *const user, const char *const name, const char *const reason)
{
    M_Log(user, "kept %s", name);
}

static void M_Removed(void *const user, const char *const name)
{
    M_Log(user, "removed %s", name);
}

static PATCH_EVENTS M_Events(M_CASE *const test)
{
    return (PATCH_EVENTS) {
        .user = test,
        .patch_queued = M_Queued,
        .patch_started = M_Started,
        .patch_done = M_Done,
        .patch_failed = M_Failed,
        .patch_current = M_Current,
        .patch_kept = M_Kept,
        .patch_removed = M_Removed,
    };
}

// Adds the patch name to the server, with the given lines for patch.ini
// and one file below th06/.
static void M_AddPatch(
    const M_CASE *const test, const char *const name, const char *const lines)
{
    Server_AddPatch(test->server, name, lines);
    char *const file = Str_Format("th06/%s.txt", name);
    Server_AddFile(test->server, name, file, name);
    Mem_Free(file);
}

static void M_Open(M_CASE *const test)
{
    char *const url = Server_Url(test->server);
    test->manager =
        PatchManager_Open(test->patches, url, m_Games, 1, Server_Fetch);
    Mem_Free(url);
}

// Prepares a server whose patch tool needs lib and en, the English
// language pack.
static M_CASE M_Prepare(const char *const name)
{
    M_CASE test = { .dir = TestDir_Prepare(name), .log = Str_Dup("") };
    test.server = TestDir_Join(test.dir, "server");
    test.patches = TestDir_Join(test.dir, "patches");
    M_AddPatch(&test, "tool", "needs = lib en\n");
    M_AddPatch(&test, "lib", "");
    Server_AddFile(
        test.server, "en", "patch.ini", "title = English\nlanguage = en\n");
    M_AddPatch(&test, "own", "");
    M_Open(&test);
    return test;
}

static void M_Close(M_CASE *const test)
{
    PatchManager_Close(test->manager);
    Mem_Free(test->log);
    Mem_Free(test->patches);
    Mem_Free(test->server);
    Mem_Free(test->dir);
}

static void M_CheckLog(M_CASE *const test, const char *const expected)
{
    CHECK_EQ_STR(test->log, expected);
    Mem_Free(test->log);
    test->log = Str_Dup("");
}

static void M_CheckFailure(const RESULT result, const char *const message)
{
    CHECK(!IS_OK(result));
    CHECK_EQ_STR(result.message, message);
    Result_Ignore(result);
}

TEST(install_brings_the_patch_and_what_it_needs)
{
    M_CASE test = M_Prepare("install");
    const PATCH_EVENTS events = M_Events(&test);
    CHECK_EQ_INT(PatchManager_GetCount(test.manager), 0);
    CHECK(Result_Log(
        PatchManager_Install(test.manager, "tool", &events), LOG_LEVEL_ERROR));
    M_CheckLog(
        &test,
        "queued tool\n"
        "queued en\n"
        "queued lib\n"
        "started tool (Patch tool)\n"
        "done tool\n"
        "started en (English)\n"
        "done en\n"
        "started lib (Patch lib)\n"
        "done lib\n");
    char *const text =
        Server_ReadZip(test.patches, "th06/tool.zip", "th06/tool.txt");
    CHECK_EQ_STR(text, "tool");
    Mem_Free(text);
    CHECK_EQ_INT(PatchManager_GetCount(test.manager), 3);
    CHECK_EQ_STR(PatchManager_Get(test.manager, 2)->name, "tool");
    CHECK_EQ_STR(PatchManager_Get(test.manager, 2)->title, "Patch tool");
    M_Close(&test);
}

TEST(install_of_an_unknown_patch_fails)
{
    M_CASE test = M_Prepare("unknown");
    Server_AddPatch(test.server, "own", "needs = gone\n");
    const PATCH_EVENTS events = M_Events(&test);
    M_CheckFailure(
        PatchManager_Install(test.manager, "gone", &events),
        "could not install gone: the patch server has no patch gone for "
        "oth06");
    M_CheckFailure(
        PatchManager_Install(test.manager, "own", &events),
        "could not install own: own needs gone: the patch server has no "
        "patch gone");
    M_CheckLog(&test, "");
    CHECK(!Server_Exists(test.patches, "th06/own.zip"));
    M_Close(&test);
}

TEST(list_patches_lists_the_server_in_order)
{
    M_CASE test = M_Prepare("list");
    const PATCH_LISTED *listed;
    int32_t count;
    CHECK(Result_Log(
        PatchManager_ListPatches(test.manager, &listed, &count),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(count, 4);
    CHECK_EQ_STR(listed[0].name, "en");
    CHECK_EQ_STR(listed[0].title, "English");
    CHECK_EQ_STR(listed[0].language, "en");
    CHECK_EQ_STR(listed[1].name, "lib");
    CHECK_EQ_STR(listed[1].title, "Patch lib");
    CHECK_EQ_STR(listed[2].name, "own");
    CHECK_EQ_STR(listed[3].name, "tool");
    CHECK(!Server_Exists(test.patches, "th06/en.zip"));
    M_Close(&test);
}

TEST(list_patches_fails_without_the_server)
{
    M_CASE test = M_Prepare("list_none");
    PatchManager_Close(test.manager);
    test.manager = PatchManager_Open(
        test.patches, "file:///nowhere/", m_Games, 1, Server_Fetch);
    const PATCH_LISTED *listed;
    int32_t count;
    const RESULT result =
        PatchManager_ListPatches(test.manager, &listed, &count);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    CHECK_EQ_INT(count, 0);
    M_Close(&test);
}

TEST(install_of_a_language_pack_for_other_games_fails)
{
    M_CASE test = M_Prepare("other_games");
    Server_AddFile(test.server, "ja", "th07/a.txt", "a");
    Server_AddFile(
        test.server, "ja", "patch.ini", "title = Japanese\nlanguage = ja\n");
    const PATCH_EVENTS events = M_Events(&test);
    M_CheckFailure(
        PatchManager_Install(test.manager, "ja", &events),
        "could not install ja: the patch server has no patch ja for oth06");
    M_CheckLog(&test, "");
    CHECK(!Server_Exists(test.patches, "th06/ja.zip"));
    CHECK(!Server_Exists(test.patches, "th07"));
    CHECK(Result_Log(
        PatchManager_Install(test.manager, "own", &events), LOG_LEVEL_ERROR));
    M_Close(&test);
}

TEST(install_reports_the_patch_that_failed)
{
    M_CASE test = M_Prepare("failed");
    const PATCH_LISTED *listed;
    int32_t count;
    CHECK(Result_Log(
        PatchManager_ListPatches(test.manager, &listed, &count),
        LOG_LEVEL_ERROR));
    char *const zip = Str_Format("%s/newest/th06/lib.zip", test.server);
    CHECK(Result_Log(File_Remove(zip), LOG_LEVEL_ERROR));
    Mem_Free(zip);
    const PATCH_EVENTS events = M_Events(&test);
    const RESULT result = PatchManager_Install(test.manager, "tool", &events);
    CHECK(!IS_OK(result));
    CHECK(Str_StartsWith(result.message, "could not download lib for oth06: "));
    Result_Ignore(result);
    CHECK(strstr(test.log, "started lib (Patch lib)\nfailed lib: ") != nullptr);
    CHECK(strstr(test.log, "done lib") == nullptr);
    CHECK(!Server_Exists(test.patches, "th06/lib.zip"));
    M_Close(&test);
}

TEST(update_downloads_every_known_patch_and_keeps_the_unknown)
{
    M_CASE test = M_Prepare("update");
    const PATCH_EVENTS events = M_Events(&test);
    PatchBuilder_Write(test.patches, "th06/local/patch.ini", "");
    CHECK(Result_Log(
        PatchManager_Install(test.manager, "lib", &events), LOG_LEVEL_ERROR));
    M_CheckLog(
        &test,
        "kept local\n"
        "queued lib\n"
        "started lib (Patch lib)\n"
        "done lib\n");
    Server_AddFile(test.server, "lib", "th06/lib.txt", "newer");
    PatchManager_Close(test.manager);
    M_Open(&test);
    CHECK(Result_Log(
        PatchManager_Update(test.manager, &events), LOG_LEVEL_ERROR));
    M_CheckLog(
        &test,
        "kept local\n"
        "queued lib\n"
        "started lib (Patch lib)\n"
        "done lib\n");
    char *const text =
        Server_ReadZip(test.patches, "th06/lib.zip", "th06/lib.txt");
    CHECK_EQ_STR(text, "newer");
    Mem_Free(text);
    CHECK(Server_Exists(test.patches, "th06/local/patch.ini"));
    CHECK(Result_Log(
        PatchManager_Update(test.manager, &events), LOG_LEVEL_ERROR));
    M_CheckLog(&test, "kept local\ncurrent lib\n");
    M_Close(&test);
}

TEST(install_leaves_the_current_patches_as_they_are)
{
    M_CASE test = M_Prepare("install_current");
    const PATCH_EVENTS events = M_Events(&test);
    CHECK(Result_Log(
        PatchManager_Install(test.manager, "tool", &events), LOG_LEVEL_ERROR));
    Mem_Free(test.log);
    test.log = Str_Dup("");
    CHECK(Result_Log(
        PatchManager_Install(test.manager, "own", &events), LOG_LEVEL_ERROR));
    M_CheckLog(
        &test,
        "current en\n"
        "current lib\n"
        "current tool\n"
        "queued own\n"
        "started own (Patch own)\n"
        "done own\n");
    M_Close(&test);
}

TEST(update_without_installed_patches_fetches_nothing)
{
    M_CASE test = M_Prepare("update_none");
    const PATCH_EVENTS events = M_Events(&test);
    PatchManager_Close(test.manager);
    test.manager = PatchManager_Open(
        test.patches, "file:///nowhere/", m_Games, 1, Server_Fetch);
    CHECK(Result_Log(
        PatchManager_Update(test.manager, &events), LOG_LEVEL_ERROR));
    M_CheckLog(&test, "");
    M_Close(&test);
}

TEST(remove_takes_what_only_it_needs_but_no_language_pack)
{
    M_CASE test = M_Prepare("remove");
    const PATCH_EVENTS events = M_Events(&test);
    CHECK(Result_Log(
        PatchManager_Install(test.manager, "tool", &events), LOG_LEVEL_ERROR));
    Mem_Free(test.log);
    test.log = Str_Dup("");
    M_CheckFailure(
        PatchManager_Remove(test.manager, "lib", &events), "tool needs lib");
    M_CheckFailure(
        PatchManager_Remove(test.manager, "gone", &events),
        "there is no installed patch gone");
    CHECK(Result_Log(
        PatchManager_Remove(test.manager, "tool", &events), LOG_LEVEL_ERROR));
    M_CheckLog(&test, "removed lib\nremoved tool\n");
    CHECK(!Server_Exists(test.patches, "th06/tool.zip"));
    CHECK(!Server_Exists(test.patches, "th06/lib.zip"));
    CHECK(Server_Exists(test.patches, "th06/en.zip"));
    CHECK_EQ_INT(PatchManager_GetCount(test.manager), 1);
    M_Close(&test);
}

TEST(remove_keeps_a_patch_folder)
{
    M_CASE test = M_Prepare("remove_folder");
    const PATCH_EVENTS events = M_Events(&test);
    PatchBuilder_Write(test.patches, "th06/mine/patch.ini", "");
    PatchManager_Close(test.manager);
    M_Open(&test);
    CHECK(Result_Log(
        PatchManager_Remove(test.manager, "mine", &events), LOG_LEVEL_ERROR));
    M_CheckLog(&test, "kept mine\n");
    CHECK(Server_Exists(test.patches, "th06/mine/patch.ini"));
    M_Close(&test);
}
