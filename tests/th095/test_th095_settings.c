#include "tests/test.h"
#include "th095/settings.h"

#include "core/base/memory.h"
#include "core/ini.h"

#include <string.h>

TEST(the_defaults_play_wave_music_at_full_volume)
{
    Settings_Reset();
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_32);
    CHECK(g_Settings->sound);
    CHECK(g_Settings->show_fps);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_Settings->se_volume, 80);
}

TEST(every_setting_round_trips_through_the_ini)
{
    Settings_Reset();
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_OFF;
    settings.color = SETTINGS_COLOR_16;
    settings.sound = false;
    settings.show_fps = false;
    settings.bgm_volume = 35;
    settings.se_volume = 0;
    Settings_Set(&settings);

    INI *ini = nullptr;
    CHECK(Result_Ignore(Ini_Parse("", 0, &g_HeapAllocator, &ini)));
    Settings_Save(ini);
    CHECK_EQ_STR(Ini_Get(ini, "game", "music"), "off");
    CHECK_EQ_STR(Ini_Get(ini, "game", "color"), "16");

    Settings_Reset();
    Settings_Load(ini);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_OFF);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    CHECK(!g_Settings->sound);
    CHECK(!g_Settings->show_fps);
    CHECK_EQ_INT(g_Settings->bgm_volume, 35);
    CHECK_EQ_INT(g_Settings->se_volume, 0);
    Ini_Free(ini);
}

TEST(invalid_values_fall_back_to_the_defaults)
{
    Settings_Reset();
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_OFF;
    settings.color = SETTINGS_COLOR_16;
    Settings_Set(&settings);
    const char *const text =
        "[game]\nmusic = cd\ncolor = 24\nbgm_volume = 150\nse_volume = -1\n";
    INI *ini = nullptr;
    CHECK(Result_Ignore(Ini_Parse(text, strlen(text), &g_HeapAllocator, &ini)));
    Settings_Load(ini);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_32);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_Settings->se_volume, 80);
    Ini_Free(ini);
}
