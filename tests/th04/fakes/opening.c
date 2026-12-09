#include "tests/th04/fakes/opening.h"

#include "tests/test.h"
#include "tests/th04/fakes/audio_output.h"
#include "tests/th04/fakes/font_assets.h"
#include "tests/th04/th04_session.h"
#include "th04/assets/loaders/font_assets.h"
#include "th04/assets/loaders/opening.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/scene.h"
#include "th04/scenes/music_room.h"
#include "th04/scenes/title.h"
#include "th04/session.h"
#include "th04/wait.h"

#include "pc98/zun/palette.h"

#include <string.h>

static SESSION *m_Session;
static const VSYNC_COUNTERS *m_Clock;
static uint8_t *m_Marker;
static FAKE_OPENING_STEP m_Steps[512];
static size_t m_Count;
static uint64_t m_QuitAfter;
static FAKE_OPENING_FAILURE m_Failure;
static OPENING_ACTION m_Action;
static bool m_Active;
static bool m_AudioStarted;

void FakeOpening_Reset(void)
{
    m_Clock = nullptr;
    m_Marker = nullptr;
    m_Count = 0;
    m_QuitAfter = UINT64_MAX;
    m_Failure = FAKE_OPENING_OK;
    m_Action = OPENING_NONE;
    m_Active = m_AudioStarted = false;
}

void FakeOpening_Fail(const FAKE_OPENING_FAILURE failure)
{
    m_Failure = failure;
}

void FakeOpening_QuitAfter(const uint64_t edges)
{
    m_QuitAfter = edges;
}

void FakeOpening_SetAction(const OPENING_ACTION action)
{
    m_Action = action;
}

FAKE_OPENING_STEP FakeOpening_Observe(void)
{
    const PMD *const driver = FakeAudioOutput_GetDriver();
    return (FAKE_OPENING_STEP) {
        .chip_time = driver == nullptr ? 0 : Opna_GetTime(driver->chip.opna),
        .edges = m_Clock->edges,
        .count = m_Clock->count1,
        .actions = g_Input->actions,
        .blink = g_Text->blink_frame,
    };
}

size_t FakeOpening_GetSteps(void)
{
    return m_Count;
}

FAKE_OPENING_STEP FakeOpening_GetStep(const size_t index)
{
    CHECK(index < m_Count);
    return m_Steps[index];
}

bool FakeOpening_IsActive(void)
{
    return m_Active;
}

RESULT OpeningAssets_Load(
    VFS *files, const TEXT_FONT *const font, const ALLOCATOR *const allocator,
    OPENING_ASSETS *const out)
{
    FakeAudioOutput_Reset();
    m_Count = 0;
    m_Marker = Allocator_Alloc(allocator, 4096);
    memset(m_Marker, 0xa5, 4096);
    FAIL_IF(m_Failure == FAKE_OPENING_LOAD, "Synthetic opening load failure");
    out->font = font;
    return OK;
}

static RESULT M_OpeningBegin(const OPENING_ASSETS *assets)
{
    m_Session = TestSession_Edit();
    m_Clock = g_WaitVSync;
    m_Active = true;
    HighScores_BeginProcess(PROGRAM_OPENING);
    MUST(Audio_BeginProcess(PROGRAM_OPENING, &g_Session->options));
    m_AudioStarted = true;
    FAIL_IF(m_Failure == FAKE_OPENING_BEGIN, "Synthetic opening begin failure");
    const INPUT_SAMPLE held = { .bomb = true };
    Input_KeepSample(&held);
    return OK;
}

static RESULT M_OpeningUpdate(const INPUT_SAMPLE *sample)
{
    CHECK(m_Active);
    // The driver updates the opening again once the scene over it closes.
    CHECK(Scene_IsOpen(SCENE_OPENING));
    CHECK(m_Count < ARRAY_SIZE(m_Steps));
    m_Steps[m_Count++] = FakeOpening_Observe();
    FAIL_IF(
        m_Failure == FAKE_OPENING_UPDATE, "Synthetic opening update failure");
    const OPENING_ACTION action = m_Action;
    m_Action = OPENING_NONE;
    switch (action) {
    case OPENING_GAME:
    case OPENING_EXTRA:
        Session_PrepareSelection(action == OPENING_EXTRA);
        Scene_Notify(SCENE_EVENT_OPEN_SELECT);
        break;
    case OPENING_SCORES:
        Scene_Notify(SCENE_EVENT_OPEN_HIGH_SCORES);
        break;
    case OPENING_MUSIC:
        Scene_Notify(SCENE_EVENT_OPEN_MUSIC_ROOM);
        break;
    case OPENING_DEMO:
        Session_PrepareDemo();
        Scene_Notify(SCENE_EVENT_START);
        break;
    case OPENING_NONE:
        if (m_Clock->edges >= m_QuitAfter) {
            Scene_Notify(SCENE_EVENT_SHUTDOWN);
        }
        break;
    }
    return OK;
}

static void M_OpeningEnd(void)
{
    if (m_Active) {
        CHECK(FakeFontAssets_IsLoaded());
        CHECK_EQ_INT(m_Marker[0], 0xa5);
        CHECK_EQ_INT(m_Marker[4095], 0xa5);
        if (m_AudioStarted) {
            Audio_EndProcess();
        }
        HighScores_EndProcess();
        m_Active = m_AudioStarted = false;
    }
}

// Runs the real one's process lifetimes around the fake, without the song
// fade into MAIN. The title stands in for OP's menu: it reports each
// update as a step and takes the action the test set.
static void M_TitleUpdate(void)
{
    if (!Result_Log(M_OpeningUpdate(g_InputSample), LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    }
}

// Ends MAINE's processes and resets the screen and clock as the real
// one does after MAIN or MAINE.
static void M_Return(const SCENE from)
{
    if (g_Session->program == PROGRAM_ENDING) {
        HighScores_EndProcess();
        Audio_EndProcess();
        Session_EndEnding();
    }
    Video_ScrollUp(0);
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        Video_Clear();
    }
    Video_ShowPage(0);
    if (from != SCENE_GAMEPLAY) {
        Text_Clear(0);
    }
    Palette_Reset();
    Palette_Show();
    Wait_BeginProgram();
}

static RESULT M_SceneBegin(const SCENE from)
{
    Input_Clear();
    if (from != SCENE_NONE) {
        M_Return(from);
    }
    MUST(M_OpeningBegin(nullptr));
    MusicRoom_BeginProcess();
    Scene_Notify(SCENE_EVENT_OPEN_TITLE);
    return OK;
}

static void M_SceneUpdate(void)
{
    Scene_Notify(SCENE_EVENT_OPEN_TITLE);
}

static void M_SceneEnd(const SCENE next)
{
    MusicRoom_EndProcess();
    M_OpeningEnd();
    Wait_EndProgram();
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};

static RESULT M_TitleBegin(const SCENE from)
{
    return OK;
}

static void M_TitleEnd(const SCENE next)
{
}

const SCENE_STRATEGY g_SceneTitle = {
    .begin = M_TitleBegin,
    .update = M_TitleUpdate,
    .end = M_TitleEnd,
};
