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
    CHECK_EQ_STR(EngineConfig_GetSpellName(0, "original"), "First Card");
    CHECK_EQ_STR(EngineConfig_GetSpellName(109, "original"), "Last Card");
    CHECK_EQ_STR(EngineConfig_GetSpellName(1, "original"), "original");
    CHECK_EQ_STR(EngineConfig_GetSpellName(110, "original"), "original");
    CHECK(EngineConfig_GetSpellName(-1, nullptr) == nullptr);
    EngineConfig_Free();
    CHECK_EQ_STR(EngineConfig_GetSpellName(0, "original"), "original");
}

TEST(layout_values_take_their_keys)
{
    CHECK(!g_EngineConfig->gui_layout.enemy_lines_left);
    M_Load("{gui_layout: {enemy_lines_left: true}}");
    CHECK(g_EngineConfig->gui_layout.enemy_lines_left);
    EngineConfig_Free();
    CHECK(!g_EngineConfig->gui_layout.enemy_lines_left);
}
