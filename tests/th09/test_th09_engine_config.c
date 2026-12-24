#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "th09/engine_config.h"

static void M_Load(const char *const text)
{
    TestEngineFile_Load(EngineConfig_Load, text);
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
