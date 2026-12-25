#include "patches/catalog.h"
#include "tests/patches/patch_server.h"
#include "tests/test.h"
#include "tests/test_dir.h"

#include "core/base/memory.h"
#include "core/base/string.h"

#include <string.h>

#define M_ARENA_SIZE ((size_t)64 * 1024 * 1024)

typedef struct {
    char *dir;
    ARENA arena;
    const PATCH_CATALOG *catalog;
    PATCH_REMOTE_LIST list;
} M_CASE;

// Opens the patch server <dir>.
static void M_Open(M_CASE *const test)
{
    Arena_Create(&test->arena, "test", M_ARENA_SIZE);
    char *const url = Server_Url(test->dir);
    CHECK(Result_Log(
        PatchCatalog_Load(url, Server_Fetch, &test->arena, &test->catalog),
        LOG_LEVEL_ERROR));
    Mem_Free(url);
    Array_Create(&test->list, Arena_Allocator(&test->arena));
}

static void M_Close(M_CASE *const test)
{
    Arena_Free(&test->arena);
    Mem_Free(test->dir);
}

static void M_CheckList(const M_CASE *const test, const char *const expected)
{
    char *joined = Str_Dup("");
    for (int32_t i = 0; i < test->list.count; i++) {
        char *const longer = Str_Format(
            "%s%s%s", joined, i > 0 ? " " : "", test->list.items[i]->name);
        Mem_Free(joined);
        joined = longer;
    }
    CHECK_EQ_STR(joined, expected);
    Mem_Free(joined);
}

static void M_CheckFails(M_CASE *const test, const char *const name)
{
    const RESULT result =
        PatchCatalog_AddPatch(test->catalog, name, &test->list);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
}

TEST(load_reads_patches_ini)
{
    M_CASE test = { .dir = TestDir_Prepare("load") };
    Server_AddIndex(
        test.dir,
        "[en]\ntitle = English\nlanguage = en\n\n"
        "[base_tsa]\ngames = th06 th07\n");
    M_Open(&test);
    char *const url = Server_Url(test.dir);
    CHECK_EQ_STR(test.catalog->url, url);
    Mem_Free(url);
    CHECK_EQ_INT(test.catalog->listed_count, 2);
    const PATCH_LISTED *const en = PatchCatalog_Find(test.catalog, "en");
    CHECK(en != nullptr);
    CHECK_EQ_STR(en->title, "English");
    CHECK_EQ_STR(en->language, "en");
    const PATCH_LISTED *const tsa = PatchCatalog_Find(test.catalog, "base_tsa");
    CHECK(tsa != nullptr);
    CHECK_EQ_STR(tsa->title, "base_tsa");
    CHECK(tsa->language == nullptr);
    CHECK_EQ_INT(tsa->games.count, 2);
    CHECK(PatchCatalog_Find(test.catalog, "de") == nullptr);
    M_Close(&test);
}

TEST(load_of_a_missing_server_fails)
{
    char *const dir = TestDir_Prepare("load_missing");
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    char *const url = Server_Url(dir);
    const PATCH_CATALOG *catalog;
    const RESULT result =
        PatchCatalog_Load(url, Server_Fetch, &arena, &catalog);
    CHECK(!IS_OK(result));
    CHECK(catalog == nullptr);
    Result_Ignore(result);
    Mem_Free(url);
    Arena_Free(&arena);
    Mem_Free(dir);
}

TEST(load_takes_a_url_without_a_slash)
{
    char *const dir = TestDir_Prepare("no_slash");
    Server_AddIndex(dir, "[a]\n");
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    char *const url = TestDir_FileUrl(dir);
    const PATCH_CATALOG *catalog;
    CHECK(Result_Log(
        PatchCatalog_Load(url, Server_Fetch, &arena, &catalog),
        LOG_LEVEL_ERROR));
    char *const slashed = Server_Url(dir);
    CHECK_EQ_STR(catalog->url, slashed);
    Mem_Free(slashed);
    Mem_Free(url);
    Arena_Free(&arena);
    Mem_Free(dir);
}

TEST(load_of_an_unsafe_name_fails)
{
    char *const dir = TestDir_Prepare("unsafe");
    Server_AddIndex(dir, "[..]\n");
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    char *const url = Server_Url(dir);
    const PATCH_CATALOG *catalog;
    const RESULT result =
        PatchCatalog_Load(url, Server_Fetch, &arena, &catalog);
    CHECK(!IS_OK(result));
    Result_Ignore(result);
    Mem_Free(url);
    Arena_Free(&arena);
    Mem_Free(dir);
}

TEST(find_language_matches_the_tag)
{
    M_CASE test = { .dir = TestDir_Prepare("languages") };
    Server_AddIndex(
        test.dir, "[pt]\nlanguage = pt\n\n[pt_br]\nlanguage = pt-BR\n\n[x]\n");
    M_Open(&test);
    const PATCH_LISTED *const br =
        PatchCatalog_FindLanguage(test.catalog, "pt-br");
    CHECK(br != nullptr);
    CHECK_EQ_STR(br->name, "pt_br");
    const PATCH_LISTED *const pt =
        PatchCatalog_FindLanguage(test.catalog, "pt");
    CHECK(pt != nullptr);
    CHECK_EQ_STR(pt->name, "pt");
    CHECK(PatchCatalog_FindLanguage(test.catalog, "de") == nullptr);
    M_Close(&test);
}

TEST(add_puts_needs_first)
{
    M_CASE test = { .dir = TestDir_Prepare("needs") };
    Server_AddIndex(
        test.dir, "[en]\ntitle = English\n[base]\n[script]\n[tool]\n");
    Server_AddPatch(
        test.dir, "en", "language = en\nneeds = base script tool\n");
    Server_AddPatch(test.dir, "script", "needs = base\n");
    Server_AddPatch(test.dir, "base", "");
    Server_AddPatch(test.dir, "tool", "");
    M_Open(&test);
    CHECK(Result_Log(
        PatchCatalog_AddPatch(test.catalog, "en", &test.list),
        LOG_LEVEL_ERROR));
    M_CheckList(&test, "base script tool en");
    const PATCH_REMOTE *const en = test.list.items[test.list.count - 1];
    CHECK_EQ_STR(en->title, "English");
    CHECK_EQ_STR(en->manifest->language, "en");
    char *const folder = Server_Url(test.dir);
    char *const url = Str_Format("%sen/", folder);
    Mem_Free(folder);
    CHECK_EQ_STR(en->url, url);
    Mem_Free(url);
    M_Close(&test);
}

TEST(add_keeps_patches_that_the_list_holds)
{
    M_CASE test = { .dir = TestDir_Prepare("again") };
    Server_AddIndex(test.dir, "[a]\n[b]\n");
    Server_AddPatch(test.dir, "a", "needs = b\n");
    Server_AddPatch(test.dir, "b", "");
    M_Open(&test);
    CHECK(Result_Log(
        PatchCatalog_AddPatch(test.catalog, "b", &test.list), LOG_LEVEL_ERROR));
    CHECK(Result_Log(
        PatchCatalog_AddPatch(test.catalog, "a", &test.list), LOG_LEVEL_ERROR));
    M_CheckList(&test, "b a");
    M_Close(&test);
}

TEST(add_leaves_out_a_cycle)
{
    M_CASE test = { .dir = TestDir_Prepare("cycle") };
    Server_AddIndex(test.dir, "[a]\n[b]\n");
    Server_AddPatch(test.dir, "a", "needs = b\n");
    Server_AddPatch(test.dir, "b", "needs = a\n");
    M_Open(&test);
    CHECK(Result_Log(
        PatchCatalog_AddPatch(test.catalog, "a", &test.list), LOG_LEVEL_ERROR));
    M_CheckList(&test, "b a");
    M_Close(&test);
}

TEST(add_with_a_missing_need_fails_and_keeps_the_list)
{
    M_CASE test = { .dir = TestDir_Prepare("missing_need") };
    Server_AddIndex(test.dir, "[a]\n[b]\n[c]\n");
    Server_AddPatch(test.dir, "a", "needs = b gone\n");
    Server_AddPatch(test.dir, "b", "");
    Server_AddPatch(test.dir, "c", "");
    M_Open(&test);
    CHECK(Result_Log(
        PatchCatalog_AddPatch(test.catalog, "c", &test.list), LOG_LEVEL_ERROR));
    const RESULT result = PatchCatalog_AddPatch(test.catalog, "a", &test.list);
    CHECK(!IS_OK(result));
    CHECK(
        result.message != nullptr
        && strstr(result.message, "a needs gone") != nullptr);
    Result_Ignore(result);
    M_CheckList(&test, "c");
    M_Close(&test);
}

TEST(add_of_an_unknown_patch_fails)
{
    M_CASE test = { .dir = TestDir_Prepare("unknown") };
    Server_AddIndex(test.dir, "[a]\n");
    Server_AddPatch(test.dir, "a", "");
    M_Open(&test);
    M_CheckFails(&test, "b");
    M_CheckFails(&test, "x/a");
    CHECK_EQ_INT(test.list.count, 0);
    M_Close(&test);
}

TEST(add_of_a_listed_patch_without_patch_ini_fails)
{
    M_CASE test = { .dir = TestDir_Prepare("no_patch_ini") };
    Server_AddIndex(test.dir, "[a]\n");
    M_Open(&test);
    M_CheckFails(&test, "a");
    M_Close(&test);
}
