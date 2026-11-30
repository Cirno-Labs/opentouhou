#include "tests/test.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/input.h"
#include "th03/screens/pause.h"

static int16_t m_Events[16];
static size_t m_Count;

void Audio_ResetEffects(void)
{
    m_Events[m_Count++] = -1;
}

void Audio_PlayEffect(const int16_t sound)
{
    m_Events[m_Count++] = sound;
}

void Audio_UpdateEffects(void)
{
    m_Events[m_Count++] = -2;
}

static void M_Init(void)
{
    m_Count = 0;
    Pause_Init();
    Palette_Init();
    Palette_SetTone(150);
}

TEST(quit_waits_for_all_keys_to_release_and_wins_over_resume)
{
    M_Init();
    Pause_Begin(false);
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(m_Events[0], -1);
    CHECK_EQ_INT(m_Events[1], 21);
    CHECK_EQ_INT(m_Events[2], -2);
    CHECK_EQ_INT(g_Palette->tone, 150);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_CANCEL | GAME_KEY_Q), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_SHOT), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(0), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_Q | GAME_KEY_CANCEL), PAUSE_QUIT);
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(g_Palette->tone, 150);
}

TEST(resume_waits_an_edge_after_release_then_flushes_one_exit_beep)
{
    M_Init();
    Pause_Begin(false);
    CHECK_EQ_INT(Pause_Update(0), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_CANCEL), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_SHOT), PAUSE_WAIT);
    CHECK_EQ_INT(Pause_Update(0), PAUSE_WAIT);
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_Q), PAUSE_RESUME);
    CHECK_EQ_INT(m_Count, 6);
    CHECK_EQ_INT(m_Events[3], -1);
    CHECK_EQ_INT(m_Events[4], 21);
    CHECK_EQ_INT(m_Events[5], -2);
    CHECK_EQ_INT(Pause_Update(GAME_KEY_CANCEL), PAUSE_RESUME);
    CHECK_EQ_INT(m_Count, 6);
    CHECK_EQ_INT(g_Palette->tone, 150);
}

TEST(cpu_quit_shows_all_eighteen_existing_fade_steps_without_beeping)
{
    M_Init();
    const GFX_COLOR before = g_Video->palette[15];
    Pause_Begin(true);
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video->palette[15].red, before.red);
    for (uint8_t edge = 0; edge < 18; edge++) {
        CHECK_EQ_INT(
            Pause_Update(GAME_KEY_Q | GAME_KEY_CANCEL),
            edge < 17 ? PAUSE_WAIT : PAUSE_QUIT);
        const int16_t tone = edge < 17 ? 100 - edge * 6 : 0;
        CHECK_EQ_INT(g_Palette->tone, tone);
        CHECK_EQ_INT(g_Video->palette[15].red, (10 * tone / 100) * 17);
    }
    CHECK_EQ_INT(m_Count, 0);
}
