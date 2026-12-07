#include "tests/th04/fakes/opening.h"

#include "tests/test.h"
#include "tests/th04/fakes/audio_output.h"
#include "tests/th04/fakes/fonts.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/saves.h"
#include "th04/scene.h"
#include "th04/scene_run.h"
#include "th04/scenes/ending.h"
#include "th04/scenes/music_room.h"

#include <string.h>

static SESSION *m_Session;
static WAIT_CLOCK *m_Clock;
static INPUT_FRAME *m_Input;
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
    m_Input = nullptr;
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
        .chip_time = driver == nullptr ? 0 : Opna_Time(driver->chip.opna),
        .edges = m_Clock->edges,
        .count = m_Clock->count1,
        .actions = m_Input->actions,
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
    VFS *files, const TEXT_FONT *const font, const SESSION *session,
    const ALLOCATOR *const allocator, OPENING_ASSETS *const out)
{
    FakeAudioOutput_Reset();
    m_Count = 0;
    m_Marker = Allocator_Alloc(allocator, 4096);
    memset(m_Marker, 0xa5, 4096);
    FAIL_IF(m_Failure == FAKE_OPENING_LOAD, "Synthetic opening load failure");
    out->font = font;
    return OK;
}

RESULT Opening_Begin(
    const OPENING_ASSETS *assets, SESSION *const session,
    WAIT_CLOCK *const clock, INPUT_FRAME *const input)
{
    m_Session = session;
    m_Clock = clock;
    m_Input = input;
    m_Active = true;
    Saves_BeginProcess(PROGRAM_OPENING);
    MUST(Audio_BeginProcess(PROGRAM_OPENING, &session->options));
    m_AudioStarted = true;
    FAIL_IF(m_Failure == FAKE_OPENING_BEGIN, "Synthetic opening begin failure");
    const INPUT_SAMPLE held = { .bomb = true };
    Input_Reset(input, &held);
    return OK;
}

RESULT Opening_Update(const INPUT_SAMPLE *sample)
{
    CHECK(m_Active);
    // The driver updates the opening again once the scene over it closes.
    CHECK(Scene_GetTop() == SCENE_OPENING);
    CHECK(m_Count < ARRAY_SIZE(m_Steps));
    m_Steps[m_Count++] = FakeOpening_Observe();
    FAIL_IF(
        m_Failure == FAKE_OPENING_UPDATE, "Synthetic opening update failure");
    const OPENING_ACTION action = m_Action;
    m_Action = OPENING_NONE;
    switch (action) {
    case OPENING_GAME:
    case OPENING_EXTRA:
        Session_PrepareSelection(m_Session, action == OPENING_EXTRA);
        Scene_Notify(SCENE_EVENT_OPEN_SELECTION);
        break;
    case OPENING_SCORES:
        Scene_Notify(SCENE_EVENT_OPEN_SCORES);
        break;
    case OPENING_MUSIC:
        Scene_Notify(SCENE_EVENT_OPEN_MUSIC);
        break;
    case OPENING_DEMO:
        Session_PrepareDemo(m_Session);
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

void Opening_End(void)
{
    if (m_Active) {
        CHECK(FakeFonts_IsLoaded());
        CHECK_EQ_INT(m_Marker[0], 0xa5);
        CHECK_EQ_INT(m_Marker[4095], 0xa5);
        if (m_AudioStarted) {
            Audio_EndProcess();
        }
        Saves_EndProcess();
        m_Active = m_AudioStarted = false;
    }
}

// Runs the real one's process lifetimes around the fake, without the song
// fade into MAIN.
static void M_SceneUpdate(void)
{
    if (IS_OK(g_SceneRun.result)) {
        SceneRun_Check(Opening_Update(g_SceneRun.sample));
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    SceneRun_ClearInput();
    if (from != SCENE_NONE) {
        Ending_ReturnToOpening(from);
    }
    g_SceneRun.opening_started = true;
    if (!SceneRun_Check(Opening_Begin(
            nullptr, &g_SceneRun.session, &g_SceneRun.clock,
            &g_SceneRun.input))) {
        return OK;
    }
    MusicRoom_BeginProcess();
    g_SceneRun.music_process_started = true;
    if (g_SceneRun.sample != nullptr) {
        M_SceneUpdate();
    }
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    MusicRoom_EndProcess();
    g_SceneRun.music_process_started = false;
    Opening_End();
    g_SceneRun.opening_started = false;
    Wait_End(&g_SceneRun.clock);
}

const SCENE_STRATEGY g_SceneOpening = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
