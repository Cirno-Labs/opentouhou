#include "tests/test.h"
#include "th06/settings.h"

#include "core/base/memory.h"
#include "core/ini.h"

#include <string.h>

TEST(the_color_depth_defaults_to_32_bits_and_round_trips_through_the_ini)
{
    SETTINGS settings = {};
    Config_SetDefaults(&g_SettingsSchema, &settings);
    CHECK_EQ_INT(settings.color, SETTINGS_COLOR_32);
    CHECK_EQ_INT(g_Settings.color, SETTINGS_COLOR_32);
    settings.color = SETTINGS_COLOR_16;
    INI *ini;
    CHECK(Result_Ignore(Ini_Parse("", 0, &g_HeapAllocator, &ini)));
    Config_Save(&g_SettingsSchema, ini, &settings);
    CHECK_EQ_STR(Ini_Get(ini, "game", "color"), "16");
    SETTINGS loaded = {};
    Config_Load(&g_SettingsSchema, ini, &loaded);
    CHECK_EQ_INT(loaded.color, SETTINGS_COLOR_16);
    Ini_Free(ini);

    const char *const text = "[game]\ncolor = 24\n";
    CHECK(Result_Ignore(Ini_Parse(text, strlen(text), &g_HeapAllocator, &ini)));
    Config_Load(&g_SettingsSchema, ini, &loaded);
    CHECK_EQ_INT(loaded.color, SETTINGS_COLOR_32);
    Ini_Free(ini);
}
