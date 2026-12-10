#include "tests/test.h"
#include "tests/th05/fakes/program.h"
#include "tests/th05/fakes/scene.h"
#include "tests/th05/th05_session.h"
#include "th05/audio.h"
#include "th05/display/text.h"
#include "th05/display/video.h"
#include "th05/gameplay.h"
#include "th05/input.h"
#include "th05/scenes/dialogue.h"
#include "th05/wait.h"

#include "pc98/zun/palette.h"

static BFNT_PATTERN_IMAGE m_Patterns[256];
static DIALOGUE_ASSETS m_Assets;
static unsigned m_Resumes;
static uint64_t m_Time;

void Gameplay_ResumeDialogue(void)
{
    m_Resumes++;
}

RESULT Gameplay_ClearStagePatterns(void)
{
    return OK;
}

RESULT Gameplay_AppendBossPatterns([[maybe_unused]] const uint8_t bank)
{
    return OK;
}

BOSS_SURVIVOR Gameplay_GetSurvivor(void)
{
    return BOSS_SURVIVOR_NONE;
}

const BFNT_PATTERN_IMAGE *Gameplay_GetPatterns(void)
{
    return m_Patterns;
}

RESULT Audio_FindSong(const char *const name, MUSIC_ID *const out)
{
    return FAIL("No song %s", name);
}

void Audio_LoadSong(const MUSIC_ID song)
{
}

void Audio_StartSong(void)
{
}

void Audio_StopSong(void)
{
}

// A box with one character, a key wait, a second character and the stop.
static const DIALOGUE_COMMAND m_Commands[] = {
    { .command = { .kind = DIALOGUE_BOX } },
    {
        .command = { .kind = DIALOGUE_TEXT },
        .glyph = { .selector = 'a', .advance = 8 },
    },
    { .command = { .kind = DIALOGUE_KEY } },
    {
        .command = { .kind = DIALOGUE_TEXT },
        .glyph = { .selector = 'b', .advance = 8 },
    },
    { .command = { .kind = DIALOGUE_STOP } },
};

static void M_Init(void)
{
    memset(&m_Assets, 0, sizeof(m_Assets));
    m_Assets.scripts[0][0] = (DIALOGUE_SCRIPT) {
        .commands = m_Commands,
        .count = (int32_t)ARRAY_SIZE(m_Commands),
    };
    fake_Assets.dialogue = m_Assets;
    m_Resumes = 0;
    m_Time = 0;
    Video_Init(&g_HeapAllocator);
    Text_InitRam();
    Wait_BeginApplication();
    Wait_BeginProgram();
    Palette_Bind(Video_SetDac);
    Input_Clear();
    TestSession_Edit()->character = 0;
    TestSession_Edit()->stage = 0;
    fake_Scene = (FAKE_SCENE) { .top = SCENE_DIALOGUE };
    Dialogue_Begin(&fake_Assets.dialogue);
}

static void M_Free(void)
{
    Dialogue_End();
    Text_ShutdownRam();
    Video_Shutdown();
}

static INPUT_SAMPLE M_Sample(const bool shot)
{
    m_Time += 16667;
    return (INPUT_SAMPLE) { .shot = shot, .frame_microseconds = m_Time };
}

// Runs one host frame: an update before its VSync, the VSync if it has
// one and an update after it. Returns the actions seen before the VSync.
static uint16_t M_Frame(const bool shot, const bool vsync)
{
    const INPUT_SAMPLE sample = M_Sample(shot);
    Input_Store(&sample);
    g_SceneDialogue.update();
    const uint16_t before = g_Input->actions;
    if (vsync) {
        Wait_VSync();
        g_SceneDialogue.update();
    }
    CHECK(fake_Scene.event != SCENE_EVENT_SHUTDOWN);
    return before;
}

// Begins with shot held, which spills the box's text up to its key wait.
static void M_ReachKeyWait(void)
{
    const INPUT_SAMPLE sample = M_Sample(true);
    Input_Store(&sample);
    CHECK(Result_Ignore(g_SceneDialogue.begin(SCENE_GAMEPLAY)));
    for (int frame = 0; frame < 60; frame++) {
        M_Frame(true, true);
    }
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    CHECK_EQ_INT(fake_Scene.notifies, 0);
}

static void M_Finish(void)
{
    for (int frame = 0; frame < 20 && fake_Scene.notifies == 0; frame++) {
        M_Frame(false, true);
    }
    CHECK_EQ_INT(fake_Scene.notifies, 1);
    CHECK_EQ_INT(fake_Scene.event, SCENE_EVENT_DONE);
    CHECK_EQ_INT(m_Resumes, 1);
}

TEST(key_wait_sees_a_release_only_after_its_frames_vsync)
{
    M_Init();
    M_ReachKeyWait();
    CHECK_EQ_INT(M_Frame(false, true), GAME_KEY_SHOT);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK_EQ_INT(M_Frame(true, true), 0);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    M_Finish();
    M_Free();
}

TEST(key_wait_sees_a_release_in_a_frame_without_vsync_one_frame_later)
{
    M_Init();
    M_ReachKeyWait();
    CHECK_EQ_INT(M_Frame(false, false), GAME_KEY_SHOT);
    CHECK_EQ_INT(M_Frame(false, true), 0);
    CHECK_EQ_INT(M_Frame(false, true), 0);
    CHECK_EQ_INT(M_Frame(true, true), 0);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    M_Finish();
    M_Free();
}

TEST(key_wait_ignores_a_press_until_the_next_vsync)
{
    M_Init();
    M_ReachKeyWait();
    M_Frame(false, true);
    CHECK_EQ_INT(M_Frame(true, false), 0);
    CHECK_EQ_INT(g_Input->actions, 0);
    CHECK_EQ_INT(fake_Scene.notifies, 0);
    M_Frame(true, true);
    CHECK_EQ_INT(g_Input->actions, GAME_KEY_SHOT);
    M_Finish();
    M_Free();
}
