#include "tests/th04/fakes/name_entry.h"

#include "tests/test.h"
#include "tests/th04/fakes/dialogue.h"
#include "tests/th04/fakes/fonts.h"
#include "tests/th04/fakes/game_over.h"
#include "tests/th04/fakes/gameplay.h"
#include "tests/th04/th04_session.h"
#include "th04/assets/loaders/fonts.h"
#include "th04/assets/loaders/name_entry.h"
#include "th04/input.h"
#include "th04/session.h"
#include "th04/wait.h"

static const SESSION *m_Session;
static const VSYNC_COUNTERS *m_Clock;
static bool m_Active;
static bool m_Complete;
static bool m_FailLoad;
static bool m_FailUpdate;

void FakeNameEntry_Reset(void)
{
    CHECK(!m_Active);
    m_Session = nullptr;
    m_Clock = nullptr;
    m_Complete = m_FailLoad = m_FailUpdate = false;
}

void FakeNameEntry_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

void FakeNameEntry_FailUpdate(const bool fail)
{
    m_FailUpdate = fail;
}

void FakeNameEntry_Complete(void)
{
    CHECK(m_Active);
    m_Complete = true;
}

bool FakeNameEntry_IsActive(void)
{
    return m_Active;
}

SESSION FakeNameEntry_GetSession(void)
{
    CHECK(m_Session != nullptr);
    return *m_Session;
}

VSYNC_COUNTERS FakeNameEntry_GetClock(void)
{
    CHECK(m_Clock != nullptr);
    return *m_Clock;
}

RESULT NameEntryAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    NAME_ENTRY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Authored name_entry load failure");
    CHECK(FakeFonts_IsLoaded());
    return OK;
}

void NameEntryAssets_Free(
    NAME_ENTRY_ASSETS *const assets, const ALLOCATOR *allocator)
{
    CHECK(!m_Active);
    memset(assets, 0, sizeof(*assets));
}

static void M_NameEntryBegin(
    const NAME_ENTRY_ASSETS *assets, const TEXT_GLYPH gaiji[256])
{
    CHECK(!m_Active && !FakeGameplay_IsActive());
    CHECK(!FakeDialogue_IsActive() && !FakeGameOver_IsActive());
    CHECK(FakeFonts_IsLoaded());
    CHECK_EQ_INT(g_Session->program, PROGRAM_ENDING);
    m_Session = TestSession_Edit();
    m_Clock = g_WaitVSync;
    m_Active = true;
    m_Complete = false;
}

static RESULT M_NameEntryUpdate(
    const INPUT_SAMPLE *sample, bool *const complete)
{
    CHECK(m_Active);
    FAIL_IF(m_FailUpdate, "Authored name_entry update failure");
    *complete = m_Complete;
    return OK;
}

static void M_NameEntryEnd(void)
{
    if (!m_Active) {
        return;
    }
    CHECK(FakeFonts_IsLoaded());
    m_Active = false;
}

// Forwards to the fake screen and opens what the real one opens, without
// the palette and song changes.
static void M_SceneUpdate(void)
{
    bool complete = false;
    const RESULT result = M_NameEntryUpdate(g_InputSample, &complete);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
        return;
    }
    if (!complete) {
        return;
    }
    const END_SEQUENCE sequence = g_Session->end_sequence;
    if (sequence == END_SEQUENCE_EXTRA) {
        Scene_Notify(SCENE_EVENT_OPEN_CONGRATULATIONS);
    } else if (sequence == END_SEQUENCE_SCORE) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    } else {
        Scene_Notify(SCENE_EVENT_RETURN_OPENING);
    }
}

static RESULT M_SceneBegin(const SCENE from)
{
    M_NameEntryBegin(nullptr, nullptr);
    M_SceneUpdate();
    return OK;
}

static void M_SceneEnd(const SCENE next)
{
    M_NameEntryEnd();
}

const SCENE_STRATEGY g_SceneNameEntry = {
    .begin = M_SceneBegin,
    .update = M_SceneUpdate,
    .end = M_SceneEnd,
};
