#include "patches/format.h"
#include "tests/test.h"

#include "core/base/log.h"

#include <string.h>

#define M_ARENA_SIZE ((size_t)1024 * 1024)

#define M_HASH                                                                 \
    "0123456789abcdef0123456789abcdef0123456789abcdef0123456789abcdef"

// Parses text as files.txt and checks that it fails with message.
static void M_CheckFilesFail(const char *const text, const char *const message)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    PATCH_FILE_INFO_LIST files;
    const RESULT result =
        PatchFormat_ParseFiles(text, strlen(text), &arena, &files);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, message) != nullptr);
    Result_Ignore(result);
    Arena_Free(&arena);
}

TEST(names_and_paths_become_names_on_disk)
{
    CHECK(PatchFormat_IsSafeName("en"));
    CHECK(!PatchFormat_IsSafeName(""));
    CHECK(!PatchFormat_IsSafeName(".."));
    CHECK(!PatchFormat_IsSafeName("a/b"));
    CHECK(!PatchFormat_IsSafeName("a:b"));
    CHECK(PatchFormat_IsSafePath("th04/images/a.png"));
    CHECK(!PatchFormat_IsSafePath("th04//a.png"));
    CHECK(!PatchFormat_IsSafePath("../a.png"));
    CHECK(!PatchFormat_IsSafePath("th04\\a.png"));
}

TEST(index_lists_the_sections_by_name)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    const char *const text =
        "[mod]\n"
        "[en]\n"
        "title = English\n"
        "language = en\n"
        "games = th01 th06\n";
    PATCH_LISTED *listed;
    int32_t count;
    CHECK(Result_Log(
        PatchFormat_ParseIndex(text, strlen(text), &arena, &listed, &count),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(count, 2);
    CHECK_EQ_STR(listed[0].name, "en");
    CHECK_EQ_STR(listed[0].title, "English");
    CHECK_EQ_STR(listed[0].language, "en");
    CHECK_EQ_INT(listed[0].games.count, 2);
    CHECK(PatchFormat_HasName(&listed[0].games, "th06"));
    CHECK_EQ_STR(listed[1].name, "mod");
    CHECK_EQ_STR(listed[1].title, "mod");
    CHECK(listed[1].language == nullptr);
    CHECK_EQ_INT(listed[1].games.count, 0);
    Arena_Free(&arena);
}

TEST(index_with_an_invalid_name_fails)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    const char *const text = "[en]\n[a/b]\n";
    PATCH_LISTED *listed;
    int32_t count;
    const RESULT result =
        PatchFormat_ParseIndex(text, strlen(text), &arena, &listed, &count);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "[a/b] is not a valid patch name") != nullptr);
    Result_Ignore(result);
    Arena_Free(&arena);
}

TEST(manifest_reads_its_keys)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    const char *const text =
        "title = English\n"
        "version = 3\n"
        "language = en\n"
        "needs = base fonts\n"
        "fonts = th06/a.ttf\n"
        "credits = credits.txt\n";
    const PATCH_MANIFEST *manifest;
    CHECK(Result_Log(
        PatchFormat_ParseManifest(text, strlen(text), "en", &arena, &manifest),
        LOG_LEVEL_ERROR));
    CHECK_EQ_STR(manifest->title, "English");
    CHECK_EQ_STR(manifest->version, "3");
    CHECK_EQ_STR(manifest->language, "en");
    CHECK_EQ_INT(manifest->needs.count, 2);
    CHECK_EQ_STR(manifest->needs.items[1], "fonts");
    CHECK_EQ_STR(manifest->fonts.items[0], "th06/a.ttf");
    CHECK_EQ_STR(manifest->credits, "credits.txt");
    CHECK_EQ_INT(manifest->games.count, 0);
    Arena_Free(&arena);
}

TEST(empty_manifest_takes_the_name_as_title)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    const PATCH_MANIFEST *manifest;
    CHECK(Result_Log(
        PatchFormat_ParseManifest("", 0, "mod", &arena, &manifest),
        LOG_LEVEL_ERROR));
    CHECK_EQ_STR(manifest->title, "mod");
    CHECK_EQ_STR(manifest->version, "");
    CHECK(manifest->language == nullptr);
    CHECK(manifest->credits == nullptr);
    Arena_Free(&arena);
}

TEST(manifest_with_an_invalid_need_fails)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    const char *const text = "needs = base ../up\n";
    const PATCH_MANIFEST *manifest;
    const RESULT result =
        PatchFormat_ParseManifest(text, strlen(text), "en", &arena, &manifest);
    CHECK(!IS_OK(result));
    CHECK(strstr(result.message, "../up is not a valid patch name") != nullptr);
    Result_Ignore(result);
    Arena_Free(&arena);
}

TEST(files_lists_hash_size_and_path)
{
    ARENA arena;
    Arena_Create(&arena, "test", M_ARENA_SIZE);
    const char *const text =
        "# th04\n"
        "\n" M_HASH
        " 12 th04/strings.toml\r\n"
        "0123456789ABCDEF0123456789ABCDEF"
        "0123456789ABCDEF0123456789ABCDEF 0 a b.png";
    PATCH_FILE_INFO_LIST files;
    CHECK(Result_Log(
        PatchFormat_ParseFiles(text, strlen(text), &arena, &files),
        LOG_LEVEL_ERROR));
    CHECK_EQ_INT(files.count, 2);
    CHECK_EQ_STR(files.items[0].sha256, M_HASH);
    CHECK(files.items[0].size == 12);
    CHECK_EQ_STR(files.items[0].path, "th04/strings.toml");
    CHECK_EQ_STR(files.items[1].sha256, M_HASH);
    CHECK(files.items[1].size == 0);
    CHECK_EQ_STR(files.items[1].path, "a b.png");
    Arena_Free(&arena);
}

TEST(files_with_a_malformed_line_fail_with_its_number)
{
    M_CheckFilesFail("abc 1 a.txt\n", "files.txt line 1: no SHA-256 hash");
    M_CheckFilesFail(M_HASH "\n", "files.txt line 1: no SHA-256 hash");
    M_CheckFilesFail("#\n" M_HASH " x a.txt\n", "files.txt line 2: no size");
    M_CheckFilesFail(M_HASH " 1 ../a.txt\n", "../a.txt is not a valid path");
    M_CheckFilesFail(M_HASH " 1 \n", " is not a valid path");
    M_CheckFilesFail(
        M_HASH " 1 a.txt\n" M_HASH " 2 a.txt\n",
        "files.txt line 2: a.txt comes twice");
}
