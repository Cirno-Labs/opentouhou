#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "th10/engine_config.h"

static void M_Load(const char *const text)
{
    TestEngineFile_Load(EngineConfig_Load, text);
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

TEST(spell_names_go_by_the_card_number)
{
    M_Load("{spell_names: {'0': 'First Card', '109': 'Last Card'}}");
    CHECK_EQ_STR(EngineConfig_GetSpellName(0, 0, "original"), "First Card");
    CHECK_EQ_STR(EngineConfig_GetSpellName(109, 109, "original"), "Last Card");
    CHECK_EQ_STR(EngineConfig_GetSpellName(1, 1, "original"), "original");
    CHECK_EQ_STR(EngineConfig_GetSpellName(110, 110, "original"), "original");
    CHECK(EngineConfig_GetSpellName(-1, -1, nullptr) == nullptr);
    EngineConfig_Free();
    CHECK_EQ_STR(EngineConfig_GetSpellName(0, 0, "original"), "original");
}

// As lang_en does, the config names 10 once for the Easy and Normal
// cards of a script that names 10, and 12 for its Hard and Lunatic
// cards; 13 here also has a name of its own.
TEST(an_unnamed_card_takes_the_name_of_its_scripts_card)
{
    M_Load(
        "{spell_names: {'10': 'Bad Fortune', '12': 'Biorhythm', "
        "'13': 'Lunatic'}}");
    CHECK_EQ_STR(EngineConfig_GetSpellName(11, 10, nullptr), "Bad Fortune");
    CHECK_EQ_STR(EngineConfig_GetSpellName(13, 12, nullptr), "Lunatic");
    CHECK_EQ_STR(EngineConfig_GetSpellName(12, 12, nullptr), "Biorhythm");
    CHECK_EQ_STR(EngineConfig_GetSpellName(15, 14, "original"), "original");
    EngineConfig_Free();
}

// A script that names 32 for all four difficulties, with the config
// naming 32 for Easy and Normal and 34 for Hard and Lunatic.
TEST(an_unnamed_card_takes_the_name_of_the_nearest_card_below)
{
    M_Load("{spell_names: {'32': 'Easy', '34': 'Hard'}}");
    CHECK_EQ_STR(EngineConfig_GetSpellName(33, 32, nullptr), "Easy");
    CHECK_EQ_STR(EngineConfig_GetSpellName(34, 32, nullptr), "Hard");
    CHECK_EQ_STR(EngineConfig_GetSpellName(35, 32, nullptr), "Hard");
    EngineConfig_Free();
}

TEST(layout_values_take_their_keys)
{
    CHECK(!g_EngineConfig->gui_layout.enemy_lines_left);
    M_Load("{gui_layout: {enemy_lines_left: true}}");
    CHECK(g_EngineConfig->gui_layout.enemy_lines_left);
    EngineConfig_Free();
    CHECK(!g_EngineConfig->gui_layout.enemy_lines_left);
}
