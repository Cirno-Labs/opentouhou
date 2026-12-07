#include "tests/th02/fakes/score.h"

#include "th02/audio.h"
#include "th02/hud.h"

#include "core/base/assert.h"

#include <string.h>

SCORE fake_Score;
const SCORE *const g_Score = &fake_Score;

static const int32_t m_Thresholds[] = {
    100000, 200000, 300000, 500000, 800000, 99999999,
};

static int32_t M_Threshold(const uint16_t index)
{
    ASSERT(index < 8);
    if (index < ARRAY_SIZE(m_Thresholds)) {
        return m_Thresholds[index];
    }
    // The next two reads span the live extend index, reset value and the
    // first HUD divisor. Their word alignment differs from these C fields.
    const uint32_t reset = (uint32_t)fake_Score.reset_unknown;
    const uint32_t threshold = index == 6 //
        ? (reset << 16) | fake_Score.extends
        : (1000000u << 16) | (reset >> 16);
    return (int32_t)threshold;
}

static void M_Render(const bool bombs)
{
    ASSERT(fake_Score.extends < 8);
    Hud_DrawScore(6, fake_Score.value);
    if (fake_Score.value > fake_Score.highest) {
        fake_Score.highest = fake_Score.value;
        Hud_DrawScore(4, fake_Score.highest);
    }
    if (M_Threshold(fake_Score.extends) <= fake_Score.value) {
        if (fake_Score.lives < 5) {
            fake_Score.lives++;
            Hud_DrawLives(fake_Score.lives);
            Audio_PlayEffect(AUDIO_EFFECT_EXTEND);
        } else if (bombs) {
            if (fake_Score.bombs < 5) {
                fake_Score.bombs++;
                Hud_DrawBombs(fake_Score.bombs);
            }
            Audio_PlayEffect(AUDIO_EFFECT_EXTEND);
        }
        fake_Score.extends++;
    }
}

void Score_Put(void)
{
    Hud_DrawScore(6, fake_Score.value);
    Hud_DrawScore(4, fake_Score.highest);
    Hud_DrawLives(fake_Score.lives);
    Hud_DrawBombs(fake_Score.bombs);
}

void Score_Init(void)
{
    memset(&fake_Score, 0, sizeof(fake_Score));
}

void Score_InitHighest(const int32_t stored_score)
{
    const int32_t highest = stored_score / 10;
    fake_Score.highest =
        highest >= fake_Score.value ? highest : fake_Score.value;
    fake_Score.highest_continues = (uint8_t)(stored_score % 10);
}

void Score_InitExtends(void)
{
    ASSERT(fake_Score.value < M_Threshold(7));
    fake_Score.extends = 0;
    while (M_Threshold(fake_Score.extends) <= fake_Score.value) {
        fake_Score.extends++;
    }
    fake_Score.delta = 0;
}

void Score_Commit(void)
{
    fake_Score.value =
        (int32_t)((uint32_t)fake_Score.value + (uint32_t)fake_Score.delta);
    fake_Score.delta = 0;
    fake_Score.transferred = 0;
}

void Score_Reset(void)
{
    fake_Score.value = 0;
    fake_Score.delta = 0;
    fake_Score.transferred = 0;
    fake_Score.reset_unknown = 40000;
}

void Score_Update(const bool reduce_effects)
{
    if (fake_Score.delta == 0) {
        fake_Score.transferred = 0;
        return;
    }
    if (reduce_effects) {
        fake_Score.transferred = 3111;
    } else {
        int32_t transfer = fake_Score.delta < 32 ? 32 : fake_Score.delta;
        transfer /= 32;
        if (fake_Score.transferred < transfer) {
            fake_Score.transferred = transfer > 1111 ? 1111 : transfer;
        }
    }
    int32_t remaining =
        (int32_t)((uint32_t)fake_Score.delta - fake_Score.transferred);
    if (remaining < 0) {
        fake_Score.transferred = (uint16_t)fake_Score.delta;
        remaining = 0;
    }
    fake_Score.delta = remaining;
    fake_Score.value =
        (int32_t)((uint32_t)fake_Score.value + fake_Score.transferred);
    M_Render(true);
}

void Score_GrantBonus(void)
{
    fake_Score.value =
        (int32_t)((uint32_t)fake_Score.value + (uint32_t)fake_Score.delta);
    M_Render(false);
}

void Score_BeginSession(
    const int32_t value, const int8_t lives, const int8_t bombs)
{
    fake_Score.value = value;
    fake_Score.delta = 0;
    fake_Score.lives = lives;
    fake_Score.bombs = bombs;
}

void Score_Continue(const int8_t lives, const int8_t bombs)
{
    fake_Score.lives = lives;
    fake_Score.bombs = bombs;
}

void Score_GrantBomb(void)
{
    fake_Score.bombs++;
}

void Score_GrantLife(void)
{
    fake_Score.lives++;
}

void Score_LoseLife(const int8_t start_bombs)
{
    fake_Score.lives = (int8_t)(uint8_t)(fake_Score.lives - 1);
    fake_Score.bombs = start_bombs;
    if (fake_Score.lives == 0) {
        fake_Score.bombs = (int8_t)(uint8_t)(fake_Score.bombs + 2);
    }
}

void Score_UseBomb(void)
{
    fake_Score.bombs = (int8_t)(uint8_t)(fake_Score.bombs - 1);
}

void Score_AddPoints(const uint32_t points)
{
    fake_Score.delta = (int32_t)((uint32_t)fake_Score.delta + points);
}

void Score_AddBonus(const uint32_t points)
{
    fake_Score.value = (int32_t)((uint32_t)fake_Score.value + points);
}

void Score_Set(const int32_t value)
{
    fake_Score.value = value;
}

void Score_ClearDelta(void)
{
    fake_Score.delta = 0;
}

void Score_AddDamage(const int16_t damage)
{
    const uint16_t low = (uint16_t)((uint16_t)fake_Score.delta + damage);
    fake_Score.delta =
        (int32_t)(((uint32_t)fake_Score.delta & 0xffff0000u) | low);
}
