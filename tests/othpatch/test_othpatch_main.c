#include "othpatch/main.h"
#include "tests/othpatch/main_case.h"
#include "tests/test.h"
#include "tests/thcrap/patch_server.h"

#include "core/base/memory.h"

#include <SDL3/SDL.h>
#include <stdio.h>

// Gives the test a config.ini of its own: without portable.txt, every test
// shares the one in XDG_DATA_HOME.
static void M_MakePortable(const MAIN_CASE *const test)
{
    PatchBuilder_Write(test->program, "portable.txt", "");
}

static char *M_ReadConfig(const MAIN_CASE *const test)
{
    return Server_Read(test->program, "userdata/config.ini");
}

static void M_CheckConfig(const MAIN_CASE *const test, const char *const text)
{
    char *const config = M_ReadConfig(test);
    CHECK(config != nullptr);
    CHECK_EQ_STR(config, text);
    Mem_Free(config);
}

static MAIN_CASE M_PreparePortable(const char *const name)
{
    MAIN_CASE test = MainCase_Prepare(name);
    M_MakePortable(&test);
    MainCase_AddNetwork(&test);
    return test;
}

TEST(language_code_sets_up_the_pack_and_its_dependencies)
{
    MAIN_CASE test = M_PreparePortable("install");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "de"), 0);
    MainCase_CheckAll(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Language: German\n"
        "German (thpatch/lang_de): 1 file\n"
        "Base patch (nmlgc/base): 2 files\n"
        "Saved language = de to %1$s\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    CHECK(Server_Exists(test.patches, "thpatch/lang_de/th06/lang_de.jdiff"));
    CHECK(Server_Exists(test.patches, "nmlgc/base/patch.js"));
    M_CheckConfig(&test, "[patches]\nlanguage = de\n");
    MainCase_Close(&test);
}

TEST(later_run_with_nothing_new_is_up_to_date)
{
    MAIN_CASE test = M_PreparePortable("later");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    CHECK_EQ_INT(MainCase_Run(&test, 0), 0);
    MainCase_CheckAll(
        &test,
        "Updating the language...\n"
        "Patches folder: %2$s\n"
        "Language: English\n"
        "Everything was already up to date.\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    M_CheckConfig(&test, "[patches]\nlanguage = en\n");
    MainCase_Close(&test);
}

TEST(later_run_downloads_what_changed)
{
    MAIN_CASE test = M_PreparePortable("later_changed");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    const char *const files[] = { "base.js", "th06/base.js", "new.js" };
    MainCase_AddFiles(test.server, "nmlgc", "base", files, 3);
    CHECK_EQ_INT(MainCase_Run(&test, 0), 0);
    MainCase_CheckAll(
        &test,
        "Updating the language...\n"
        "Patches folder: %2$s\n"
        "Language: English\n"
        "Base patch (nmlgc/base): 1 file\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    MainCase_Close(&test);
}

TEST(terminal_redraws_the_bars_in_place)
{
    MAIN_CASE test = M_PreparePortable("terminal");
    test.terminal = MAIN_OUTPUT_TERMINAL;
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckAll(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Language: English\n"
        "\rEnglish (thpatch/lang_en) [....................] 0/1 file"
        "\rEnglish (thpatch/lang_en) [####################] 1/1 file\n"
        "\rBase patch (nmlgc/base)   [....................] 0/2 files"
        "\rBase patch (nmlgc/base)   [##########..........] 1/2 files"
        "\rBase patch (nmlgc/base)   [####################] 2/2 files\n"
        "Saved language = en to %1$s\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    MainCase_Close(&test);
}

TEST(ansi_terminal_shows_the_files_under_their_patch)
{
    MAIN_CASE test = M_PreparePortable("ansi");
    test.terminal = MAIN_OUTPUT_ANSI;
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckAll(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Language: English\n"
        "\x1b[2KEnglish (thpatch/lang_en) [....................] 0/1 file\n"
        "\x1b[1A\x1b[2KEnglish (thpatch/lang_en) [....................] 0/1 "
        "file\n"
        "\x1b[2K  th06/lang_en.jdiff      [####################] 18/18 B\n"
        "\x1b[2A\x1b[2KEnglish (thpatch/lang_en) [####################] 1/1 "
        "file\n"
        "\x1b[2K\n\x1b[1A"
        "\x1b[2KBase patch (nmlgc/base)   [....................] 0/2 files\n"
        "\x1b[1A\x1b[2KBase patch (nmlgc/base)   [....................] 0/2 "
        "files\n"
        "\x1b[2K  base.js                 [####################] 7/7 B\n"
        "\x1b[2A\x1b[2KBase patch (nmlgc/base)   [##########..........] 1/2 "
        "files\n"
        "\x1b[2K\n\x1b[1A"
        "\x1b[1A\x1b[2KBase patch (nmlgc/base)   [##########..........] 1/2 "
        "files\n"
        "\x1b[2K  th06/base.js            [####################] 12/12 B\n"
        "\x1b[2A\x1b[2KBase patch (nmlgc/base)   [####################] 2/2 "
        "files\n"
        "\x1b[2K\n\x1b[1A"
        "Saved language = en to %1$s\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    MainCase_Close(&test);
}

TEST(game_beside_othpatch_is_downloaded)
{
    MAIN_CASE test = MainCase_PrepareBeside("beside", "oth06.AppImage");
    MainCase_AddNetwork(&test);
    const char *const files[] = { "th06/lang_en.jdiff", "th07/lang_en.jdiff" };
    MainCase_AddFiles(test.server, "thpatch", "lang_en", files, 2);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckOutput(&test, "English (thpatch/lang_en): 1 file\n");
    CHECK(Server_Exists(test.patches, "thpatch/lang_en/th06/lang_en.jdiff"));
    CHECK(!Server_Exists(test.patches, "thpatch/lang_en/th07"));
    MainCase_Close(&test);
}

TEST(game_bundle_beside_othpatch_is_downloaded)
{
    MAIN_CASE test = MainCase_PrepareBeside(
        "beside_bundle", "oth06.app/Contents/MacOS/oth06");
    MainCase_AddNetwork(&test);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    CHECK(Server_Exists(test.patches, "thpatch/lang_en/th06/lang_en.jdiff"));
    MainCase_Close(&test);
}

TEST(game_in_the_patches_folder_is_downloaded)
{
    MAIN_CASE test = MainCase_PrepareBeside("downloaded", nullptr);
    MainCase_AddNetwork(&test);
    PatchBuilder_Write(test.patches, "mine/local/patch.js", "{}");
    PatchBuilder_Write(test.patches, "mine/local/th06/old.txt", "");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    CHECK(Server_Exists(test.patches, "thpatch/lang_en/th06/lang_en.jdiff"));
    MainCase_Close(&test);
}

TEST(failure_without_a_game_fails_the_section)
{
    MAIN_CASE test = MainCase_PrepareBeside("no_game", "the_game");
    MainCase_AddNetwork(&test);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 1);
    MainCase_CheckAll(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "There is no opentouhou game beside "
        "othpatch.\n" MAIN_CASE_OTHPATCH_SECTION MAIN_CASE_SOMETHING_FAILED);
    CHECK(!Server_Exists(test.patches, "thpatch"));
    MainCase_Close(&test);
}

// SDL reads the locale from the environment on Linux only. macOS and
// Windows ask the system, so these tests cannot choose the locale there.
#ifdef __linux__
static void M_SetLocale(const char *const lang)
{
    SDL_Environment *const environment = SDL_GetEnvironment();
    SDL_UnsetEnvironmentVariable(environment, "LC_ALL");
    SDL_UnsetEnvironmentVariable(environment, "LC_MESSAGES");
    SDL_UnsetEnvironmentVariable(environment, "LANGUAGE");
    SDL_SetEnvironmentVariable(environment, "LANG", lang, true);
}

TEST(first_run_sets_the_language_of_the_system)
{
    MAIN_CASE test = M_PreparePortable("first_run");
    M_SetLocale("en_US.UTF-8");
    CHECK_EQ_INT(MainCase_Run(&test, 0), 0);
    MainCase_CheckAll(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "System language: English\n"
        "English (thpatch/lang_en): 1 file\n"
        "Base patch (nmlgc/base): 2 files\n"
        "Saved language = en to "
        "%1$s\n" MAIN_CASE_OTHPATCH_SECTION MAIN_CASE_ALL_DONE
        "\n"
        "To use another language, run othpatch with its code, such as "
        "othpatch de.\n"
        "othpatch ja switches back to the original Japanese.\n"
        "othpatch --list shows every language.\n");
    M_CheckConfig(&test, "[patches]\nlanguage = en\n");
    M_SetLocale("de_AT.UTF-8");
    CHECK_EQ_INT(MainCase_Run(&test, 0), 0);
    MainCase_CheckOutput(
        &test,
        "Updating the language...\nPatches folder: %2$s\nLanguage: English\n");
    MainCase_Close(&test);
}

TEST(first_run_matches_the_primary_language_of_the_locale)
{
    MAIN_CASE test = M_PreparePortable("locale");
    M_SetLocale("de_AT.UTF-8");
    CHECK_EQ_INT(MainCase_Run(&test, 0), 0);
    MainCase_CheckOutput(&test, "System language: German\n");
    M_CheckConfig(&test, "[patches]\nlanguage = de\n");
    MainCase_Close(&test);
}

TEST(first_run_without_a_pack_for_the_locale_sets_english)
{
    MAIN_CASE test = M_PreparePortable("locale_fallback");
    M_SetLocale("fr_FR.UTF-8");
    CHECK_EQ_INT(MainCase_Run(&test, 0), 0);
    MainCase_CheckOutput(
        &test,
        "Setting up the language...\nPatches folder: %2$s\nLanguage: "
        "English\n");
    M_CheckConfig(&test, "[patches]\nlanguage = en\n");
    MainCase_CheckOutput(&test, "othpatch --list shows every language.\n");
    MainCase_Close(&test);
}

TEST(first_run_on_a_japanese_system_sets_the_original)
{
    MAIN_CASE test = M_PreparePortable("locale_original");
    M_SetLocale("ja_JP.UTF-8");
    CHECK_EQ_INT(MainCase_Run(&test, 0), 0);
    MainCase_CheckOutput(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "System language: original Japanese\n");
    M_CheckConfig(&test, "[patches]\nlanguage = ja\n");
    CHECK(!Server_Exists(test.patches, "thpatch"));
    MainCase_Close(&test);
}
#endif

TEST(language_switch_keeps_the_other_pack)
{
    MAIN_CASE test = M_PreparePortable("switch");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "de"), 0);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    CHECK(Server_Exists(test.patches, "thpatch/lang_de/patch.js"));
    CHECK(Server_Exists(test.patches, "thpatch/lang_en/patch.js"));
    M_CheckConfig(&test, "[patches]\nlanguage = en\n");
    MainCase_CheckAll(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Language: English\n"
        "English (thpatch/lang_en): 1 file\n"
        "Saved language = en to %1$s\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    MainCase_Close(&test);
}

TEST(no_name_keeps_the_language_of_config_ini)
{
    MAIN_CASE test = M_PreparePortable("keep_language");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "de"), 0);
    CHECK_EQ_INT(MainCase_Run(&test, 0), 0);
    MainCase_CheckOutput(
        &test,
        "Updating the language...\nPatches folder: %2$s\nLanguage: German\n");
    M_CheckConfig(&test, "[patches]\nlanguage = de\n");
    MainCase_Close(&test);
}

TEST(language_change_keeps_a_pack_that_a_patch_needs)
{
    MAIN_CASE test = M_PreparePortable("removal_bug");
    Server_AddPatch(
        test.server, "thpatch", "tool", "\"dependencies\": [\"lang_en\"]");
    Server_AddFile(test.server, "thpatch", "tool", "files.js", "{}");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "thpatch/tool"), 0);
    CHECK(Server_Exists(test.patches, "thpatch/lang_en/patch.js"));
    CHECK_EQ_INT(MainCase_Run(&test, 1, "de"), 0);
    CHECK(Server_Exists(test.patches, "thpatch/lang_en/patch.js"));
    CHECK(Server_Exists(test.patches, "thpatch/tool/patch.js"));
    MainCase_Close(&test);
}

TEST(language_edit_keeps_the_other_lines_of_config_ini)
{
    MAIN_CASE test = M_PreparePortable("config_edit");
    PatchBuilder_Write(
        test.program, "userdata/config.ini",
        "; my settings\n"
        "[video]\n"
        "fullscreen = true # big\n"
        "\n"
        "[patches]\n"
        "disabled = a/b\n"
        "language = de\n"
        "; after\n"
        "[screenshot]\n"
        "format = jpg\n");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "EN"), 0);
    M_CheckConfig(
        &test,
        "; my settings\n"
        "[video]\n"
        "fullscreen = true # big\n"
        "\n"
        "[patches]\n"
        "disabled = a/b\n"
        "language = en\n"
        "; after\n"
        "[screenshot]\n"
        "format = jpg\n");
    MainCase_Close(&test);
}

TEST(language_edit_adds_the_section_or_the_file)
{
    MAIN_CASE test = M_PreparePortable("config_add");
    PatchBuilder_Write(
        test.program, "userdata/config.ini", "[video]\nfullscreen = true\n");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    M_CheckConfig(
        &test, "[video]\nfullscreen = true\n\n[patches]\nlanguage = en\n");
    MainCase_Close(&test);

    MAIN_CASE fresh = M_PreparePortable("config_new");
    CHECK_EQ_INT(MainCase_Run(&fresh, 1, "de"), 0);
    M_CheckConfig(&fresh, "[patches]\nlanguage = de\n");
    MainCase_Close(&fresh);
}

TEST(original_language_downloads_nothing)
{
    MAIN_CASE test = M_PreparePortable("original");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "ja"), 0);
    MainCase_CheckAll(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Language: original Japanese\n"
        "Saved language = ja to %1$s\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    M_CheckConfig(&test, "[patches]\nlanguage = ja\n");
    CHECK(!Server_Exists(test.patches, "thpatch"));
    MainCase_Close(&test);
}

TEST(original_language_keeps_the_packs)
{
    MAIN_CASE test = M_PreparePortable("original_switch");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "de"), 0);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "ja"), 0);
    MainCase_CheckAll(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Language: original Japanese\n"
        "Saved language = ja to %1$s\n"
        "The other language packs stay installed, so switching back "
        "downloads nothing.\n" MAIN_CASE_OTHPATCH_SECTION MAIN_CASE_ALL_DONE);
    CHECK(Server_Exists(test.patches, "thpatch/lang_de/patch.js"));
    CHECK_EQ_INT(MainCase_Run(&test, 0), 0);
    MainCase_CheckAll(
        &test,
        "Updating the language...\n"
        "Patches folder: %2$s\n"
        "Language: original Japanese\n"
        "Everything was already up to date.\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    MainCase_Close(&test);
}

TEST(unknown_language_lists_the_codes)
{
    MAIN_CASE test = M_PreparePortable("unknown_language");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "baboon"), 1);
    MainCase_CheckAll(
        &test,
        "Installing baboon...\n"
        "Patches folder: %2$s\n"
        "Could not install baboon: no repository in the network has a patch "
        "baboon.\n"
        "Languages for oth06: de, en, ja "
        "(original)\n" MAIN_CASE_OTHPATCH_SECTION MAIN_CASE_SOMETHING_FAILED);
    CHECK(M_ReadConfig(&test) == nullptr);
    MainCase_Close(&test);
}

TEST(unknown_language_of_config_ini_lists_the_codes)
{
    MAIN_CASE test = M_PreparePortable("unknown_config");
    PatchBuilder_Write(
        test.program, "userdata/config.ini", "[patches]\nlanguage = xx\n");
    CHECK_EQ_INT(MainCase_Run(&test, 0), 1);
    MainCase_CheckOutput(
        &test,
        "Updating the language...\n"
        "Patches folder: %2$s\n"
        "There is no language \"xx\".\n"
        "Languages for oth06: de, en, ja (original)\n");
    MainCase_Close(&test);
}

TEST(language_without_files_for_the_game_fails)
{
    MAIN_CASE test = M_PreparePortable("no_game_files");
    const char *const files[] = { "th07/msg1.dat.jdiff" };
    MainCase_AddFiles(test.server, "thpatch", "lang_de", files, 1);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "de"), 1);
    MainCase_CheckOutput(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Language: German\n"
        "German (thpatch/lang_de) has no files for oth06.\n");
    CHECK(M_ReadConfig(&test) == nullptr);
    CHECK(!Server_Exists(test.patches, "thpatch"));
    MainCase_Close(&test);
}

TEST(bare_name_of_two_repositories_is_ambiguous)
{
    MAIN_CASE test = MainCase_Prepare("ambiguous");
    const char *const neighbors[] = { "nmlgc" };
    Server_AddRepo(
        test.server, "thpatch", neighbors, 1,
        "\"lang_en\": \"English\", \"tool\": \"\"");
    Server_AddRepo(test.server, "nmlgc", nullptr, 0, "\"tool\": \"\"");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "tool"), 1);
    MainCase_CheckOutput(
        &test,
        "Installing tool...\n"
        "Patches folder: %2$s\n"
        "2 repositories have a patch tool: thpatch/tool, nmlgc/tool. Name "
        "one as <repo>/<patch>.\n");
    MainCase_Close(&test);
}

TEST(bare_name_of_one_repository_installs_it)
{
    MAIN_CASE test = M_PreparePortable("bare_name");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "base"), 0);
    MainCase_CheckAll(
        &test,
        "Installing nmlgc/base...\n"
        "Patches folder: %2$s\n"
        "Base patch (nmlgc/base): 2 files\n"
        "Installed nmlgc/base.\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    CHECK(Server_Exists(test.patches, "nmlgc/base/patch.js"));
    MainCase_Close(&test);
}

// Adds thpatch/tool, a mod that needs nmlgc/base and thpatch/own, and
// installs English and the mod.
static void M_InstallTool(MAIN_CASE *const test)
{
    MainCase_AddNetwork(test);
    const char *const neighbors[] = { "nmlgc" };
    Server_AddRepo(
        test->server, "thpatch", neighbors, 1,
        "\"lang_en\": \"English\", \"lang_de\": \"German\", \"tool\": "
        "\"\", \"own\": \"\"");
    MainCase_AddTitledPatch(
        test->server, "thpatch", "tool", "Tool",
        "\"dependencies\": [\"nmlgc/base\", \"own\"]");
    const char *const files[] = { "tool.js" };
    MainCase_AddFiles(test->server, "thpatch", "tool", files, 1);
    MainCase_AddTitledPatch(test->server, "thpatch", "own", "Own", "");
    Server_AddFile(test->server, "thpatch", "own", "files.js", "{}");
    CHECK_EQ_INT(MainCase_Run(test, 1, "en"), 0);
    CHECK_EQ_INT(MainCase_Run(test, 1, "thpatch/tool"), 0);
}

TEST(mod_installs_with_what_it_needs)
{
    MAIN_CASE test = MainCase_Prepare("mod");
    M_MakePortable(&test);
    M_InstallTool(&test);
    MainCase_CheckAll(
        &test,
        "Installing thpatch/tool...\n"
        "Patches folder: %2$s\n"
        "Tool (thpatch/tool): 1 file\n"
        "Installed thpatch/tool.\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    M_CheckConfig(&test, "[patches]\nlanguage = en\n");
    MainCase_Close(&test);
}

TEST(remove_keeps_the_dependencies_that_others_need)
{
    MAIN_CASE test = MainCase_Prepare("remove");
    M_MakePortable(&test);
    M_InstallTool(&test);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--remove", "tool"), 0);
    MainCase_CheckAll(
        &test,
        "Removing thpatch/tool...\n"
        "Patches folder: %2$s\n"
        "Removed thpatch/tool and 1 patch that only it needed.\n");
    CHECK(!Server_Exists(test.patches, "thpatch/tool"));
    CHECK(!Server_Exists(test.patches, "thpatch/own"));
    CHECK(Server_Exists(test.patches, "nmlgc/base/patch.js"));
    CHECK(Server_Exists(test.patches, "thpatch/lang_en/patch.js"));
    MainCase_Close(&test);
}

TEST(remove_of_a_patch_that_nothing_needs_names_it_alone)
{
    MAIN_CASE test = M_PreparePortable("remove_alone");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "de"), 0);
    CHECK_EQ_INT(MainCase_Run(&test, 3, "--verbose", "--remove", "lang_de"), 0);
    MainCase_CheckAll(
        &test,
        "Removing thpatch/lang_de...\n"
        "Patches folder: %2$s\n"
        "thpatch/lang_de: removed\n"
        "Removed thpatch/lang_de.\n");
    MainCase_Close(&test);
}

TEST(remove_fails_for_a_patch_that_another_needs)
{
    MAIN_CASE test = MainCase_Prepare("remove_needed");
    M_MakePortable(&test);
    M_InstallTool(&test);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--remove", "nmlgc/base"), 1);
    MainCase_CheckAll(
        &test,
        "Removing nmlgc/base...\n"
        "Patches folder: %2$s\n"
        "thpatch/lang_en needs nmlgc/base. Remove thpatch/lang_en first.\n");
    CHECK(Server_Exists(test.patches, "nmlgc/base/patch.js"));
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--remove", "nothing"), 1);
    MainCase_CheckAll(
        &test,
        "Removing nothing...\n"
        "Patches folder: %2$s\n"
        "There is no installed patch \"nothing\".\n"
        "othpatch --list shows the installed mods.\n");
    MainCase_Close(&test);
}

TEST(remove_of_a_bare_name_of_two_patches_is_ambiguous)
{
    MAIN_CASE test = MainCase_Prepare("remove_ambiguous");
    PatchBuilder_Write(test.patches, "a/tool/patch.js", "{}");
    PatchBuilder_Write(test.patches, "b/tool/patch.js", "{}");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--remove", "tool"), 1);
    MainCase_CheckAll(
        &test,
        "Removing tool...\n"
        "Patches folder: %2$s\n"
        "2 installed patches are tool: a/tool, b/tool. Name one as "
        "<repo>/<patch>.\n");
    MainCase_Close(&test);
}

TEST(run_updates_installed_patches)
{
    MAIN_CASE test = M_PreparePortable("installed");
    MainCase_AddTitledPatch(test.server, "thpatch", "tool", "Tool", "");
    const char *const files[] = { "tool.js" };
    MainCase_AddFiles(test.server, "thpatch", "tool", files, 1);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "tool"), 0);
    MainCase_CheckOutput(&test, "Installing thpatch/tool...\n");
    Server_AddFile(
        test.server, "thpatch", "tool", "files.js", "{\"tool.js\": null}");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--verbose", "en"), 0);
    MainCase_CheckAll(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "config.ini of oth06: %1$s\n"
        "Language: English\n"
        "English (thpatch/lang_en): 1 file\n"
        "thpatch/lang_en: 1 downloaded, 0 up to date, 0 removed\n"
        "Base patch (nmlgc/base): 2 files\n"
        "nmlgc/base: 2 downloaded, 0 up to date, 0 removed\n"
        "thpatch/tool: 0 downloaded, 0 up to date, 1 removed\n"
        "Saved language = en to %1$s\n" MAIN_CASE_OTHPATCH_SECTION
            MAIN_CASE_ALL_DONE);
    PatchBuilder_Write(
        test.patches, "thpatch/tool/patch.js", "{\"update\": false}");
    PatchBuilder_Write(test.patches, "thpatch/tool/tool.js", "changed");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "--verbose"), 0);
    MainCase_CheckOutput(
        &test,
        "Language: English\n"
        "thpatch/lang_en: up to date\n"
        "nmlgc/base: up to date\n"
        "Everything was already up to date.\n");
    MainCase_CheckNoOutput(&test, "thpatch/tool");
    char *const kept = Server_Read(test.patches, "thpatch/tool/tool.js");
    CHECK_EQ_STR(kept, "changed");
    Mem_Free(kept);
    MainCase_Close(&test);
}

TEST(run_keeps_installed_patches_that_the_network_lacks)
{
    MAIN_CASE test = M_PreparePortable("unknown_installed");
    PatchBuilder_Write(test.patches, "mine/local/patch.js", "{}");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    MainCase_CheckNoOutput(&test, "mine/local");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--verbose", "en"), 0);
    MainCase_CheckOutput(
        &test, "mine/local: left as it is, cannot update it: ");
    CHECK(Server_Exists(test.patches, "mine/local/patch.js"));
    MainCase_Close(&test);
}

TEST(list_prints_the_languages_and_the_mods)
{
    MAIN_CASE test = M_PreparePortable("list");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "--list"), 0);
    CHECK_EQ_STR(
        test.output,
        "Languages for oth06:\n"
        "  de       German\n"
        "  en       English\n"
        "  ja       original Japanese\n"
        "Installed mods: none\n");
    M_InstallTool(&test);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "de"), 0);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "--list"), 0);
    CHECK_EQ_STR(
        test.output,
        "Languages for oth06:\n"
        "  de       German (in use)\n"
        "  en       English (installed)\n"
        "  ja       original Japanese\n"
        "Installed mods:\n"
        "  Tool (thpatch/tool)\n");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "ja"), 0);
    CHECK_EQ_INT(MainCase_Run(&test, 1, "--list"), 0);
    MainCase_CheckOutput(&test, "  ja       original Japanese (in use)\n");
    MainCase_Close(&test);
}

TEST(failure_of_the_first_repository_fails_the_section)
{
    MAIN_CASE test = MainCase_Prepare("no_repo");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 1);
    MainCase_CheckOutput(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Could not download the patch list: ");
    MainCase_CheckOutput(
        &test,
        ".\nYour files are unchanged. Run othpatch again "
        "later.\n" MAIN_CASE_OTHPATCH_SECTION MAIN_CASE_SOMETHING_FAILED);
    MainCase_Close(&test);
}

TEST(failure_of_a_missing_patch_names_it)
{
    MAIN_CASE test = M_PreparePortable("missing_patch");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "thpatch/gone"), 1);
    MainCase_CheckAll(
        &test,
        "Installing thpatch/gone...\n"
        "Patches folder: %2$s\n"
        "Could not install thpatch/gone: repository thpatch has no patch "
        "gone.\n" MAIN_CASE_OTHPATCH_SECTION MAIN_CASE_SOMETHING_FAILED);
    MainCase_Close(&test);
}

TEST(failure_of_a_missing_dependency_names_it)
{
    MAIN_CASE test = M_PreparePortable("missing_dependency");
    MainCase_AddTitledPatch(
        test.server, "thpatch", "lang_en", "English",
        "\"dependencies\": [\"nmlgc/gone\"]");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 1);
    MainCase_CheckOutput(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Language: English\n"
        "Could not install thpatch/lang_en: dependency nmlgc/gone of "
        "thpatch/lang_en: repository nmlgc has no patch gone.\n");
    MainCase_Close(&test);
}

TEST(failure_of_a_download_keeps_the_files)
{
    MAIN_CASE test = M_PreparePortable("download_failure");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "en"), 0);
    Server_AddFile(
        test.server, "thpatch", "lang_de", "th06/lang_de.jdiff", "x");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "de"), 1);
    MainCase_CheckOutput(
        &test,
        "Setting up the language...\n"
        "Patches folder: %2$s\n"
        "Language: German\n"
        "German (thpatch/lang_de): 0/1 file\n"
        "Could not download thpatch/lang_de: 1 files did not arrive: ");
    MainCase_CheckOutput(
        &test,
        ".\nYour files are unchanged. Run othpatch again "
        "later.\n" MAIN_CASE_OTHPATCH_SECTION MAIN_CASE_SOMETHING_FAILED);
    MainCase_CheckNoOutput(&test, "Saved language");
    M_CheckConfig(&test, "[patches]\nlanguage = en\n");
    CHECK(!Server_Exists(test.patches, "thpatch/lang_de/patch.js"));
    MainCase_Close(&test);
}

TEST(bad_arguments_fail_with_one_message)
{
    MAIN_CASE test = MainCase_Prepare("arguments");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "--bogus"), 1);
    CHECK_EQ_STR(
        test.output, "othpatch: unknown option --bogus (see --help)\n");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "en", "de"), 1);
    CHECK_EQ_STR(
        test.output, "othpatch: unexpected argument de (see --help)\n");
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--game", "th06"), 1);
    CHECK_EQ_STR(test.output, "othpatch: unknown option --game (see --help)\n");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "--installed"), 1);
    CHECK_EQ_INT(MainCase_Run(&test, 2, "--list", "en"), 1);
    CHECK_EQ_STR(
        test.output, "othpatch: <patch> cannot go with --list (see --help)\n");
    char *argv[] = { "othpatch", "--dir" };
    FILE *const out = tmpfile();
    CHECK_EQ_INT(
        Main_Run(
            2, argv, test.version, test.program, nullptr, out,
            MAIN_OUTPUT_FILE),
        1);
    fclose(out);
    MainCase_Close(&test);
}

TEST(help_and_version_print_and_succeed)
{
    MAIN_CASE test = MainCase_Prepare("help");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "--help"), 0);
    MainCase_CheckOutput(&test, "Usage: othpatch");
    MainCase_CheckOutput(&test, "  --verbose ");
    MainCase_CheckOutput(&test, "  --dir <folder> ");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "--version"), 0);
    CHECK_EQ_STR(test.output, "othpatch 0.1.0\n");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "-v"), 0);
    CHECK_EQ_STR(test.output, "othpatch 0.1.0\n");
    CHECK_EQ_INT(MainCase_Run(&test, 1, "-h"), 0);
    MainCase_CheckOutput(&test, "Usage: othpatch");
    MainCase_Close(&test);
}

// Returns the path of the game beside othpatch, relative to the program
