#include "tests/test.h"
#include "th06/settings.h"

#include "core/base/memory.h"
#include "core/ini.h"

#include <string.h>

TEST(the_color_depth_defaults_to_32_bits_and_round_trips_through_the_ini)
{
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_32);
    Settings_Reset();
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_32);
    SETTINGS settings = *g_Settings;
    settings.color = SETTINGS_COLOR_16;
    Settings_Set(&settings);
    INI *ini;
    CHECK(Result_Ignore(Ini_Parse("", 0, &g_HeapAllocator, &ini)));
    Settings_Save(ini);
    CHECK_EQ_STR(Ini_Get(ini, "game", "color"), "16");
    Settings_Reset();
    Settings_Load(ini);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    Ini_Free(ini);

    const char *const text = "[game]\ncolor = 24\n";
    CHECK(Result_Ignore(Ini_Parse(text, strlen(text), &g_HeapAllocator, &ini)));
    Settings_Load(ini);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_32);
    Ini_Free(ini);
}
