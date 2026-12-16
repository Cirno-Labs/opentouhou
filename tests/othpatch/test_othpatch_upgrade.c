#include "othpatch/install.h"
#include "tests/othpatch/fake_program.h"
#include "tests/othpatch/main_case.h"
#include "tests/test.h"
#include "tests/thcrap/patch_server.h"
#include "tests/zip_builder.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/hash/sha256.h"

#include <SDL3/SDL.h>
#include <stdio.h>
#include <string.h>

static char *M_GamePath(const MAIN_CASE *const test)
{
    ARENA arena;
    Arena_Create(&arena, "main test", 1 << 16);
    const char *const path = Install_GetGamePath(
        Install_GetPlatform(), test->program, "th06", &arena);
    char *const relative = Str_Dup(path + strlen(test->program) + 1);
    Arena_Free(&arena);
    return relative;
}

// Writes a game beside othpatch, in the form of the platform's packages,
// that prints output and exits with status.
static void M_WriteGameProgram(
    const MAIN_CASE *const test, const char *const output, const int status)
{
    char *const path = M_GamePath(test);
    FakeProgram_Write(test->program, path, output, status);
    Mem_Free(path);
}

// Writes a game beside othpatch that prints version.
static void M_WriteGame(const MAIN_CASE *const test, const char *const version)
{
    char *const output = Str_Format("th06 %s\n", version);
    M_WriteGameProgram(test, output, 0);
    Mem_Free(output);
}

// Returns an othpatch that prints version.
static FAKE_PROGRAM M_Othpatch(const char *const version)
{
    char *const output = Str_Format("othpatch %s\n", version);
    const FAKE_PROGRAM program = FakeProgram_Build(output, 0);
    Mem_Free(output);
    return program;
}

static void M_CheckOthpatch(const MAIN_CASE *const test, const char *const text)
{
    char *const othpatch =
        Server_Read(test->program, Install_GetPlatform()->othpatch);
    CHECK_EQ_STR(othpatch, text);
    Mem_Free(othpatch);
}

// Checks that the othpatch beside the game is the one that prints
// version.
static void M_CheckOthpatchVersion(
    const MAIN_CASE *const test, const char *const version)
{
    char *const output = Str_Format("othpatch %s\n", version);
    CHECK(FakeProgram_Equals(
        test->program, Install_GetPlatform()->othpatch, output, 0));
    Mem_Free(output);
}

// Writes the package of release version to the server, with the game
// that prints version and an othpatch that prints othpatch_version, and
// returns its digest. Sets the package size of the test.
static void M_WritePackage(
    MAIN_CASE *const test, const char *const version,
    const char *const othpatch_version, char digest[SHA256_HEX_SIZE])
{
    const INSTALL_PLATFORM *const platform = Install_GetPlatform();
    char *const output = Str_Format("th06 %s\n", version);
    const FAKE_PROGRAM script = FakeProgram_Build(output, 0);
    Mem_Free(output);
    const FAKE_PROGRAM othpatch = M_Othpatch(othpatch_version);
    char *const game = platform->bundle
        ? Str_Format("oth06%s/Contents/MacOS/oth06", platform->game_suffix)
        : Str_Format("oth06%s", platform->game_suffix);
    const ZIP_BUILDER_ENTRY entries[] = {
        { game, script.data, script.size, 0100755, true },
        { platform->othpatch, othpatch.data, othpatch.size, 0100755, true },
        { "README.txt", "readme", 6, 0100644, true },
    };
    const ZIP_BUILDER_ARCHIVE archive = ZipBuilder_Build(entries, 3);
    char *const path =
        Str_Format("%s/oth06-%s-%s.zip", test->server, version, platform->name);
    CHECK(SDL_SaveFile(path, archive.data, archive.size));
    Sha256_ComputeHex(archive.data, archive.size, digest);
    snprintf(
        test->package_size, sizeof(test->package_size), "%.1f",
        (double)archive.size / (1024.0 * 1024.0));
    Mem_Free(path);
    Mem_Free(archive.data);
    Mem_Free(game);
    Mem_Free(othpatch.data);
    Mem_Free(script.data);
}

// Writes the index with one release of oth06, whose package has digest,
// or no digest when digest is nullptr. A release without files has no
// package. A development version beside it does not count.
static void M_WriteReleases(
    MAIN_CASE *const test, const char *const version, const char *const digest,
    const bool files)
{
    const char *const platform = Install_GetPlatform()->name;
    char *const digest_member = digest != nullptr
        ? Str_Format(", \"sha256\": \"%s\"", digest)
        : Str_Dup("");
    char *const file = files
        ? Str_Format(
              "\"%s\": {\"name\": \"oth06-%s-%s.zip\", \"url\": "
              "\"%s/oth06-%s-%s.zip\"%s}",
              platform, version, platform, test->server_url, version, platform,
              digest_member)
        : Str_Dup("");
    Mem_Free(test->game_entries);
    test->game_entries = Str_Format(
        "{\"version\": \"9.9.9-dev\", \"files\": {}}, "
        "{\"version\": \"%s\", \"othpatch\": \"0.5.0\", \"files\": {%s}}",
        version, file);
    MainCase_WriteIndex(test);
    Mem_Free(file);
    Mem_Free(digest_member);
}

static MAIN_CASE M_PrepareUpdate(
    const char *const name, const char *const installed,
    const char *const released)
{
    MAIN_CASE test = MainCase_PrepareBeside(name, nullptr);
    MainCase_AddNetwork(&test);
    M_WriteGame(&test, installed);
    char digest[SHA256_HEX_SIZE];
    M_WritePackage(&test, released, "0.5.0", digest);
    M_WriteReleases(&test, released, digest, true);
    return test;
}

static void M_CheckGame(const MAIN_CASE *const test, const char *const version)
{
    char *const path = M_GamePath(test);
    char *const output = Str_Format("th06 %s\n", version);
    CHECK(FakeProgram_Equals(test->program, path, output, 0));
    Mem_Free(output);
    Mem_Free(path);
}

#define M_GAME_HEADING "\nChecking for oth06 updates...\n"

TEST(newer_release_without_a_terminal_is_only_announced)
{
    MAIN_CASE test = M_PrepareUpdate("update_notice", "0.1.0", "0.2.0");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckOutput(
        &test,
        MAIN_CASE_OTHPATCH_SECTION M_GAME_HEADING
        "oth06 0.2.0 is out (you have 0.1.0).\n"
        "Kept oth06 0.1.0. Run othpatch --update to install "
        "it.\n" MAIN_CASE_ALL_DONE);
    M_CheckGame(&test, "0.1.0");
    MainCase_Close(&test);
}

TEST(update_option_installs_the_game_and_othpatch)
{
    MAIN_CASE test = M_PrepareUpdate("update_option", "0.1.0", "0.10.0");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test,
        MAIN_CASE_OTHPATCH_SECTION M_GAME_HEADING
        "oth06 0.10.0 is out (you have 0.1.0).\n"
        "oth06 0.10.0: %3$s MB\n"
        "Updated oth06 from 0.1.0 to 0.10.0.\n"
        "Updated othpatch from 0.1.0 to 0.5.0. The next run uses the new "
        "one.\n" MAIN_CASE_ALL_DONE);
    M_CheckGame(&test, "0.10.0");
    M_CheckOthpatchVersion(&test, "0.5.0");
    CHECK(!Server_Exists(test.program, "README.txt"));
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckOutput(
        &test, M_GAME_HEADING "You already have the newest oth06 (0.10.0).\n");
    MainCase_Close(&test);
}

TEST(terminal_redraws_the_bar_of_a_release)
{
    MAIN_CASE test = M_PrepareUpdate("update_terminal", "0.1.0", "0.2.0");
    test.terminal = MAIN_OUTPUT_TERMINAL;
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test,
        "oth06 0.2.0 is out (you have 0.1.0).\n"
        "\roth06 0.2.0 [####################] %3$s/%3$s MB\n"
        "Updated oth06 from 0.1.0 to 0.2.0.\n");
    MainCase_Close(&test);
}

TEST(yes_at_the_question_installs_the_game)
{
    MAIN_CASE test = M_PrepareUpdate("update_yes", "0.1.0", "0.2.0");
    const char *const answers[] = { " Yes\n", "\n" };
    for (size_t i = 0; i < ARRAY_SIZE(answers); i++) {
        M_WriteGame(&test, "0.1.0");
        test.answer = answers[i];
        CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
        MainCase_CheckOutput(
            &test,
            M_GAME_HEADING
            "oth06 0.2.0 is out (you have 0.1.0).\n"
            "Install it now? [Y/n] oth06 0.2.0: %3$s MB\n"
            "Updated oth06 from 0.1.0 to 0.2.0.\n");
        M_CheckGame(&test, "0.2.0");
    }
    MainCase_Close(&test);
}

TEST(other_answers_at_the_question_keep_the_game)
{
    MAIN_CASE test = M_PrepareUpdate("update_no", "0.1.0", "0.2.0");
    const char *const answers[] = { "n\n", "No\n", "yess\n", "" };
    for (size_t i = 0; i < ARRAY_SIZE(answers); i++) {
        test.answer = answers[i];
        CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
        MainCase_CheckOutput(
            &test,
            "oth06 0.2.0 is out (you have 0.1.0).\n"
            "Install it now? [Y/n] Kept oth06 0.1.0. Run othpatch again to "
            "update.\n" MAIN_CASE_ALL_DONE);
        M_CheckGame(&test, "0.1.0");
    }
    MainCase_Close(&test);
}

TEST(same_or_older_release_is_up_to_date)
{
    MAIN_CASE test = M_PrepareUpdate("update_same", "0.2.0", "0.2.0");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test,
        M_GAME_HEADING
        "You already have the newest oth06 (0.2.0).\n" MAIN_CASE_ALL_DONE);
    MainCase_Close(&test);
    test = M_PrepareUpdate("update_older", "0.3.0", "0.2.0");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(&test, "You already have the newest oth06 (0.3.0).\n");
    M_CheckGame(&test, "0.3.0");
    MainCase_Close(&test);
}

TEST(development_build_is_never_updated)
{
    MAIN_CASE test = M_PrepareUpdate("update_dev", "0.1.0-3-gabcdef0", "0.2.0");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test,
        M_GAME_HEADING
        "oth06 0.1.0-3-gabcdef0 is a development build, so othpatch does not "
        "update it.\n" MAIN_CASE_ALL_DONE);
    M_CheckGame(&test, "0.1.0-3-gabcdef0");
    MainCase_Close(&test);
}

TEST(digest_mismatch_fails_the_update)
{
    MAIN_CASE test = M_PrepareUpdate("update_digest", "0.1.0", "0.2.0");
    M_WriteReleases(
        &test, "0.2.0",
        "0000000000000000000000000000000000000000000000000000000000000000",
        true);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 1);
    MainCase_CheckOutput(
        &test,
        "oth06 0.2.0 is out (you have 0.1.0).\n"
        "oth06 0.2.0: %3$s MB\n"
        "Could not update oth06 to 0.2.0: oth06-0.2.0-");
    MainCase_CheckOutput(&test, " instead of 0000");
    MainCase_CheckOutput(&test, ".\n" MAIN_CASE_SOMETHING_FAILED);
    M_CheckGame(&test, "0.1.0");
    MainCase_Close(&test);
}

TEST(release_without_a_package_is_announced)
{
    MAIN_CASE test = M_PrepareUpdate("update_no_asset", "0.1.0", "0.2.0");
    M_WriteReleases(&test, "0.2.0", nullptr, false);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    char *const expected = Str_Format(
        M_GAME_HEADING
        "oth06 0.2.0 is out, but not for %s.\n" MAIN_CASE_ALL_DONE,
        Install_GetPlatform()->name);
    MainCase_CheckOutput(&test, expected);
    Mem_Free(expected);
    M_CheckGame(&test, "0.1.0");
    MainCase_Close(&test);
}

TEST(release_without_a_digest_fails_the_update)
{
    MAIN_CASE test = M_PrepareUpdate("update_no_digest", "0.1.0", "0.2.0");
    M_WriteReleases(&test, "0.2.0", nullptr, true);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 1);
    MainCase_CheckOutput(
        &test,
        "oth06 0.2.0 is out (you have 0.1.0).\n"
        "Could not update oth06 to 0.2.0: the index gives no SHA-256 digest "
        "of oth06-0.2.0-");
    M_CheckGame(&test, "0.1.0");
    MainCase_Close(&test);
}

TEST(release_under_the_game_id_is_not_found)
{
    MAIN_CASE test = M_PrepareUpdate("update_game_id", "0.1.0", "0.2.0");
    char *const text = Str_Format(
        "{\"format\": 1, \"programs\": {\"th06\": [%s], \"othpatch\": "
        "[%s]}}",
        test.game_entries, test.othpatch_entries);
    PatchBuilder_Write(test.server, "releases.json", text);
    Mem_Free(text);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test,
        M_GAME_HEADING
        "There is no release of oth06 yet.\n" MAIN_CASE_ALL_DONE);
    M_CheckGame(&test, "0.1.0");
    MainCase_Close(&test);
}

TEST(game_without_a_release_skips_the_upgrade_but_downloads_its_patches)
{
    MAIN_CASE test = M_PrepareUpdate("two_games", "0.1.0", "0.2.0");
    ARENA arena;
    Arena_Create(&arena, "main test", 1 << 16);
    const char *const th99_path = Install_GetGamePath(
        Install_GetPlatform(), test.program, "th99", &arena);
    FakeProgram_Write(
        test.program, th99_path + strlen(test.program) + 1, "th99 0.1.0\n", 0);
    Arena_Free(&arena);
    const char *const neighbors[] = { "nmlgc" };
    Server_AddRepo(
        test.server, "thpatch", neighbors, 1,
        "\"lang_en\": \"English language pack\"");
    Server_AddRepo(test.server, "nmlgc", nullptr, 0, "\"base\": \"\"");
    MainCase_AddTitledPatch(
        test.server, "thpatch", "lang_en", "English",
        "\"dependencies\": [\"nmlgc/base\"]");
    const char *const lang_files[] = {
        "th06/lang_en.jdiff",
        "th99/lang_en.jdiff",
    };
    MainCase_AddFiles(test.server, "thpatch", "lang_en", lang_files, 2);
    MainCase_AddTitledPatch(test.server, "nmlgc", "base", "Base patch", "");
    const char *const base_files[] = { "base.js" };
    MainCase_AddFiles(test.server, "nmlgc", "base", base_files, 1);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test, "There is no release of oth99 yet.\n" MAIN_CASE_ALL_DONE);
    CHECK(Server_Exists(test.patches, "thpatch/lang_en/th06/lang_en.jdiff"));
    CHECK(Server_Exists(test.patches, "thpatch/lang_en/th99/lang_en.jdiff"));
    M_CheckGame(&test, "0.2.0");
    MainCase_Close(&test);
}

TEST(failed_check_fails_each_section_but_not_the_patches)
{
    MAIN_CASE test = MainCase_PrepareBeside("update_offline", nullptr);
    MainCase_AddNetwork(&test);
    Mem_Free(test.releases);
    test.releases = Str_Format("%s/missing.json", test.server_url);
    M_WriteGame(&test, "0.1.0");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 1);
    MainCase_CheckOutput(&test, "Saved language = en to ");
    MainCase_CheckOutput(
        &test,
        "\nChecking for othpatch updates...\nCould not check for updates: ");
    MainCase_CheckOutput(&test, M_GAME_HEADING "Could not check for updates: ");
    MainCase_CheckOutput(&test, ".\n" MAIN_CASE_SOMETHING_FAILED);
    M_CheckGame(&test, "0.1.0");
    MainCase_Close(&test);
}

TEST(game_that_gives_no_version_fails_its_section)
{
    MAIN_CASE test = M_PrepareUpdate("update_broken", "0.1.0", "0.2.0");
    M_WriteGameProgram(&test, "", 1);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 1);
    MainCase_CheckOutput(
        &test, M_GAME_HEADING "Could not read the version of oth06: ");
    MainCase_Close(&test);
}

TEST(leftovers_of_an_update_are_removed)
{
    MAIN_CASE test = M_PrepareUpdate("update_leftovers", "0.1.0", "0.1.0");
    const INSTALL_PLATFORM *const platform = Install_GetPlatform();
    char *const old = Str_Format("%s.old", platform->othpatch);
    char *const staged = Str_Format("oth06%s.new", platform->game_suffix);
    PatchBuilder_Write(test.program, old, "x");
    PatchBuilder_Write(test.program, staged, "x");
    PatchBuilder_Write(test.program, "notes.old", "x");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    CHECK(!Server_Exists(test.program, old));
    CHECK(!Server_Exists(test.program, staged));
    CHECK(Server_Exists(test.program, "notes.old"));
    Mem_Free(staged);
    Mem_Free(old);
    MainCase_Close(&test);
}

TEST(older_othpatch_of_a_game_package_is_skipped)
{
    MAIN_CASE test = M_PrepareUpdate("update_older_othpatch", "0.1.0", "0.2.0");
    test.version = "0.6.0";
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test,
        "\nChecking for othpatch updates...\n"
        "You already have the newest othpatch (0.6.0).\n" M_GAME_HEADING
        "oth06 0.2.0 is out (you have 0.1.0).\n"
        "oth06 0.2.0: %3$s MB\n"
        "Updated oth06 from 0.1.0 to 0.2.0.\n" MAIN_CASE_ALL_DONE);
    M_CheckGame(&test, "0.2.0");
    M_CheckOthpatch(&test, "");
    MainCase_Close(&test);
}

TEST(development_othpatch_is_never_replaced)
{
    MAIN_CASE test = M_PrepareUpdate("update_dev_othpatch", "0.1.0", "0.2.0");
    test.version = "0.1.0-3-gabcdef0";
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test,
        "\nChecking for othpatch updates...\n"
        "othpatch 0.1.0-3-gabcdef0 is a development build, so othpatch does "
        "not update it.\n");
    MainCase_CheckOutput(
        &test, "Updated oth06 from 0.1.0 to 0.2.0.\n" MAIN_CASE_ALL_DONE);
    M_CheckGame(&test, "0.2.0");
    M_CheckOthpatch(&test, "");
    MainCase_Close(&test);
}

// Writes the index with othpatch release <version>, whose
// executable for the platform holds contents and has digest, or the digest
// of contents when digest is nullptr.
static void M_WriteOthpatchRelease(
    MAIN_CASE *const test, const char *const version,
    const char *const contents, const char *const digest)
{
    const INSTALL_PLATFORM *const platform = Install_GetPlatform();
    char *const name = Str_Format(
        "othpatch-%s-%s%s", version, platform->name,
        platform->othpatch + strlen("othpatch"));
    PatchBuilder_Write(test->server, name, contents);
    char computed[SHA256_HEX_SIZE];
    Sha256_ComputeHex(contents, strlen(contents), computed);
    Mem_Free(test->othpatch_entries);
    test->othpatch_entries = Str_Format(
        "{\"version\": \"9.9.9-dev\", \"files\": {}}, "
        "{\"version\": \"%s\", \"files\": {\"%s\": {\"name\": \"%s\", "
        "\"url\": \"%s/%s\", \"sha256\": \"%s\"}}}",
        version, platform->name, name, test->server_url, name,
        digest != nullptr ? digest : computed);
    MainCase_WriteIndex(test);
    Mem_Free(name);
}

TEST(newer_othpatch_release_is_installed)
{
    MAIN_CASE test = MainCase_Prepare("self_update");
    MainCase_AddNetwork(&test);
    M_WriteOthpatchRelease(&test, "0.2.0", "othpatch 0.2.0", nullptr);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckOutput(
        &test,
        "\nChecking for othpatch updates...\n"
        "othpatch 0.2.0 is out (you have 0.1.0).\n"
        "Kept othpatch 0.1.0. Run othpatch --update to install "
        "it.\n" MAIN_CASE_ALL_DONE);
    M_CheckOthpatch(&test, "");
    test.answer = "y\n";
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckOutput(
        &test,
        "\nChecking for othpatch updates...\n"
        "othpatch 0.2.0 is out (you have 0.1.0).\n"
        "Install it now? [Y/n] othpatch 0.2.0: 0.0 MB\n"
        "Updated othpatch from 0.1.0 to 0.2.0. The next run uses the new "
        "one.\n" MAIN_CASE_ALL_DONE);
    M_CheckOthpatch(&test, "othpatch 0.2.0");
    MainCase_Close(&test);
}

TEST(declined_othpatch_release_is_kept)
{
    MAIN_CASE test = MainCase_Prepare("self_declined");
    MainCase_AddNetwork(&test);
    M_WriteOthpatchRelease(&test, "0.2.0", "othpatch 0.2.0", nullptr);
    test.answer = "n\n";
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckOutput(
        &test,
        "othpatch 0.2.0 is out (you have 0.1.0).\n"
        "Install it now? [Y/n] Kept othpatch 0.1.0. Run othpatch again to "
        "update.\n" MAIN_CASE_ALL_DONE);
    M_CheckOthpatch(&test, "");
    MainCase_Close(&test);
}

TEST(same_othpatch_release_is_up_to_date)
{
    MAIN_CASE test = MainCase_Prepare("self_same");
    MainCase_AddNetwork(&test);
    M_WriteOthpatchRelease(&test, "0.2.0", "othpatch 0.2.0", nullptr);
    test.version = "0.2.0";
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test,
        "\nChecking for othpatch updates...\n"
        "You already have the newest othpatch (0.2.0).\n" MAIN_CASE_ALL_DONE);
    M_CheckOthpatch(&test, "");
    MainCase_Close(&test);
}

TEST(othpatch_digest_mismatch_fails_the_update)
{
    MAIN_CASE test = MainCase_Prepare("self_digest");
    MainCase_AddNetwork(&test);
    M_WriteOthpatchRelease(
        &test, "0.2.0", "othpatch 0.2.0",
        "0000000000000000000000000000000000000000000000000000000000000000");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 1);
    MainCase_CheckOutput(
        &test, "Could not update othpatch to 0.2.0: othpatch-0.2.0-");
    MainCase_CheckOutput(&test, " instead of 0000");
    MainCase_CheckOutput(&test, MAIN_CASE_SOMETHING_FAILED);
    M_CheckOthpatch(&test, "");
    MainCase_Close(&test);
}

TEST(game_package_with_a_newer_othpatch_replaces_it_again)
{
    MAIN_CASE test = M_PrepareUpdate("self_after_game", "0.1.0", "0.2.0");
    M_WriteOthpatchRelease(&test, "0.3.0", "othpatch 0.3.0", nullptr);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--update", "en"), 0);
    MainCase_CheckOutput(
        &test,
        "\nChecking for othpatch updates...\n"
        "othpatch 0.3.0 is out (you have 0.1.0).\n"
        "othpatch 0.3.0: 0.0 MB\n"
        "Updated othpatch from 0.1.0 to 0.3.0. The next run uses the new "
        "one.\n" M_GAME_HEADING
        "oth06 0.2.0 is out (you have 0.1.0).\n"
        "oth06 0.2.0: %3$s MB\n"
        "Updated oth06 from 0.1.0 to 0.2.0.\n"
        "Updated othpatch from 0.3.0 to 0.5.0. The next run uses the new "
        "one.\n" MAIN_CASE_ALL_DONE);
    M_CheckOthpatchVersion(&test, "0.5.0");
    MainCase_Close(&test);
}

TEST(one_index_serves_the_games_and_othpatch)
{
    MAIN_CASE test = M_PrepareUpdate("shared_index", "0.1.0", "0.2.0");
    M_WriteOthpatchRelease(&test, "0.3.0", "othpatch 0.3.0", nullptr);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckOutput(
        &test,
        "\nChecking for othpatch updates...\n"
        "othpatch 0.3.0 is out (you have 0.1.0).\n"
        "Kept othpatch 0.1.0. Run othpatch --update to install "
        "it.\n" M_GAME_HEADING
        "oth06 0.2.0 is out (you have 0.1.0).\n"
        "Kept oth06 0.1.0. Run othpatch --update to install "
        "it.\n" MAIN_CASE_ALL_DONE);
    MainCase_Close(&test);
}
