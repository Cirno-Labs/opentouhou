#include "tests/th04/fakes/selection.h"

#include "tests/test.h"
#include "tests/th04/fakes/fonts.h"
#include "tests/th04/th04_session.h"
#include "th04/input.h"
#include "th04/session.h"

static SESSION *m_Session;
static bool m_FailLoad;
static bool m_Active;
static bool m_Complete;
static bool m_Cancelled;

void FakeSelection_Reset(void)
{
    m_Session = nullptr;
    m_FailLoad = m_Active = m_Complete = m_Cancelled = false;
}

void FakeSelection_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

void FakeSelection_Complete(const bool cancelled)
{
    m_Complete = true;
    m_Cancelled = cancelled;
}

bool FakeSelection_IsActive(void)
{
    return m_Active;
}

SESSION FakeSelection_GetSession(void)
{
    CHECK(m_Session != nullptr);
    return *m_Session;
}

RESULT SelectionAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    SELECTION_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic selection load failure");
    return OK;
}

static void M_SelectionBegin(
    const SELECTION_ASSETS *assets, const SPRITE_BANK *portraits,
    const uint8_t cleared[2][5])
{
    CHECK(!m_Active);
    CHECK(FakeFonts_IsLoaded());
    CHECK_EQ_INT(g_Session->program, PROGRAM_OPENING);
    m_Session = TestSession_Edit();
    m_Active = true;
}

static SELECTION_EVENTS M_SelectionUpdate(const INPUT_SAMPLE *const sample)
{
    CHECK(m_Active);
    Input_KeepSample(sample);
    if (m_Complete && !m_Cancelled) {
        Session_ChooseSelection(CHARACTER_MARISA, SHOT_B);
    }
    return (SELECTION_EVENTS) {
        .complete = m_Complete,
        .cancelled = m_Cancelled,
        .character = m_Session->character,
        .shot = m_Session->shot,
    };
}

static void M_SelectionEnd(void)
{
    if (!m_Active) {
        return;
    }
    CHECK(FakeFonts_IsLoaded());
    m_Active = false;
}

// Forwards to the fake screen and closes or starts MAIN, as the real one.
static void M_SceneUpdate(void)
{
    const SELECTION_EVENTS result = M_SelectionUpdate(g_InputSample);
    if (result.complete) {
        Scene_Notify(result.cancelled ? SCENE_EVENT_DONE : SCENE_EVENT_START);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_SelectionBegin(nullptr, nullptr, nullptr);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_SelectionEnd();
}

const SCENE_STRATEGY g_SceneSelection = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
