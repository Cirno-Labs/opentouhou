#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "tests/test_strings.h"
#include "th095/engine_config.h"

#include "core/text/translation.h"

static void M_Load(const char *const text)
{
    TestEngineFile_Load(EngineConfig_Load, text);
}

// Loads an empty engine config, then applies text as the only file of a
// translation, at path.
static void M_Apply(const char *const path, const char *const text)
{
    M_Load("{}");
    TRANSLATION *const translation = TestStrings_ReadFile(path, text);
    EngineConfig_ApplyTranslation(translation);
    Translation_Free(translation);
}

TEST(text_objects_take_their_keys)
{
    M_Load(
        "{"
        "  font: 'Aroania',"
        "  music_titles: {'0': 'Title'},"
        "  music_comments: {'1': ['First']},"
        "}");
    const ENGINE_CONFIG_TEXT *const text = &g_EngineConfig->text;
    CHECK_EQ_STR(text->font, "Aroania");
    CHECK_EQ_STR(text->music_titles[0], "Title");
    CHECK_EQ_STR(text->music_comments[1][0], "First");
    CHECK(text->music_comments[1][1] == nullptr);
    EngineConfig_Free();
    CHECK(g_EngineConfig->text.font == nullptr);
    CHECK(g_EngineConfig->text.music_titles[0] == nullptr);
}

TEST(spell_names_go_by_level_and_scene)
{
    M_Apply("spells.toml", "2 = \"Sign 1-3\"\n107 = \"Sign EX-8\"\n");
    CHECK_EQ_STR(EngineConfig_GetSpellName(2, 2, "original"), "Sign 1-3");
    CHECK_EQ_STR(EngineConfig_GetSpellName(107, 107, nullptr), "Sign EX-8");
    CHECK_EQ_STR(EngineConfig_GetSpellName(3, 3, "original"), "original");
    CHECK_EQ_STR(EngineConfig_GetSpellName(110, 110, "original"), "original");
    EngineConfig_Free();
    CHECK_EQ_STR(EngineConfig_GetSpellName(2, 2, "original"), "original");
}

TEST(music_titles_and_rows_count_tracks_from_1)
{
    M_Apply(
        "music.toml", "[1]\ntitle = \"No.1  Wind Tour\"\nrows.2 = \"Row\"\n");
    const ENGINE_CONFIG_TEXT *const text = &g_EngineConfig->text;
    CHECK_EQ_STR(text->music_titles[0], "No.1  Wind Tour");
    CHECK_EQ_STR(text->music_comments[0][1], "Row");
    CHECK(text->music_comments[0][0] == nullptr);
    EngineConfig_Free();
}

TEST(mission_lines_take_level_scene_and_line)
{
    M_Apply(
        "missions.toml",
        "[\"0.2\"]\n0 = \"First line\"\n2 = \"Third line\"\n"
        "[\"10.7\"]\n1 = \"Extra\"\n"
        "[\"98.3\"]\n0 = \"Below the norm\"\n");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(0, 2, 0, "o"), "First line");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(0, 2, 1, "o"), "o");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(0, 2, 2, "o"), "Third line");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(10, 7, 1, "o"), "Extra");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(98, 3, 0, "o"), "Below the norm");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(98, 4, 0, "o"), "o");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(11, 0, 0, "o"), "o");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(-1, 0, 0, "o"), "o");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(0, 2, 3, "o"), "o");
    EngineConfig_Free();
    CHECK_EQ_STR(EngineConfig_GetMissionLine(0, 2, 0, "o"), "o");
    CHECK_EQ_STR(EngineConfig_GetMissionLine(98, 3, 0, "o"), "o");
}

TEST(failed_labels_read_each_line_of_help)
{
    M_Apply(
        "help.toml",
        "[0]\n0 = \"In order to take a picture,\"\n"
        "1 = \"charge it to 100%%.\"\n"
        "[9]\n0 = \"Last\"\n");
    CHECK_EQ_STR(
        EngineConfig_GetFailedLabel(0, 0, "o"), "In order to take a picture,");
    CHECK_EQ_STR(EngineConfig_GetFailedLabel(0, 1, "o"), "charge it to 100%%.");
    CHECK_EQ_STR(EngineConfig_GetFailedLabel(9, 0, "o"), "Last");
    CHECK_EQ_STR(EngineConfig_GetFailedLabel(9, 1, "o"), "o");
    CHECK_EQ_STR(EngineConfig_GetFailedLabel(10, 0, "o"), "o");
    EngineConfig_Free();
    CHECK_EQ_STR(EngineConfig_GetFailedLabel(0, 0, "o"), "o");
}

TEST(latin_layout_sets_both_layout_flags)
{
    M_Apply("layout.toml", "latin = true\nfont = \"Touhou Biolinum\"\n");
    CHECK(g_EngineConfig->text_layout.align_by_width);
    CHECK(g_EngineConfig->pause_layout.labels_centered);
    CHECK_EQ_STR(g_EngineConfig->text.font, "Touhou Biolinum");
    EngineConfig_Free();
    CHECK(!g_EngineConfig->text_layout.align_by_width);
    CHECK(!g_EngineConfig->pause_layout.labels_centered);
}

TEST(layout_values_take_their_keys)
{
    CHECK(!g_EngineConfig->pause_layout.labels_centered);
    M_Load("{pause_layout: {labels_centered: true}}");
    CHECK(g_EngineConfig->pause_layout.labels_centered);
    EngineConfig_Free();
    CHECK(!g_EngineConfig->pause_layout.labels_centered);
}
