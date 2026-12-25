#include "patches/manager.h"
#include "tests/patches/patch_server.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"
#include "core/base/string.h"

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

static void M_Started(
    void *const user, const PATCH_ENTRY *const patch, const int32_t files)
{
    M_Log(user, "started %s (%s) %d", patch->name, patch->title, files);
}

static void M_FileDone(
    void *const user, const PATCH_ENTRY *const patch, const char *const file)
{
    M_Log(user, "file %s %s", patch->name, file);
}

static void M_Done(
    void *const user, const PATCH_ENTRY *const patch,
    const PATCH_COUNTS *const counts)
{
    M_Log(
        user, "done %s %d %d %d", patch->name, counts->downloaded,
        counts->up_to_date, counts->removed);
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

static void M_Replaced(
    void *const user, const char *const old, const char *const by)
{
    M_Log(user, "replaced %s by %s", old, by != nullptr ? by : "nothing");
}

static PATCH_EVENTS M_Events(M_CASE *const test)
{
    return (PATCH_EVENTS) {
        .user = test,
        .patch_queued = M_Queued,
        .patch_started = M_Started,
        .file_done = M_FileDone,
        .patch_done = M_Done,
        .patch_failed = M_Failed,
        .patch_kept = M_Kept,
        .patch_removed = M_Removed,
        .patch_replaced = M_Replaced,
    };
}

// Adds the patch name to the server, with the given lines for patch.ini
// and one file below th06/.
static void M_AddPatch(
    const M_CASE *const test, const char *const name, const char *const lines)
{
    Server_AddPatch(test->server, name, lines);
    char *const file = Str_Format("th06/%s.txt", name);
    char *const entry = Server_Entry(file, name);
    Server_AddFile(test->server, name, "files.txt", entry);
    Server_AddFile(test->server, name, file, name);
    Mem_Free(entry);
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
    Server_AddIndex(
        test.server,
        "[tool]\n[lib]\n[en]\ntitle = English\nlanguage = en\n[own]\n");
    M_AddPatch(&test, "tool", "needs = lib en\n");
    M_AddPatch(&test, "lib", "");
    M_AddPatch(&test, "en", "language = en\n");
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
        "started tool (Patch tool) 1\n"
        "file tool th06/tool.txt\n"
        "done tool 1 0 0\n"
        "started en (Patch en) 1\n"
        "file en th06/en.txt\n"
        "done en 1 0 0\n"
        "started lib (Patch lib) 1\n"
        "file lib th06/lib.txt\n"
        "done lib 1 0 0\n");
    CHECK(Server_Exists(test.patches, "tool/th06/tool.txt"));
    CHECK(Server_Exists(test.patches, "tool/patch.ini"));
    CHECK(Server_Exists(test.patches, "tool/files.txt"));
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
        "could not install gone: the patch server has no patch gone");
    M_CheckFailure(
        PatchManager_Install(test.manager, "own", &events),
        "could not install own: own needs gone: the patch server has no "
        "patch gone");
    M_CheckLog(&test, "");
    CHECK(!Server_Exists(test.patches, "own"));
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
    CHECK_EQ_STR(listed[1].title, "lib");
    CHECK_EQ_STR(listed[2].name, "own");
    CHECK_EQ_STR(listed[3].name, "tool");
    CHECK(!Server_Exists(test.patches, "en"));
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

TEST(install_of_a_language_pack_without_game_files_fails)
{
    M_CASE test = M_Prepare("no_game_files");
    char *const entry = Server_Entry("th07/en.txt", "x");
    Server_AddFile(test.server, "en", "files.txt", entry);
    Mem_Free(entry);
    const PATCH_EVENTS events = M_Events(&test);
    M_CheckFailure(
        PatchManager_Install(test.manager, "en", &events),
        "Patch en (en) has no files for oth06");
    M_CheckLog(&test, "");
    CHECK(!Server_Exists(test.patches, "en"));
    CHECK(Result_Log(
        PatchManager_Install(test.manager, "own", &events), LOG_LEVEL_ERROR));
    M_Close(&test);
}

TEST(install_reports_the_patch_that_failed)
{
    M_CASE test = M_Prepare("failed");
    char *const entry = Server_Entry("th06/missing.txt", "x");
    Server_AddFile(test.server, "lib", "files.txt", entry);
    Mem_Free(entry);
    const PATCH_EVENTS events = M_Events(&test);
    const RESULT result = PatchManager_Install(test.manager, "tool", &events);
    CHECK(!IS_OK(result));
    CHECK(Str_StartsWith(
        result.message, "could not download lib: 1 files did not arrive: "));
    Result_Ignore(result);
    CHECK(
        strstr(
            test.log,
            "started lib (Patch lib) 1\n"
            "failed lib: 1 files did not arrive: ")
        != nullptr);
    CHECK(strstr(test.log, "done lib") == nullptr);
    CHECK(!Server_Exists(test.patches, "lib/patch.ini"));
    M_Close(&test);
}

TEST(update_skips_what_this_manager_updated_and_keeps_the_unknown)
{
    M_CASE test = M_Prepare("update");
    const PATCH_EVENTS events = M_Events(&test);
    PatchBuilder_Write(test.patches, "local/patch.ini", "");
    CHECK(Result_Log(
        PatchManager_Install(test.manager, "lib", &events), LOG_LEVEL_ERROR));
    M_CheckLog(
        &test,
        "queued lib\n"
        "kept local\n"
        "started lib (Patch lib) 1\n"
        "file lib th06/lib.txt\n"
        "done lib 1 0 0\n");
    CHECK(Result_Log(
        PatchManager_Update(test.manager, &events), LOG_LEVEL_ERROR));
    M_CheckLog(&test, "kept local\n");
    PatchManager_Close(test.manager);
    M_Open(&test);
    CHECK(Result_Log(
        PatchManager_Update(test.manager, &events), LOG_LEVEL_ERROR));
    M_CheckLog(
        &test,
        "kept local\n"
        "queued lib\n"
        "done lib 0 1 0\n");
    M_Close(&test);
}

// Installs, in the old layout, the language pack thpatch/lang_en, which
// needs nmlgc/base, and nmlgc/own.
static void M_AddOld(const M_CASE *const test)
{
    PatchBuilder_Write(
        test->patches, "thpatch/lang_en/patch.js",
        "{\"dependencies\": [\"nmlgc/base\"]}");
    PatchBuilder_Write(
        test->patches, "thpatch/lang_en/files.js", "{\"th06/old.txt\": 1}");
    PatchBuilder_Write(test->patches, "thpatch/lang_en/th06/old.txt", "old");
    PatchBuilder_Write(test->patches, "thpatch/repo.js", "{}");
    PatchBuilder_Write(test->patches, "nmlgc/base/patch.js", "{}");
    PatchBuilder_Write(test->patches, "nmlgc/own/patch.js", "{}");
    PatchBuilder_Write(test->patches, "nmlgc/repo.js", "{}");
}

TEST(update_replaces_the_old_layout)
{
    M_CASE test = M_Prepare("replace");
    M_AddOld(&test);
    const PATCH_EVENTS events = M_Events(&test);
    CHECK(Result_Log(
        PatchManager_Update(test.manager, &events), LOG_LEVEL_ERROR));
    M_CheckLog(
        &test,
        "queued own\n"
        "queued en\n"
        "started own (Patch own) 1\n"
        "file own th06/own.txt\n"
        "done own 1 0 0\n"
        "started en (Patch en) 1\n"
        "file en th06/en.txt\n"
        "done en 1 0 0\n"
        "replaced nmlgc/base by nothing\n"
        "replaced nmlgc/own by own\n"
        "replaced thpatch/lang_en by en\n");
    CHECK(Server_Exists(test.patches, "en/patch.ini"));
    CHECK(Server_Exists(test.patches, "own/patch.ini"));
    CHECK(!Server_Exists(test.patches, "thpatch"));
    CHECK(!Server_Exists(test.patches, "nmlgc"));
    CHECK_EQ_INT(PatchManager_GetCount(test.manager), 2);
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
    CHECK(!Server_Exists(test.patches, "tool"));
    CHECK(!Server_Exists(test.patches, "lib/patch.ini"));
    CHECK(Server_Exists(test.patches, "en/patch.ini"));
    CHECK_EQ_INT(PatchManager_GetCount(test.manager), 1);
    M_Close(&test);
}
