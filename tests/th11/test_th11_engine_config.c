#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "tests/test_strings.h"
#include "th11/engine_config.h"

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

TEST(spell_names_go_by_the_card_number)
{
    M_Load("{spell_names: {'0': 'First Card', '174': 'Last Card'}}");
    CHECK_EQ_STR(EngineConfig_GetSpellName(0, 0, "original"), "First Card");
    CHECK_EQ_STR(EngineConfig_GetSpellName(174, 174, "original"), "Last Card");
    CHECK_EQ_STR(EngineConfig_GetSpellName(1, 1, "original"), "original");
    CHECK_EQ_STR(EngineConfig_GetSpellName(175, 175, "original"), "original");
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
        "{spell_names: {"
        "'10': 'Jealousy Sign \"Green-Eyed Monster\"', "
        "'12': 'Envy \"Green-Eyed Invisible Monster\"', "
        "'13': 'Lunatic'}}");
    const char *const jealousy = "Jealousy Sign \"Green-Eyed Monster\"";
    const char *const envy = "Envy \"Green-Eyed Invisible Monster\"";
    CHECK_EQ_STR(EngineConfig_GetSpellName(11, 10, nullptr), jealousy);
    CHECK_EQ_STR(EngineConfig_GetSpellName(13, 12, nullptr), "Lunatic");
    CHECK_EQ_STR(EngineConfig_GetSpellName(12, 12, nullptr), envy);
    CHECK_EQ_STR(EngineConfig_GetSpellName(15, 14, "original"), "original");
    EngineConfig_Free();
}

// The stage 5 boss script names 122 for all four difficulties, and
// lang_en names 122 for Easy and Normal and 124 for Hard and Lunatic.
TEST(an_unnamed_card_takes_the_name_of_the_nearest_card_below)
{
    M_Load(
        "{spell_names: {"
        "'122': 'Cursed Sprite \"Zombie Fairy\"', "
        "'124': 'Cursed Sprite \"Vengeful Spirit: Possessed Fairy\"'}}");
    const char *const zombie = "Cursed Sprite \"Zombie Fairy\"";
    const char *const vengeful =
        "Cursed Sprite \"Vengeful Spirit: Possessed Fairy\"";
    CHECK_EQ_STR(EngineConfig_GetSpellName(122, 122, nullptr), zombie);
    CHECK_EQ_STR(EngineConfig_GetSpellName(123, 122, nullptr), zombie);
    CHECK_EQ_STR(EngineConfig_GetSpellName(124, 122, nullptr), vengeful);
    CHECK_EQ_STR(EngineConfig_GetSpellName(125, 122, nullptr), vengeful);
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

TEST(text_layout_values_take_their_keys)
{
    M_Load("{}");
    CHECK(!g_EngineConfig->text_layout.latin_small_fonts);
    EngineConfig_Free();
    M_Load("{text_layout: {latin_small_fonts: true}}");
    CHECK(g_EngineConfig->text_layout.latin_small_fonts);
    EngineConfig_Free();
}

TEST(a_latin_layout_takes_the_latin_small_fonts)
{
    M_Apply("layout.toml", "latin = true\n");
    CHECK(g_EngineConfig->gui_layout.enemy_lines_left);
    CHECK(g_EngineConfig->text_layout.latin_small_fonts);
    EngineConfig_Free();
}
