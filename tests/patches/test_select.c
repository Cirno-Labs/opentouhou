#include "patches/select.h"
#include "tests/patches/patch_builder.h"
#include "tests/test.h"
#include "tests/test_dir.h"
#include "tests/zip_builder.h"

#include "core/base/memory.h"
#include "core/base/string.h"
#include "core/ini.h"

#include <stdio.h>
#include <string.h>

// Prepares the test folder name and returns its game folder th06, where
// the tests put their patches. Mem_Free releases it.
static char *M_Prepare(const char *const name)
{
    char *const root = TestDir_Prepare(name);
    char *const dir = TestDir_Join(root, "th06");
    Mem_Free(root);
    return dir;
}

// Selects the patches of the game folder dir, whose name is the game.
static PATCH_SELECTION *M_Select(
    const char *const dir, const PATCH_CHOICE *const choice)
{
    char *const root = Str_Dup(dir);
    char *const game = strrchr(root, '/');
    *game = '\0';
    PATCH_SELECTION *selection = nullptr;
    CHECK(Result_Log(
        Patch_Select(root, game + 1, choice, &selection), LOG_LEVEL_ERROR));
    Mem_Free(root);
    return selection;
}

// Checks the description of the selection of dir against expected, which
// leaves out the first line.
static void M_CheckDescription(
    const char *const dir, const PATCH_CHOICE *const choice,
    const char *const expected)
{
    PATCH_SELECTION *const selection = M_Select(dir, choice);
    char *const text = Patch_DescribeSelection(selection);
    char *const full = Str_Format("Patches in %s:\n%s", dir, expected);
    CHECK_EQ_STR(text, full);
    Mem_Free(full);
    Mem_Free(text);
    Patch_FreeSelection(selection);
}

// Writes root/<name>.zip with patch.ini, holding the given text, and the
// file <name>.txt.
static void M_AddArchive(
    const char *const root, const char *const name, const char *const patch_ini)
{
    char *const file = Str_Format("%s.txt", name);
    const ZIP_BUILDER_ENTRY entries[] = {
        { .name = "patch.ini", .data = patch_ini, .size = strlen(patch_ini) },
        { .name = file, .data = name, .size = strlen(name) },
    };
    const ZIP_BUILDER_ARCHIVE archive = ZipBuilder_Build(entries, 2);
    CHECK(Result_Log(File_MakeDir(root), LOG_LEVEL_ERROR));
    char *const path = Str_Format("%s/%s.zip", root, name);
    TestDir_Write(path, archive.data, archive.size);
    Mem_Free(path);
    Mem_Free(archive.data);
    Mem_Free(file);
}

static LOCALE M_Locale(const char *const language, const char *const country)
{
    LOCALE locale = {};
    snprintf(locale.language, sizeof(locale.language), "%s", language);
    snprintf(locale.country, sizeof(locale.country), "%s", country);
    return locale;
}

TEST(the_chosen_language_loads_with_its_dependencies_and_the_mods)
{
    char *const dir = M_Prepare("example");
    PatchBuilder_AddPatch(dir, "de", "language = de\nneeds = en\n");
    PatchBuilder_AddPatch(dir, "en", "language = en\nneeds = base_tsa\n");
    PatchBuilder_AddPatch(dir, "fr", "language = fr\nneeds = en\n");
    PatchBuilder_AddPatch(dir, "es", "language = es\n");
    PatchBuilder_AddPatch(dir, "base_tsa", "");
    PatchBuilder_AddPatch(dir, "OmegaPatchy", "needs = base_tsa\n");
    PatchBuilder_AddPatch(dir, "old_spell_names", "needs = fr\n");
    PatchBuilder_AddPatch(dir, "BossDisplayFixes", "");
    const PATCH_CHOICE choice = {
        .enabled = true,
        .disabled = " BossDisplayFixes , x/y",
        .language = "de",
    };
    M_CheckDescription(
        dir, &choice,
        "  language: de ([patches] language = de)\n"
        "  load  de                               language\n"
        "  load  en                               library, needed by "
        "de\n"
        "  load  base_tsa                         library, needed by "
        "en, OmegaPatchy\n"
        "  load  OmegaPatchy                      mod\n"
        "  skip  es                               language, not chosen\n"
        "  skip  fr                               library, not needed\n"
        "  skip  old_spell_names                  mod, needs "
        "fr, outside the chosen language\n"
        "  skip  BossDisplayFixes                 disabled in [patches] "
        "disabled\n"
        "Load order: base_tsa, en, de, "
        "OmegaPatchy\n");
    Mem_Free(dir);
}

TEST(mods_apply_after_the_language)
{
    char *const dir = M_Prepare("mods_after");
    PatchBuilder_AddPatch(dir, "en", "language = en\nneeds = lib\n");
    PatchBuilder_AddPatch(dir, "mod", "needs = lib own\n");
    PatchBuilder_AddPatch(dir, "lib", "");
    PatchBuilder_AddPatch(dir, "own", "");
    M_CheckDescription(
        dir, nullptr,
        "  language: en (the only installed language)\n"
        "  load  en                               language\n"
        "  load  lib                              library, needed by "
        "en, mod\n"
        "  load  mod                              mod\n"
        "  load  own                              library, needed by mod\n"
        "Load order: lib, en, own, mod\n");
    Mem_Free(dir);
}

TEST(a_mod_may_need_the_chosen_language)
{
    char *const dir = M_Prepare("mod_needs_language");
    PatchBuilder_AddPatch(dir, "de", "language = de\nneeds = en\n");
    PatchBuilder_AddPatch(dir, "en", "language = en\n");
    PatchBuilder_AddPatch(dir, "mod", "needs = en\n");
    const PATCH_CHOICE choice = { .enabled = true, .language = "de" };
    M_CheckDescription(
        dir, &choice,
        "  language: de ([patches] language = de)\n"
        "  load  de                               language\n"
        "  load  en                               library, needed by "
        "de, mod\n"
        "  load  mod                              mod\n"
        "Load order: en, de, mod\n");
    Mem_Free(dir);
}

TEST(a_needed_patch_not_for_the_game_adds_nothing)
{
    char *const dir = M_Prepare("needed_not_for_game");
    PatchBuilder_AddPatch(dir, "en", "language = en\nneeds = latin\n");
    PatchBuilder_AddPatch(dir, "latin", "games = th07\n");
    PatchBuilder_AddPatch(dir, "mod", "needs = latin\n");
    M_CheckDescription(
        dir, nullptr,
        "  language: en (the only installed language)\n"
        "  load  en                               language\n"
        "  load  mod                              mod\n"
        "  skip  latin                            library, does not support "
        "th06\n"
        "Load order: en, mod\n");
    Mem_Free(dir);
}

TEST(the_chosen_language_must_support_the_game)
{
    char *const dir = M_Prepare("language_not_for_game");
    PatchBuilder_AddPatch(dir, "en", "language = en\ngames = th07\n");
    const PATCH_CHOICE choice = { .enabled = true, .language = "en" };
    M_CheckDescription(
        dir, &choice,
        "  language: en ([patches] language = en)\n"
        "  skip  en                               language, does not support "
        "th06\n"
        "Load order: none\n");
    Mem_Free(dir);
}

TEST(several_languages_follow_the_locales)
{
    char *const dir = M_Prepare("locales");
    PatchBuilder_AddPatch(dir, "de", "language = de\n");
    PatchBuilder_AddPatch(dir, "es", "language = es\n");
    const LOCALE locales[] = { M_Locale("fr", "FR"), M_Locale("de", "AT") };
    const PATCH_CHOICE choice = {
        .enabled = true,
        .locales = locales,
        .locale_count = 2,
    };
    M_CheckDescription(
        dir, &choice,
        "  language: de (system language de-AT)\n"
        "  load  de                               language\n"
        "  skip  es                               language, not chosen\n"
        "Load order: de\n");
    Mem_Free(dir);
}

TEST(several_languages_without_a_matching_locale_choose_none)
{
    char *const dir = M_Prepare("no_locale");
    PatchBuilder_AddPatch(dir, "de", "language = de\n");
    PatchBuilder_AddPatch(dir, "es", "language = es\n");
    PatchBuilder_AddPatch(dir, "mod", "");
    const LOCALE locales[] = { M_Locale("fr", "") };
    const PATCH_CHOICE choice = {
        .enabled = true,
        .locales = locales,
        .locale_count = 1,
    };
    M_CheckDescription(
        dir, &choice,
        "  language: original (no installed language matches the system "
        "languages)\n"
        "  load  mod                              mod\n"
        "  skip  de                               language, not chosen\n"
        "  skip  es                               language, not chosen\n"
        "Load order: mod\n");
    Mem_Free(dir);
}

TEST(a_japanese_locale_chooses_the_original)
{
    char *const dir = M_Prepare("japanese_locale");
    PatchBuilder_AddPatch(dir, "de", "language = de\n");
    PatchBuilder_AddPatch(dir, "es", "language = es\n");
    const LOCALE locales[] = { M_Locale("ja", "JP"), M_Locale("de", "") };
    const PATCH_CHOICE choice = {
        .enabled = true,
        .locales = locales,
        .locale_count = 2,
    };
    M_CheckDescription(
        dir, &choice,
        "  language: original (system language ja-JP)\n"
        "  skip  de                               language, not chosen\n"
        "  skip  es                               language, not chosen\n"
        "Load order: none\n");
    Mem_Free(dir);
}

// Chooses among en, en-gb (which needs en) and de for the given locale.
static void M_CheckLocale(
    const char *const name, const LOCALE locale, const char *const expected)
{
    char *const dir = M_Prepare(name);
    PatchBuilder_AddPatch(dir, "de", "language = de\nneeds = en\n");
    PatchBuilder_AddPatch(dir, "en", "language = en\n");
    PatchBuilder_AddPatch(dir, "en-gb", "language = en-gb\nneeds = en\n");
    const PATCH_CHOICE choice = {
        .enabled = true,
        .locales = &locale,
        .locale_count = 1,
    };
    M_CheckDescription(dir, &choice, expected);
    Mem_Free(dir);
}

TEST(a_language_another_needs_follows_the_locale)
{
    char *const dir = M_Prepare("needed_language");
    PatchBuilder_AddPatch(dir, "de", "language = de\nneeds = en\n");
    PatchBuilder_AddPatch(dir, "en", "language = en\n");
    const LOCALE locales[] = { M_Locale("en", "US") };
    const PATCH_CHOICE choice = {
        .enabled = true,
        .locales = locales,
        .locale_count = 1,
    };
    M_CheckDescription(
        dir, &choice,
        "  language: en (system language en-US)\n"
        "  load  en                               language\n"
        "  skip  de                               language, not chosen\n"
        "Load order: en\n");
    Mem_Free(dir);
}

TEST(a_locale_chooses_its_most_specific_language)
{
    M_CheckLocale(
        "most_specific_gb", M_Locale("en", "GB"),
        "  language: en-gb (system language en-GB)\n"
        "  load  en-gb                            language\n"
        "  load  en                               library, needed by "
        "en-gb\n"
        "  skip  de                               language, not chosen\n"
        "Load order: en, en-gb\n");
    M_CheckLocale(
        "most_specific_us", M_Locale("en", "US"),
        "  language: en (system language en-US)\n"
        "  load  en                               language\n"
        "  skip  de                               language, not chosen\n"
        "  skip  en-gb                            language, not chosen\n"
        "Load order: en\n");
    M_CheckLocale(
        "most_specific_en", M_Locale("en", ""),
        "  language: en (system language en)\n"
        "  load  en                               language\n"
        "  skip  de                               language, not chosen\n"
        "  skip  en-gb                            language, not chosen\n"
        "Load order: en\n");
    M_CheckLocale(
        "most_specific_de", M_Locale("de", "DE"),
        "  language: de (system language de-DE)\n"
        "  load  de                               language\n"
        "  load  en                               library, needed by "
        "de\n"
        "  skip  en-gb                            language, not chosen\n"
        "Load order: en, de\n");
}

TEST(an_unmatched_locale_chooses_the_only_top_level_language)
{
    char *const dir = M_Prepare("top_level");
    PatchBuilder_AddPatch(dir, "de", "language = de\nneeds = en\n");
    PatchBuilder_AddPatch(dir, "en", "language = en\n");
    const LOCALE locales[] = { M_Locale("fr", "FR") };
    const PATCH_CHOICE choice = {
        .enabled = true,
        .locales = locales,
        .locale_count = 1,
    };
    M_CheckDescription(
        dir, &choice,
        "  language: de (the only top-level language)\n"
        "  load  de                               language\n"
        "  load  en                               library, needed by "
        "de\n"
        "Load order: en, de\n");
    Mem_Free(dir);
}

TEST(a_single_language_over_a_library_is_the_only_language)
{
    char *const dir = M_Prepare("single_dependent");
    PatchBuilder_AddPatch(dir, "de", "language = de\nneeds = latin\n");
    PatchBuilder_AddPatch(dir, "latin", "");
    const LOCALE locales[] = { M_Locale("fr", "FR") };
    const PATCH_CHOICE choice = {
        .enabled = true,
        .locales = locales,
        .locale_count = 1,
    };
    M_CheckDescription(
        dir, &choice,
        "  language: de (the only installed language)\n"
        "  load  de                               language\n"
        "  load  latin                            library, needed by de\n"
        "Load order: latin, de\n");
    Mem_Free(dir);
}

TEST(no_language_pack_loads_the_mods_alone)
{
    char *const dir = M_Prepare("no_language");
    PatchBuilder_AddPatch(dir, "mod", "needs = base_tsa\n");
    PatchBuilder_AddPatch(dir, "base_tsa", "");
    M_CheckDescription(
        dir, nullptr,
        "  language: original (no language installed)\n"
        "  load  mod                              mod\n"
        "  load  base_tsa                         library, needed by mod\n"
        "Load order: base_tsa, mod\n");
    Mem_Free(dir);
}

TEST(the_original_language_holds_back_mods_that_need_a_language)
{
    char *const dir = M_Prepare("original");
    PatchBuilder_AddPatch(dir, "en", "language = en\n");
    PatchBuilder_AddPatch(dir, "names", "needs = needs_en\n");
    PatchBuilder_AddPatch(dir, "needs_en", "needs = en\n");
    PatchBuilder_AddPatch(dir, "mod", "");
    const PATCH_CHOICE choice = { .enabled = true, .language = "ja" };
    M_CheckDescription(
        dir, &choice,
        "  language: original ([patches] language = ja)\n"
        "  load  mod                              mod\n"
        "  skip  en                               library, not needed\n"
        "  skip  needs_en                         library, not needed\n"
        "  skip  names                            mod, needs en, "
        "outside the chosen language\n"
        "Load order: mod\n");
    Mem_Free(dir);
}

TEST(a_missing_language_chooses_the_original)
{
    char *const dir = M_Prepare("missing_language");
    PatchBuilder_AddPatch(dir, "en", "language = en\n");
    const PATCH_CHOICE choice = { .enabled = true, .language = "XX_yy" };
    PATCH_SELECTION *const selection = M_Select(dir, &choice);
    CHECK(Patch_IsLanguageMissing(selection));
    Patch_FreeSelection(selection);
    M_CheckDescription(
        dir, &choice,
        "  language: original ([patches] language = XX_yy, but no "
        "installed patch has the language xx-yy)\n"
        "  skip  en                               language, not chosen\n"
        "Load order: none\n");
    Mem_Free(dir);
}

TEST(a_patch_with_a_language_is_a_language_pack)
{
    char *const dir = M_Prepare("any_name");
    PatchBuilder_AddPatch(dir, "deutsch", "language = de\n");
    const PATCH_CHOICE choice = { .enabled = true, .language = "de" };
    M_CheckDescription(
        dir, &choice,
        "  language: deutsch ([patches] language = de)\n"
        "  load  deutsch                          language\n"
        "Load order: deutsch\n");
    Mem_Free(dir);
}

TEST(a_disabled_language_chooses_the_original)
{
    char *const dir = M_Prepare("disabled_language");
    PatchBuilder_AddPatch(dir, "de", "language = de\n");
    const PATCH_CHOICE choice = {
        .enabled = true,
        .disabled = "de",
        .language = "de",
    };
    PATCH_SELECTION *const selection = M_Select(dir, &choice);
    CHECK(Patch_IsLanguageMissing(selection));
    Patch_FreeSelection(selection);
    M_CheckDescription(
        dir, &choice,
        "  language: original ([patches] language = de, but "
        "de is disabled)\n"
        "  skip  de                               disabled in [patches] "
        "disabled\n"
        "Load order: none\n");
    Mem_Free(dir);
}

TEST(only_disabled_languages_choose_the_original)
{
    char *const dir = M_Prepare("all_disabled");
    PatchBuilder_AddPatch(dir, "de", "language = de\n");
    const PATCH_CHOICE choice = {
        .enabled = true,
        .disabled = "de",
    };
    M_CheckDescription(
        dir, &choice,
        "  language: original (every language is disabled)\n"
        "  skip  de                               disabled in [patches] "
        "disabled\n"
        "Load order: none\n");
    Mem_Free(dir);
}

TEST(a_language_code_matches_its_full_tag_then_its_language)
{
    char *const dir = M_Prepare("tags");
    PatchBuilder_AddPatch(dir, "pt", "language = pt\n");
    PatchBuilder_AddPatch(dir, "PT-pt", "language = PT-pt\n");
    PatchBuilder_AddPatch(dir, "zh-hant", "language = zh-hant\n");
    const char *const codes[][2] = {
        { "PT_br", "pt" },
        { "pt_PT", "PT-pt" },
        { "zh-TW", "zh-hant" },
        { "zh_hk", "zh-hant" },
    };
    for (size_t i = 0; i < sizeof(codes) / sizeof(codes[0]); i++) {
        const PATCH_CHOICE choice = {
            .enabled = true,
            .language = codes[i][0],
        };
        PATCH_SELECTION *const selection = M_Select(dir, &choice);
        CHECK(!Patch_IsLanguageMissing(selection));
        CHECK_EQ_INT(Patch_GetLoadCount(selection), 1);
        CHECK_EQ_STR(Patch_GetLoad(selection, 0)->name, codes[i][1]);
        Patch_FreeSelection(selection);
    }
    Mem_Free(dir);
}

TEST(a_language_code_may_name_a_language_under_another)
{
    char *const dir = M_Prepare("code_library");
    PatchBuilder_AddPatch(dir, "de", "language = de\nneeds = en\n");
    PatchBuilder_AddPatch(dir, "en", "language = en\n");
    const PATCH_CHOICE choice = { .enabled = true, .language = "en" };
    M_CheckDescription(
        dir, &choice,
        "  language: en ([patches] language = en)\n"
        "  load  en                               language\n"
        "  skip  de                               language, not chosen\n"
        "Load order: en\n");
    Mem_Free(dir);
}

TEST(patches_off_load_nothing)
{
    char *const dir = M_Prepare("off");
    PatchBuilder_AddPatch(dir, "en", "language = en\nneeds = lib\n");
    PatchBuilder_AddPatch(dir, "lib", "");
    PatchBuilder_AddPatch(dir, "mod", "");
    PatchBuilder_AddPatch(dir, "off", "");
    const PATCH_CHOICE choice = { .disabled = "off" };
    M_CheckDescription(
        dir, &choice,
        "  language: original ([patches] enabled = false)\n"
        "  skip  en                               language, [patches] "
        "enabled = false\n"
        "  skip  lib                              library, [patches] enabled "
        "= false\n"
        "  skip  mod                              mod, [patches] enabled = "
        "false\n"
        "  skip  off                              disabled in [patches] "
        "disabled\n"
        "Load order: none\n");
    Mem_Free(dir);
}

TEST(broken_patches_hold_back_the_patches_that_need_them)
{
    char *const dir = M_Prepare("broken");
    PatchBuilder_AddPatch(dir, "broken", "needs = ../up\n");
    PatchBuilder_AddPatch(dir, "array", "fonts = ../x\n");
    PatchBuilder_AddPatch(dir, "needs_broken", "needs = broken\n");
    PatchBuilder_AddPatch(dir, "needs_gone", "needs = gone\n");
    PatchBuilder_AddPatch(dir, "one", "needs = two\n");
    PatchBuilder_AddPatch(dir, "two", "needs = one\n");
    PatchBuilder_AddPatch(dir, "after", "needs = one\n");
    PatchBuilder_AddPatch(dir, "self", "needs = self\n");
    PatchBuilder_AddPatch(dir, "th07", "games = th07\n");
    PatchBuilder_AddPatch(dir, "needs_off", "needs = off\n");
    PatchBuilder_AddPatch(dir, "off", "");
    PatchBuilder_AddPatch(dir, "unused", "needs = gone\n");
    PatchBuilder_AddPatch(dir, "off_user", "needs = unused\n");
    const PATCH_CHOICE choice = {
        .enabled = true,
        .disabled = "off,off_user",
    };
    M_CheckDescription(
        dir, &choice,
        "  language: original (no language installed)\n"
        "  skip  broken                           library, cannot read "
        "patch.ini\n"
        "  skip  one                              library, its dependencies "
        "form a loop\n"
        "  skip  two                              library, its dependencies "
        "form a loop\n"
        "  skip  unused                           library, not needed\n"
        "  skip  after                            mod, needs one, which "
        "cannot load\n"
        "  skip  array                            mod, cannot read patch.ini\n"
        "  skip  needs_broken                     mod, needs broken, which "
        "cannot load\n"
        "  skip  needs_gone                       mod, needs gone, which is "
        "not installed\n"
        "  skip  needs_off                        mod, needs off, which is "
        "disabled\n"
        "  skip  self                             mod, its dependencies form "
        "a loop\n"
        "  skip  th07                             mod, does not support th06\n"
        "  skip  off                              disabled in [patches] "
        "disabled\n"
        "  skip  off_user                         disabled in [patches] "
        "disabled\n"
        "Load order: none\n");
    Mem_Free(dir);
}

TEST(a_missing_folder_has_no_patches)
{
    char *const dir = M_Prepare("missing");
    char *const missing = TestDir_Join(dir, "nothing");
    M_CheckDescription(
        missing, nullptr,
        "  language: original (no language installed)\n"
        "Load order: none\n");
    Mem_Free(missing);
    Mem_Free(dir);
}

TEST(entries_hold_roles_and_dependencies)
{
    char *const dir = M_Prepare("entries");
    PatchBuilder_AddPatch(dir, "en", "language = en\nneeds = base gone\n");
    PatchBuilder_AddPatch(dir, "base", "");
    PatchBuilder_AddPatch(dir, "mod", "");
    PATCH_SELECTION *const selection = M_Select(dir, nullptr);
    CHECK_EQ_INT(Patch_GetEntryCount(selection), 3);
    const PATCH_ENTRY *const base = Patch_GetEntry(selection, 0);
    const PATCH_ENTRY *const language = Patch_GetEntry(selection, 1);
    const PATCH_ENTRY *const mod = Patch_GetEntry(selection, 2);
    CHECK_EQ_STR(mod->name, "mod");
    CHECK(mod->role == PATCH_ROLE_MOD && mod->load);
    CHECK(base->role == PATCH_ROLE_LIBRARY && !base->load);
    CHECK(language->role == PATCH_ROLE_LANGUAGE && !language->load);
    CHECK_EQ_STR(
        language->reason, "language, needs gone, which is not installed");
    CHECK_EQ_INT(language->dependency_count, 1);
    CHECK_EQ_INT(language->dependencies[0], 0);
    char *const expected = Str_Format("%s/base/", dir);
    CHECK_EQ_STR(base->path, expected);
    Mem_Free(expected);
    Patch_FreeSelection(selection);
    Mem_Free(dir);
}

TEST(archives_load_and_win_over_folders)
{
    char *const dir = M_Prepare("archives");
    M_AddArchive(dir, "en", "language = en\n");
    PatchBuilder_AddPatch(dir, "en", "language = en\nneeds = gone\n");
    M_AddArchive(dir, "mod", "needs = en\n");
    PatchBuilder_AddPatch(dir, "loose", "");
    PatchBuilder_Write(dir, "en.zip.part", "half");
    PATCH_SELECTION *const selection = M_Select(dir, nullptr);
    CHECK_EQ_INT(Patch_GetEntryCount(selection), 3);
    for (int32_t i = 0; i < Patch_GetEntryCount(selection); i++) {
        const PATCH_ENTRY *const entry = Patch_GetEntry(selection, i);
        CHECK(entry->load);
        CHECK_EQ_STR(entry->game, "th06");
        const char *const ending =
            strcmp(entry->name, "loose") == 0 ? "/loose/" : ".zip";
        CHECK(Str_EndsWith(entry->path, ending));
    }
    Patch_FreeSelection(selection);
    Mem_Free(dir);
}

static PATCH_CHOICE M_ReadChoice(const char *const text, INI **const ini)
{
    CHECK(Result_Log(
        Ini_Parse(text, strlen(text), &g_HeapAllocator, ini), LOG_LEVEL_ERROR));
    PATCH_CHOICE choice = {};
    Patch_ReadChoice(*ini, &choice);
    return choice;
}

TEST(the_choice_comes_from_the_patches_section)
{
    INI *ini;
    const PATCH_CHOICE choice = M_ReadChoice(
        "[patches]\nenabled = Off\ndisabled = a/b, c/d\nlanguage = de\n", &ini);
    CHECK(!choice.enabled);
    CHECK_EQ_STR(choice.disabled, "a/b, c/d");
    CHECK_EQ_STR(choice.language, "de");
    Ini_Free(ini);
}

TEST(the_choice_without_settings_is_enabled)
{
    INI *ini;
    const PATCH_CHOICE choice =
        M_ReadChoice("[video]\nfullscreen = true\n", &ini);
    CHECK(choice.enabled);
    CHECK(choice.disabled == nullptr);
    CHECK(choice.language == nullptr);
    Ini_Free(ini);
}

TEST(enabled_takes_the_boolean_words_and_defaults_to_true)
{
    const char *const values[] = { "1", "yes", "TRUE", "on", "maybe" };
    for (size_t i = 0; i < sizeof(values) / sizeof(values[0]); i++) {
        char *const text = Str_Format("[patches]\nenabled = %s\n", values[i]);
        INI *ini;
        CHECK(M_ReadChoice(text, &ini).enabled);
        Ini_Free(ini);
        Mem_Free(text);
    }
    const char *const offs[] = { "0", "no", "FALSE", "off" };
    for (size_t i = 0; i < sizeof(offs) / sizeof(offs[0]); i++) {
        char *const text = Str_Format("[patches]\nenabled = %s\n", offs[i]);
        INI *ini;
        CHECK(!M_ReadChoice(text, &ini).enabled);
        Ini_Free(ini);
        Mem_Free(text);
    }
}
