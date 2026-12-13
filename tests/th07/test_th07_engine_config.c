#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "th07/engine_config.h"
#include "th07/strings.h"

static void M_Load(const char *const text)
{
    TestEngineFile_Load(EngineConfig_Load, text);
}

TEST(strings_replace_the_string_table_until_freed)
{
    M_Load("{strings: {STAGE_CLEAR_TITLE: 'Cleared'}}");
    CHECK_EQ_STR(g_Strings[STRING_STAGE_CLEAR_TITLE], "Cleared");
    CHECK_EQ_STR(g_Strings[STRING_ALL_CLEAR_TITLE], "All Clear!");
    EngineConfig_Free();
    CHECK_EQ_STR(g_Strings[STRING_STAGE_CLEAR_TITLE], "Stage Clear");
}

TEST(a_string_that_takes_other_arguments_keeps_the_original)
{
    M_Load("{strings: {CLEAR_STAGE: 'Clear %s'}}");
    CHECK_EQ_STR(g_Strings[STRING_CLEAR_STAGE], "Clear  = %8d");
    EngineConfig_Free();
}

TEST(text_objects_take_their_keys)
{
    M_Load(
        "{"
        "  font: 'Aroania',"
        "  spell_owners: {'3': 'Cirno'},"
        "  spell_comments: {'3': ['First', '']},"
        "  stage_names: {'8': 'Phantasm'},"
        "  music_titles: {'0': 'Title'},"
        "}");
    const ENGINE_CONFIG_TEXT *const text = &g_EngineConfig->text;
    CHECK_EQ_STR(text->font, "Aroania");
    CHECK_EQ_STR(text->spell_owners[3], "Cirno");
    CHECK_EQ_STR(text->spell_comments[3][0], "First");
    CHECK_EQ_STR(text->spell_comments[3][1], "");
    CHECK(text->spell_comments[2][0] == nullptr);
    CHECK_EQ_STR(text->stage_names[8], "Phantasm");
    CHECK_EQ_STR(text->music_titles[0], "Title");
    EngineConfig_Free();
    CHECK(g_EngineConfig->text.font == nullptr);
    CHECK(g_EngineConfig->text.spell_owners[3] == nullptr);
}

TEST(layout_values_take_their_keys)
{
    M_Load(
        "{"
        "  text_layout: {byte_grid_advance: false},"
        "  gui_layout: {nameplates_reversed: true, nameplate_align: 'left'},"
        "  bonus_layout: {center_title: true},"
        "  notes: {enabled: true},"
        "}");
    CHECK(!g_EngineConfig->text_layout.byte_grid_advance);
    CHECK(g_EngineConfig->text_layout.measure_at_sprite_scale);
    const ENGINE_CONFIG_GUI_LAYOUT *const gui = &g_EngineConfig->gui_layout;
    CHECK(gui->nameplates_reversed);
    CHECK_EQ_INT(gui->nameplate_align, ENGINE_CONFIG_ALIGN_LEFT);
    CHECK(!gui->center_notices);
    CHECK(g_EngineConfig->bonus_layout.center_title);
    CHECK(g_EngineConfig->notes.enabled);
    EngineConfig_Free();
}

TEST(a_spell_name_replaces_the_original_where_the_file_gives_one)
{
    M_Load("{spell_names: {'0': 'Frost Sign', '140': 'Last'}}");
    CHECK_EQ_STR(EngineConfig_GetSpellName(0, "orig"), "Frost Sign");
    CHECK_EQ_STR(EngineConfig_GetSpellName(140, "orig"), "Last");
    CHECK_EQ_STR(EngineConfig_GetSpellName(1, "orig"), "orig");
    CHECK_EQ_STR(EngineConfig_GetSpellName(-1, "orig"), "orig");
    CHECK_EQ_STR(EngineConfig_GetSpellName(141, "orig"), "orig");
    EngineConfig_Free();
    CHECK_EQ_STR(EngineConfig_GetSpellName(0, "orig"), "orig");
}
