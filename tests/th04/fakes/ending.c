#include "tests/th04/fakes/ending.h"

#include "tests/test.h"
#include "tests/th04/fakes/fonts.h"
#include "tests/th04/fakes/gameplay.h"
#include "th04/scenes/congratulations.h"
#include "th04/scenes/cutscene.h"
#include "th04/scenes/staff_roll.h"
#include "th04/scenes/verdict.h"

static FAKE_ENDING_SCREEN m_Screen;
static FAKE_ENDING_SCREEN m_FailLoad;
static const SESSION *m_Session;
static bool m_Complete;
static bool m_FailUpdate;

void FakeEnding_Reset(void)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_NONE);
    m_FailLoad = FAKE_ENDING_NONE;
    m_Session = nullptr;
    m_Complete = m_FailUpdate = false;
}

FAKE_ENDING_SCREEN FakeEnding_GetScreen(void)
{
    return m_Screen;
}

void FakeEnding_Complete(void)
{
    CHECK(m_Screen != FAKE_ENDING_NONE);
    m_Complete = true;
}

void FakeEnding_FailLoad(const FAKE_ENDING_SCREEN screen)
{
    m_FailLoad = screen;
}

void FakeEnding_FailUpdate(const bool fail)
{
    m_FailUpdate = fail;
}

SESSION FakeEnding_GetSession(void)
{
    CHECK(m_Session != nullptr);
    return *m_Session;
}

static void M_Begin(
    const FAKE_ENDING_SCREEN screen, const SESSION *const session)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_NONE);
    CHECK(!FakeGameplay_IsActive() && FakeFonts_IsLoaded());
    if (session != nullptr) {
        CHECK_EQ_INT(session->program, PROGRAM_ENDING);
        m_Session = session;
    }
    m_Screen = screen;
    m_Complete = false;
}

static void M_End(const FAKE_ENDING_SCREEN screen)
{
    CHECK_EQ_INT(m_Screen, screen);
    CHECK(FakeFonts_IsLoaded());
    m_Screen = FAKE_ENDING_NONE;
}

RESULT CutsceneAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    CUTSCENE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        m_FailLoad == FAKE_ENDING_CUTSCENE, "Authored cutscene load failure");
    return OK;
}

void CutsceneAssets_Free(
    CUTSCENE_ASSETS *const assets, const ALLOCATOR *allocator)
{
    CHECK(m_Screen != FAKE_ENDING_CUTSCENE);
    memset(assets, 0, sizeof(*assets));
}

void Cutscene_Begin(
    const CUTSCENE_ASSETS *assets, const SESSION *const session,
    const TEXT_GLYPH gaiji[256], WAIT_CLOCK *clock, INPUT_FRAME *input)
{
    M_Begin(FAKE_ENDING_CUTSCENE, session);
}

RESULT Cutscene_Update(const INPUT_SAMPLE *sample, bool *const complete)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_CUTSCENE);
    FAIL_IF(m_FailUpdate, "Authored cutscene update failure");
    *complete = m_Complete;
    return OK;
}

void Cutscene_End(void)
{
    M_End(FAKE_ENDING_CUTSCENE);
}

RESULT StaffRollAssets_Load(
    VFS *files, const ALLOCATOR *allocator, STAFF_ROLL_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad == FAKE_ENDING_STAFF, "Authored staff load failure");
    return OK;
}

void StaffRollAssets_Free(
    STAFF_ROLL_ASSETS *const assets, const ALLOCATOR *allocator)
{
    CHECK(m_Screen != FAKE_ENDING_STAFF);
    memset(assets, 0, sizeof(*assets));
}

void StaffRoll_Begin(const STAFF_ROLL_ASSETS *assets, WAIT_CLOCK *clock)
{
    M_Begin(FAKE_ENDING_STAFF, nullptr);
}

RESULT StaffRoll_Update(bool *const complete)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_STAFF);
    FAIL_IF(m_FailUpdate, "Authored staff update failure");
    *complete = m_Complete;
    return OK;
}

void StaffRoll_End(void)
{
    M_End(FAKE_ENDING_STAFF);
}

RESULT VerdictAssets_Load(
    VFS *files, const TEXT_FONT *font, const ALLOCATOR *allocator,
    VERDICT_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad == FAKE_ENDING_VERDICT, "Authored verdict load failure");
    return OK;
}

void VerdictAssets_Free(
    VERDICT_ASSETS *const assets, const ALLOCATOR *allocator)
{
    CHECK(m_Screen != FAKE_ENDING_VERDICT);
    memset(assets, 0, sizeof(*assets));
}

void Verdict_Begin(
    const VERDICT_ASSETS *assets, SESSION *const session,
    const TEXT_GLYPH gaiji[256], WAIT_CLOCK *clock, INPUT_FRAME *input)
{
    M_Begin(FAKE_ENDING_VERDICT, session);
}

bool Verdict_Update(const INPUT_SAMPLE *sample)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_VERDICT);
    return m_Complete;
}

void Verdict_End(void)
{
    M_End(FAKE_ENDING_VERDICT);
}

RESULT CongratulationsAssets_Load(
    VFS *files, const ALLOCATOR *allocator, CONGRATULATIONS_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(
        m_FailLoad == FAKE_ENDING_CONGRATULATIONS,
        "Authored congratulations load failure");
    return OK;
}

void CongratulationsAssets_Free(
    CONGRATULATIONS_ASSETS *const assets, const ALLOCATOR *allocator)
{
    CHECK(m_Screen != FAKE_ENDING_CONGRATULATIONS);
    memset(assets, 0, sizeof(*assets));
}

void Congratulations_Begin(
    const CONGRATULATIONS_ASSETS *assets, const SESSION *const session,
    WAIT_CLOCK *clock, INPUT_FRAME *input)
{
    M_Begin(FAKE_ENDING_CONGRATULATIONS, session);
}

bool Congratulations_Update(const INPUT_SAMPLE *sample)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_CONGRATULATIONS);
    return m_Complete;
}

void Congratulations_End(void)
{
    M_End(FAKE_ENDING_CONGRATULATIONS);
}
