#include "tests/th04/fakes/opening.h"

#include "tests/test.h"
#include "tests/th04/fakes/audio_output.h"
#include "tests/th04/fakes/fonts.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/saves.h"
#include "th04/scene.h"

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
static bool m_Suspended;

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
    m_Suspended = false;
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
    m_Suspended = false;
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
    CHECK(!m_Suspended);
    CHECK(m_Count < ARRAY_SIZE(m_Steps));
    m_Steps[m_Count++] = FakeOpening_Observe();
    FAIL_IF(
        m_Failure == FAKE_OPENING_UPDATE, "Synthetic opening update failure");
    const OPENING_ACTION action = m_Action;
    m_Suspended = action != OPENING_NONE;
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

void Opening_Return(void)
{
    CHECK(m_Suspended);
    m_Suspended = false;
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
