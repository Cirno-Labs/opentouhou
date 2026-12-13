#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "th06/engine_config.h"
#include "th06/strings.h"

static void M_Load(const char *const text)
{
    TestEngineFile_Load(EngineConfig_Load, text);
}

TEST(strings_replace_the_string_table_until_freed)
{
    M_Load(
        "{strings: {"
        "  MENU_DIFFICULTY_EASY: ' Easy  ',"
        "  STAGE_LABEL: 'Stage\\t%d\\\\',"
        "}}");
    CHECK_EQ_STR(g_Strings[STRING_MENU_DIFFICULTY_EASY], " Easy  ");
    CHECK_EQ_STR(g_Strings[STRING_STAGE_LABEL], "Stage\t%d\\");
    CHECK_EQ_STR(g_Strings[STRING_MENU_DIFFICULTY_HARD], "Hard   ");
    EngineConfig_Free();
    CHECK_EQ_STR(g_Strings[STRING_MENU_DIFFICULTY_EASY], "Easy   ");
    CHECK_EQ_STR(g_Strings[STRING_STAGE_LABEL], "STAGE %d");
}

TEST(a_string_that_takes_other_arguments_keeps_the_original)
{
    M_Load("{strings: {STAGE_LABEL: 'Stage %s'}}");
    CHECK_EQ_STR(g_Strings[STRING_STAGE_LABEL], "STAGE %d");
    EngineConfig_Free();
}

// thcrap's markup "<s$%s$>" leaves the plain text without the conversion.
TEST(a_string_whose_markup_dropped_a_conversion_keeps_the_original)
{
    M_Load("{strings: {SONG_NAME_FORMAT: ' hidden'}}");
    CHECK_EQ_STR(g_Strings[STRING_SONG_NAME_FORMAT], "♪%s");
    EngineConfig_Free();
}

TEST(text_objects_take_their_keys)
{
    M_Load(
        "{"
        "  font: 'Aroania',"
        "  spell_owners: {'3': 'Rumia'},"
        "  spell_comments: {'3': ['First', '']},"
        "  stage_names: {'7': 'Extra'},"
        "  music_titles: {'0': 'Title'},"
        "  music_comments: {'31': [null, null, null, null, null, null, null,"
        "    'End']},"
        "}");
    const ENGINE_CONFIG_TEXT *const text = &g_EngineConfig->text;
    CHECK_EQ_STR(text->font, "Aroania");
    CHECK_EQ_STR(text->spell_owners[3], "Rumia");
    CHECK_EQ_STR(text->spell_comments[3][0], "First");
    CHECK_EQ_STR(text->spell_comments[3][1], "");
    CHECK(text->spell_comments[2][0] == nullptr);
    CHECK_EQ_STR(text->stage_names[7], "Extra");
    CHECK_EQ_STR(text->music_titles[0], "Title");
    CHECK_EQ_STR(text->music_comments[31][7], "End");
    CHECK(text->music_comments[31][6] == nullptr);
    EngineConfig_Free();
    CHECK(g_EngineConfig->text.font == nullptr);
    CHECK(g_EngineConfig->text.spell_owners[3] == nullptr);
}

TEST(layout_values_take_their_keys)
{
    M_Load(
        "{gui_layout: {"
        "  nameplates_reversed: true,"
        "  banner_name_width_extra: 9,"
        "  spell_name_align: 'left',"
        "}}");
    const ENGINE_CONFIG_GUI_LAYOUT *const gui = &g_EngineConfig->gui_layout;
    CHECK(gui->nameplates_reversed);
    CHECK(!gui->banner_crop);
    CHECK_EQ_INT(gui->banner_name_width_extra, 9);
    CHECK_EQ_INT(gui->spell_name_align, ENGINE_CONFIG_ALIGN_LEFT);
    CHECK_EQ_INT(g_EngineConfig->scores_layout.capture_x, 368);
    EngineConfig_Free();
}

TEST(a_spell_name_replaces_the_original_where_the_file_gives_one)
{
    M_Load("{spell_names: {'0': 'Night Sign', '63': 'Last'}}");
    CHECK_EQ_STR(EngineConfig_GetSpellName(0, "orig"), "Night Sign");
    CHECK_EQ_STR(EngineConfig_GetSpellName(63, "orig"), "Last");
    CHECK_EQ_STR(EngineConfig_GetSpellName(1, "orig"), "orig");
    CHECK_EQ_STR(EngineConfig_GetSpellName(-1, "orig"), "orig");
    CHECK_EQ_STR(EngineConfig_GetSpellName(64, "orig"), "orig");
    EngineConfig_Free();
    CHECK_EQ_STR(EngineConfig_GetSpellName(0, "orig"), "orig");
}
