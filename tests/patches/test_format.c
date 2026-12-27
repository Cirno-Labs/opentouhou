#include "patches/format.h"
#include "tests/test.h"

#include "core/base/log.h"

#include <string.h>

#define M_ARENA_SIZE ((size_t)1024 * 1024)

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
