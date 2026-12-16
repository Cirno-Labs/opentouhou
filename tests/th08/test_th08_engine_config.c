#include "tests/test.h"
#include "tests/test_engine_file.h"
#include "th08/engine_config.h"
#include "th08/strings.h"

static void M_Load(const char *const text)
{
    TestEngineFile_Load(EngineConfig_Load, text);
}

TEST(strings_replace_the_string_table_until_freed)
{
    M_Load("{strings: {PRESS_SHOT_BUTTON: 'Press Z'}}");
    CHECK_EQ_STR(g_Strings[STRING_PRESS_SHOT_BUTTON], "Press Z");
    CHECK_EQ_STR(g_Strings[STRING_MENU_STAGE], "%s %9d0");
    EngineConfig_Free();
    CHECK_EQ_STR(g_Strings[STRING_PRESS_SHOT_BUTTON], "Press Shot Button");
}

TEST(spell_text_replaces_the_original_where_the_file_gives_it)
{
    M_Load(
        "{"
        "  spell_names: {'221': 'Last'},"
        "  spell_owners: {'5': 'Wriggle'},"
        "  spell_comments: {'5': ['First', null]},"
        "}");
    CHECK_EQ_STR(EngineConfig_GetSpellName(221, "orig"), "Last");
    CHECK_EQ_STR(EngineConfig_GetSpellName(222, "orig"), "orig");
    CHECK_EQ_STR(EngineConfig_GetSpellName(5, "orig"), "orig");
    CHECK_EQ_STR(EngineConfig_GetSpellOwner(5, "orig"), "Wriggle");
    CHECK_EQ_STR(EngineConfig_GetSpellOwner(-1, "orig"), "orig");
    CHECK_EQ_STR(EngineConfig_GetSpellComment(5, 0, "orig"), "First");
    CHECK_EQ_STR(EngineConfig_GetSpellComment(5, 1, "orig"), "orig");
    CHECK_EQ_STR(EngineConfig_GetSpellComment(5, 2, "orig"), "orig");
    CHECK_EQ_STR(EngineConfig_GetSpellComment(222, 0, "orig"), "orig");
    EngineConfig_Free();
    CHECK_EQ_STR(EngineConfig_GetSpellOwner(5, "orig"), "orig");
}

TEST(gui_layout_redraws_the_hud_only_when_asked)
{
    M_Load("{}");
    CHECK(!g_EngineConfig->gui_layout.redraw_hud);
    EngineConfig_Free();
    M_Load("{gui_layout: {redraw_hud: true}}");
    CHECK(g_EngineConfig->gui_layout.redraw_hud);
    EngineConfig_Free();
}
