#include "tests/test.h"
#include "th11/settings.h"

#include "core/base/memory.h"
#include "core/ini.h"

#include <string.h>

TEST(the_defaults_play_wave_music_at_full_volume)
{
    Settings_Reset();
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
    CHECK(!g_Settings->preload_music);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_32);
    CHECK(g_Settings->sound);
    CHECK(g_Settings->show_fps);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_Settings->se_volume, 80);
    CHECK_EQ_INT(g_Settings->hints, SETTINGS_HINTS_OFF);
}

TEST(every_setting_round_trips_through_the_ini)
{
    Settings_Reset();
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_OFF;
    settings.preload_music = true;
    settings.color = SETTINGS_COLOR_16;
    settings.sound = false;
    settings.show_fps = false;
    settings.bgm_volume = 35;
    settings.se_volume = 0;
    settings.hints = SETTINGS_HINTS_RECORD;
    Settings_Set(&settings);

    INI *ini;
    CHECK(Result_Ignore(Ini_Parse("", 0, &g_HeapAllocator, &ini)));
    Settings_Save(ini);
    CHECK_EQ_STR(Ini_Get(ini, "game", "music"), "off");
    CHECK_EQ_STR(Ini_Get(ini, "game", "preload_music"), "true");
    CHECK_EQ_STR(Ini_Get(ini, "game", "color"), "16");
    CHECK_EQ_STR(Ini_Get(ini, "game", "hints"), "record");

    Settings_Reset();
    Settings_Load(ini);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_OFF);
    CHECK(g_Settings->preload_music);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_16);
    CHECK(!g_Settings->sound);
    CHECK(!g_Settings->show_fps);
    CHECK_EQ_INT(g_Settings->bgm_volume, 35);
    CHECK_EQ_INT(g_Settings->se_volume, 0);
    CHECK_EQ_INT(g_Settings->hints, SETTINGS_HINTS_RECORD);
    Ini_Free(ini);
}

TEST(invalid_values_fall_back_to_the_defaults)
{
    Settings_Reset();
    SETTINGS settings = *g_Settings;
    settings.music = SETTINGS_MUSIC_OFF;
    settings.preload_music = true;
    settings.color = SETTINGS_COLOR_16;
    settings.hints = SETTINGS_HINTS_ON;
    Settings_Set(&settings);
    const char *const text =
        "[game]\nmusic = cd\npreload_music = maybe\ncolor = 24\n"
        "bgm_volume = 150\nhints = always\n";
    INI *ini;
    CHECK(Result_Ignore(Ini_Parse(text, strlen(text), &g_HeapAllocator, &ini)));
    Settings_Load(ini);
    CHECK_EQ_INT(g_Settings->music, SETTINGS_MUSIC_WAVE);
    CHECK(!g_Settings->preload_music);
    CHECK_EQ_INT(g_Settings->color, SETTINGS_COLOR_32);
    CHECK_EQ_INT(g_Settings->bgm_volume, 100);
    CHECK_EQ_INT(g_Settings->hints, SETTINGS_HINTS_OFF);
    Ini_Free(ini);
}
