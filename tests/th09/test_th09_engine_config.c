#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "th09/engine_config.h"
#include "th09/strings.h"

static void M_Load(const char *const text)
{
    TestEngineFile_Load(EngineConfig_Load, text);
}

TEST(strings_replace_the_string_table_until_freed)
{
    M_Load("{strings: {PRESS_SHOT_BUTTON: 'Press Z'}}");
    CHECK_EQ_STR(g_Strings[STRING_PRESS_SHOT_BUTTON], "Press Z");
    CHECK_EQ_STR(g_Strings[STRING_MENU_REPLAY_NO_NAME], "--------");
    EngineConfig_Free();
    CHECK_EQ_STR(g_Strings[STRING_PRESS_SHOT_BUTTON], "Press Shot Button");
}

TEST(a_string_that_takes_other_arguments_keeps_the_original)
{
    M_Load("{strings: {MENU_REPLAY_MATCH: '%d vs %d'}}");
    CHECK_EQ_STR(g_Strings[STRING_MENU_REPLAY_MATCH], "%.8s vs %.8s");
    EngineConfig_Free();
}

TEST(text_objects_take_their_keys)
{
    M_Load(
        "{"
        "  font: 'Aroania',"
        "  stage_names: {'9': 'Last'},"
        "  music_titles: {'0': 'Title'},"
        "  music_comments: {'1': ['First']},"
        "}");
    const ENGINE_CONFIG_TEXT *const text = &g_EngineConfig->text;
    CHECK_EQ_STR(text->font, "Aroania");
    CHECK_EQ_STR(text->stage_names[9], "Last");
    CHECK_EQ_STR(text->music_titles[0], "Title");
    CHECK_EQ_STR(text->music_comments[1][0], "First");
    CHECK(text->music_comments[1][1] == nullptr);
    EngineConfig_Free();
    CHECK(g_EngineConfig->text.font == nullptr);
    CHECK(g_EngineConfig->text.stage_names[9] == nullptr);
}

TEST(layout_values_take_their_keys)
{
    M_Load("{text_layout: {measure_at_sprite_scale: false}}");
    CHECK(g_EngineConfig->text_layout.byte_grid_advance);
    CHECK(!g_EngineConfig->text_layout.measure_at_sprite_scale);
    EngineConfig_Free();
    CHECK(g_EngineConfig->text_layout.measure_at_sprite_scale);
}
