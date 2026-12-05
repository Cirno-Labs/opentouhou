#include "tests/test.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/audio.h"
#include "th03/display/palette.h"
#include "th03/scenes/pause.h"

#include <string.h>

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
    Fake_Reset();
    Session_Init(&(const SETTINGS) {});
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Pause_Init();
    Palette_Init();
    Palette_SetTone(150);
}

// Pushes the pause over a battle of cpu players with keys held; returns
// whether it kept its input.
static bool M_Begin(const bool cpu, const uint16_t keys)
{
    if (cpu) {
        Session_BeginDemo();
    } else {
        CHECK(Result_Ignore(Session_BeginVersus(1)));
    }
    fake_Input = (INPUT_FRAME) { .single = keys };
    CHECK(Result_Ignore(g_ScenePause.begin(SCENE_BATTLE)));
    return Fake_CallCount("Input_Keep") > 0;
}

// Updates the pause with keys held; returns how it resumed the battle, or
// "" while it waits.
static const char *M_Poll(const uint16_t keys)
{
    fake_Input = (INPUT_FRAME) { .single = keys };
    Fake_Reset();
    g_ScenePause.update();
    if (Fake_CallCount("Scene_Notify") == 0) {
        return "";
    }
    return Fake_CallAt(Fake_CallTotal() - 2);
}

static const char *M_Edge(const uint16_t keys)
{
    Wait_VSync();
    return M_Poll(keys);
}

TEST(quit_waits_for_all_keys_to_release_and_wins_over_resume)
{
    M_Init();
    CHECK(M_Begin(false, GAME_KEY_CANCEL | GAME_KEY_Q));
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(m_Events[0], -1);
    CHECK_EQ_INT(m_Events[1], 21);
    CHECK_EQ_INT(m_Events[2], -2);
    CHECK_EQ_INT(g_Palette->tone, 150);
    CHECK_EQ_STR(M_Poll(0), "");
    CHECK_EQ_STR(M_Edge(GAME_KEY_SHOT), "");
    CHECK_EQ_STR(M_Edge(0), "");
    CHECK_EQ_STR(M_Edge(GAME_KEY_Q | GAME_KEY_CANCEL), "Gameplay_Resume(quit)");
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_INT(g_Palette->tone, 150);
}

TEST(resume_waits_an_edge_after_release_then_flushes_one_exit_beep)
{
    M_Init();
    M_Begin(false, 0);
    CHECK_EQ_STR(M_Edge(GAME_KEY_CANCEL), "");
    CHECK_EQ_STR(M_Edge(GAME_KEY_SHOT), "");
    CHECK_EQ_STR(M_Edge(0), "");
    CHECK_EQ_INT(m_Count, 3);
    CHECK_EQ_STR(M_Edge(GAME_KEY_Q), "Gameplay_Resume");
    CHECK_EQ_INT(m_Count, 6);
    CHECK_EQ_INT(m_Events[3], -1);
    CHECK_EQ_INT(m_Events[4], 21);
    CHECK_EQ_INT(m_Events[5], -2);
    CHECK_EQ_STR(M_Edge(GAME_KEY_CANCEL), "Gameplay_Resume");
    CHECK_EQ_INT(m_Count, 6);
    CHECK_EQ_INT(g_Palette->tone, 150);
}

TEST(cpu_quit_shows_all_eighteen_existing_fade_steps_without_beeping)
{
    M_Init();
    const GFX_COLOR before = g_Video->palette[15];
    CHECK(!M_Begin(true, 0));
    CHECK_EQ_INT(g_Palette->tone, 100);
    CHECK_EQ_INT(g_Video->palette[15].red, before.red);
    for (uint8_t edge = 0; edge < 18; edge++) {
        CHECK_EQ_STR(
            M_Edge(GAME_KEY_Q | GAME_KEY_CANCEL),
            edge < 17 ? "" : "Gameplay_Resume(quit)");
        const int16_t tone = edge < 17 ? 100 - edge * 6 : 0;
        CHECK_EQ_INT(g_Palette->tone, tone);
        CHECK_EQ_INT(g_Video->palette[15].red, (10 * tone / 100) * 17);
    }
    CHECK_EQ_INT(m_Count, 0);
}
