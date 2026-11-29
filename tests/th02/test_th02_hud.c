#include "tests/test.h"
#include "tests/th02/fakes/score.h"
#include "tests/th02/fakes/tram.h"
#include "tests/th02/th02_sound.h"
#include "th02/display/text.h"
#include "th02/hud.h"

#include <string.h>

TEST(hud_score_keeps_first_quotient_and_separate_continue_cell)
{
    memset(&fake_Tram, 0xa5, sizeof(fake_Tram));
    Hud_Score(6, 10000000);
    CHECK_EQ_INT(fake_Tram.codes[6 * 80 + 56], 0x2a57);
    for (size_t x = 58; x < 70; x += 2) {
        CHECK_EQ_INT(fake_Tram.codes[6 * 80 + x], 0x2057);
    }
    CHECK_EQ_INT(fake_Tram.codes[6 * 80 + 70], 0xa5a5);
    const SCORE score = { .value = 10000000, .highest_continues = 3 };
    Hud_Put(&score, 10, 0, 1);
    CHECK_EQ_INT(fake_Tram.codes[6 * 80 + 70], 0x2957);
    CHECK_EQ_INT(fake_Tram.codes[4 * 80 + 70], 0x2357);
    Hud_Score(4, -1);
    CHECK_EQ_INT(fake_Tram.codes[4 * 80 + 68], 0x1f57);
}

TEST(hud_tallies_preserve_signed_blanking_and_right_edge_spill)
{
    memset(&fake_Tram, 0xa5, sizeof(fake_Tram));
    Hud_Lives(-1);
    CHECK_EQ_INT(fake_Tram.codes[17 * 80 + 60], 0x4f57);
    CHECK_EQ_INT(fake_Tram.codes[17 * 80 + 70], 0x4f57);
    CHECK_EQ_INT(fake_Tram.codes[17 * 80 + 58], 0xa5a5);
    Hud_Bombs(10);
    CHECK_EQ_INT(fake_Tram.codes[15 * 80 + 62], 0x356);
    CHECK_EQ_INT(fake_Tram.codes[16 * 80], 0x356);
    CHECK_EQ_INT(fake_Tram.codes[16 * 80 + 1], 0x8356);
    CHECK_EQ_INT(fake_Tram.codes[16 * 80 + 2], 0xa5a5);
}

TEST(hud_power_keeps_zero_quirk_and_returns_shot_level)
{
    Text_InitRam();
    CHECK_EQ_INT(Hud_Power(0), 0);
    CHECK_EQ_INT(fake_Tram.codes[20 * 80 + 62], 0x3f56);
    CHECK_EQ_INT(fake_Tram.attributes[20 * 80 + 62], 0x41);
    CHECK_EQ_INT(Hud_Power(1), 0);
    CHECK_EQ_INT(fake_Tram.codes[20 * 80 + 62], 0x3056);
    CHECK_EQ_INT(Hud_Power(64), 8);
    CHECK_EQ_INT(fake_Tram.attributes[20 * 80 + 62], 0xc1);
    CHECK_EQ_INT(Hud_Power(83), 9);
    CHECK_EQ_INT(fake_Tram.codes[20 * 80 + 62], 0x4056);
    CHECK_EQ_INT(fake_Tram.codes[20 * 80 + 70], 0x4456);
    CHECK_EQ_INT(fake_Tram.attributes[20 * 80 + 62], 0xe1);
}

TEST(numbers_skip_leading_zeros_and_show_the_last_only_when_asked)
{
    Text_InitRam();
    Text_PutNumber(10, 2, 5, 304, TRAM_GREEN, true);
    for (unsigned i = 0; i < 2; i++) {
        CHECK_EQ_INT(fake_Tram.codes[2 * TRAM_COLUMNS + 10 + i * 2], 0);
    }
    const uint16_t three = ((GAIJI_DIGIT_0 + 3 - 128) << 8) | 0x57;
    CHECK_EQ_INT(fake_Tram.codes[2 * TRAM_COLUMNS + 14], three);
    CHECK_EQ_INT(fake_Tram.attributes[2 * TRAM_COLUMNS + 14], TRAM_GREEN);
    Text_InitRam();
    Text_PutNumber(10, 2, 3, 0, TRAM_WHITE, false);
    for (unsigned i = 0; i < 6; i++) {
        CHECK_EQ_INT(fake_Tram.codes[2 * TRAM_COLUMNS + 10 + i], 0);
    }
    Text_PutNumber(10, 2, 3, 0, TRAM_WHITE, true);
    const uint16_t zero = ((GAIJI_DIGIT_0 - 128) << 8) | 0x57;
    CHECK_EQ_INT(fake_Tram.codes[2 * TRAM_COLUMNS + 14], zero);
}

TEST(hud_full_draw_preserves_score_state_and_extend_sound_waits_for_update)
{
    memset(&fake_Tram, 0xa5, sizeof(fake_Tram));
    Score_Init();
    fake_Score.value = 99999;
    fake_Score.delta = 1;
    fake_Score.lives = 4;
    fake_Score.bombs = 2;
    fake_Score.highest_continues = 7;
    const SCORE before = fake_Score;
    CHECK_EQ_INT(Hud_Put(g_Score, 3, 4, 80), 9);
    CHECK(memcmp(&fake_Score, &before, sizeof(fake_Score)) == 0);
    CHECK_EQ_INT(fake_Tram.codes[22 * 80 + 57], 0x2e57);
    CHECK_EQ_INT(fake_Tram.attributes[22 * 80 + 57], 0x41);
    CHECK_EQ_INT(fake_Tram.codes[6 * 80 + 70], 0x2357);
    CHECK_EQ_INT(fake_Tram.codes[4 * 80 + 70], 0x2757);
    TEST_SOUND sound;
    TestSound_Init(&sound);
    Score_Update(false);
    CHECK_EQ_INT(fake_Tram.codes[17 * 80 + 70], 0x256);
    TestSound_Check(&sound, -1);
    Audio_UpdateEffects();
    TestSound_Check(&sound, 8);
    TestSound_Free(&sound);
    CHECK_EQ_INT(fake_Tram.codes[6 * 80 + 58], 0x2157);
    CHECK_EQ_INT(fake_Tram.codes[6 * 80 + 70], 0x2357);
    CHECK_EQ_INT(fake_Tram.codes[4 * 80 + 70], 0x2757);
}
