#include "tests/th04/fakes/selection.h"

#include "tests/test.h"
#include "tests/th04/fakes/font_assets.h"
#include "tests/th04/th04_session.h"
#include "th04/assets/loaders/font_assets.h"
#include "th04/assets/loaders/selection.h"
#include "th04/assets/loaders/sprite_assets.h"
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
    CHECK(FakeFontAssets_IsLoaded());
    CHECK_EQ_INT(g_Session->program, PROGRAM_OPENING);
    m_Session = TestSession_Edit();
    m_Active = true;
}

static void M_SelectionEnd(void)
{
    if (!m_Active) {
        return;
    }
    CHECK(FakeFontAssets_IsLoaded());
    m_Active = false;
}

// Forwards to the fake screen and closes or starts MAIN, as the real one.
static void M_SceneUpdate(void)
{
    CHECK(m_Active);
    Input_KeepSample(g_InputSample);
    if (!m_Complete) {
        return;
    }
    if (!m_Cancelled) {
        Session_ChooseSelection(CHARACTER_MARISA, SHOT_B);
    }
    Scene_Notify(m_Cancelled ? SCENE_EVENT_DONE : SCENE_EVENT_START);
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
