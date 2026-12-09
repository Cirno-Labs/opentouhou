#include "tests/test.h"
#include "tests/th03/fakes/audio.h"
#include "tests/th03/fakes/fake.h"
#include "tests/th03/fakes/input.h"
#include "tests/th03/fakes/program.h"
#include "tests/th03/fakes/scene.h"
#include "th03/display/video.h"
#include "th03/scenes/pause.h"

#include "pc98/zun/palette.h"

#include <string.h>

static void M_Init(void)
{
    Fake_Reset();
    FakeAudio_Reset();
    Settings_Set(&(const SETTINGS) {});
    Session_Init();
    memset(&fake_Assets, 0, sizeof(fake_Assets));
    Wait_BeginApplication();
    Pause_Init();
    Palette_Bind(Video_SetDac);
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

// Checks that the audio calls from at on play one beep: reset the
// effects, pick the beep, then update.
static void M_CheckBeep(const size_t at)
{
    CHECK_EQ_INT(fake_Audio.count, at + 3);
    CHECK_EQ_INT(fake_Audio.calls[at].kind, FAKE_AUDIO_RESET_EFFECTS);
    CHECK_EQ_INT(fake_Audio.calls[at + 1].kind, FAKE_AUDIO_PLAY_EFFECT);
    CHECK_EQ_INT(fake_Audio.calls[at + 1].value, AUDIO_EFFECT_PAUSE);
    CHECK_EQ_INT(fake_Audio.calls[at + 2].kind, FAKE_AUDIO_UPDATE_EFFECTS);
}

static const char *M_Edge(const uint16_t keys)
{
    Wait_VSync();
    return M_Poll(keys);
}

TEST(quit_waits_for_all_keys_to_release_and_wins_over_resume)
{
    M_Init();
    CHECK(M_Begin(false, GAME_KEY_CANCEL | GAME_KEY_QUIT));
    M_CheckBeep(0);
    CHECK_EQ_INT(g_Palette->tone, 150);
    CHECK_EQ_STR(M_Poll(0), "");
    CHECK_EQ_STR(M_Edge(GAME_KEY_SHOT), "");
    CHECK_EQ_STR(M_Edge(0), "");
    CHECK_EQ_STR(
        M_Edge(GAME_KEY_QUIT | GAME_KEY_CANCEL), "Gameplay_Resume(quit)");
    CHECK_EQ_INT(fake_Audio.count, 3);
    CHECK_EQ_INT(g_Palette->tone, 150);
}

TEST(resume_waits_an_edge_after_release_then_flushes_one_exit_beep)
{
    M_Init();
    M_Begin(false, 0);
    CHECK_EQ_STR(M_Edge(GAME_KEY_CANCEL), "");
    CHECK_EQ_STR(M_Edge(GAME_KEY_SHOT), "");
    CHECK_EQ_STR(M_Edge(0), "");
    CHECK_EQ_INT(fake_Audio.count, 3);
    CHECK_EQ_STR(M_Edge(GAME_KEY_QUIT), "Gameplay_Resume");
    M_CheckBeep(3);
    CHECK_EQ_STR(M_Edge(GAME_KEY_CANCEL), "Gameplay_Resume");
    CHECK_EQ_INT(fake_Audio.count, 6);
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
            M_Edge(GAME_KEY_QUIT | GAME_KEY_CANCEL),
            edge < 17 ? "" : "Gameplay_Resume(quit)");
        const int16_t tone = edge < 17 ? 100 - edge * 6 : 0;
        CHECK_EQ_INT(g_Palette->tone, tone);
        CHECK_EQ_INT(g_Video->palette[15].red, (10 * tone / 100) * 17);
    }
    CHECK_EQ_INT(fake_Audio.count, 0);
}
