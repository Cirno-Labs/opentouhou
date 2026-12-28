#include "tests/th04/fakes/ending.h"

#include "tests/test.h"
#include "tests/th04/fakes/font_assets.h"
#include "tests/th04/fakes/gameplay.h"
#include "tests/th04/th04_session.h"
#include "th04/assets/loaders/congratulations.h"
#include "th04/assets/loaders/cutscene.h"
#include "th04/assets/loaders/font_assets.h"
#include "th04/assets/loaders/staff_roll.h"
#include "th04/assets/loaders/verdict.h"
#include "th04/input.h"
#include "th04/program.h"
#include "th04/scenes/congratulations.h"
#include "th04/scenes/cutscene.h"
#include "th04/scenes/staff_roll.h"
#include "th04/scenes/verdict.h"
#include "th04/session.h"
#include "th04/wait.h"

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
    CHECK(!FakeGameplay_IsActive() && FakeFontAssets_IsLoaded());
    if (session != nullptr) {
        CHECK_EQ_INT(*g_ProgramKind, PROGRAM_ENDING);
        m_Session = TestSession_Edit();
    }
    m_Screen = screen;
    m_Complete = false;
}

static void M_End(const FAKE_ENDING_SCREEN screen)
{
    if (m_Screen != screen) {
        return;
    }
    CHECK(FakeFontAssets_IsLoaded());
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

void CutsceneAssets_LayOut(CUT_SCRIPT *const script)
{
}

const TEXT_GLYPH *CutsceneAssets_GetCell(const CUT_COMMAND *const command)
{
    static const TEXT_GLYPH cell = { .advance = 16 };
    return &cell;
}

int32_t CutsceneAssets_GetWordWidth(
    const CUT_SCRIPT *const script, const int32_t first)
{
    return 0;
}

static void M_OpenCutscene(
    const CUTSCENE_ASSETS *assets, const TEXT_GLYPH gaiji[256])
{
    M_Begin(FAKE_ENDING_CUTSCENE, g_Session);
}

static RESULT M_StepCutscene(const INPUT_SAMPLE *sample, bool *const complete)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_CUTSCENE);
    FAIL_IF(m_FailUpdate, "Authored cutscene update failure");
    *complete = m_Complete;
    return OK;
}

static void M_CloseCutscene(void)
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

static void M_OpenStaffRoll(const STAFF_ROLL_ASSETS *assets)
{
    M_Begin(FAKE_ENDING_STAFF, nullptr);
}

static RESULT M_StepStaffRoll(bool *const complete)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_STAFF);
    FAIL_IF(m_FailUpdate, "Authored staff update failure");
    *complete = m_Complete;
    return OK;
}

static void M_CloseStaffRoll(void)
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

static void M_OpenVerdict(
    const VERDICT_ASSETS *assets, const TEXT_GLYPH gaiji[256])
{
    M_Begin(FAKE_ENDING_VERDICT, g_Session);
}

static bool M_StepVerdict(const INPUT_SAMPLE *sample)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_VERDICT);
    return m_Complete;
}

static void M_CloseVerdict(void)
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

static void M_OpenCongratulations(const CONGRATULATIONS_ASSETS *assets)
{
    M_Begin(FAKE_ENDING_CONGRATULATIONS, g_Session);
}

static bool M_StepCongratulations(const INPUT_SAMPLE *sample)
{
    CHECK_EQ_INT(m_Screen, FAKE_ENDING_CONGRATULATIONS);
    return m_Complete;
}

static void M_CloseCongratulations(void)
{
    M_End(FAKE_ENDING_CONGRATULATIONS);
}

// The fake screens' strategies open what the real ones open, without the
// song fades.

static void M_CutsceneUpdate(void)
{
    bool complete = false;
    const RESULT result = M_StepCutscene(g_InputSample, &complete);
    if (!Result_Log(result, LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (complete) {
        Scene_Notify(SCENE_EVENT_OPEN_STAFF_ROLL);
    }
}

static RESULT M_CutsceneBegin(const SCENE from)
{
    M_OpenCutscene(nullptr, nullptr);
    M_CutsceneUpdate();
    return OK;
}

static void M_CutsceneEnd(const SCENE next)
{
    M_CloseCutscene();
}

const SCENE_STRATEGY g_SceneCutscene = {
    .begin = M_CutsceneBegin,
    .update = M_CutsceneUpdate,
    .end = M_CutsceneEnd,
};

static void M_StaffRollUpdate(void)
{
    bool complete = false;
    if (!Result_Log(M_StepStaffRoll(&complete), LOG_LEVEL_ERROR)) {
        Scene_Notify(SCENE_EVENT_SHUTDOWN);
    } else if (complete) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    }
}

static RESULT M_StaffRollBegin(const SCENE from)
{
    M_OpenStaffRoll(nullptr);
    M_StaffRollUpdate();
    return OK;
}

static void M_StaffRollEnd(const SCENE next)
{
    M_CloseStaffRoll();
}

const SCENE_STRATEGY g_SceneStaffRoll = {
    .begin = M_StaffRollBegin,
    .update = M_StaffRollUpdate,
    .end = M_StaffRollEnd,
};

static WAIT m_NameEntryWait;
static bool m_NameEntryDelay;

// Closes screen, waits 100 counts and opens the name entry, as the real
// verdict and congratulations do.
static void M_DelayNameEntry(const FAKE_ENDING_SCREEN screen)
{
    M_End(screen);
    Wait_Delay(&m_NameEntryWait, 100);
    m_NameEntryDelay = true;
}

static bool M_UpdateNameEntryDelay(void)
{
    if (!m_NameEntryDelay) {
        return false;
    }
    if (Wait_Ready(&m_NameEntryWait)) {
        m_NameEntryDelay = false;
        Scene_Notify(SCENE_EVENT_ENTER_SCORE);
    }
    return true;
}

static void M_VerdictUpdate(void)
{
    if (M_UpdateNameEntryDelay() || !M_StepVerdict(g_InputSample)) {
        return;
    }
    const SESSION *const session = g_Session;
    if (session->end_sequence == END_SEQUENCE_GOOD
        || (session->end_sequence == END_SEQUENCE_BAD
            && session->options.difficulty == 0)) {
        Scene_Notify(SCENE_EVENT_OPEN_CONGRATULATIONS);
    } else if (session->end_sequence == END_SEQUENCE_BAD) {
        M_DelayNameEntry(FAKE_ENDING_VERDICT);
    } else {
        Scene_Notify(SCENE_EVENT_DONE);
    }
}

static RESULT M_VerdictBegin(const SCENE from)
{
    m_NameEntryDelay = false;
    M_OpenVerdict(nullptr, nullptr);
    M_VerdictUpdate();
    return OK;
}

static void M_VerdictEnd(const SCENE next)
{
    M_CloseVerdict();
}

const SCENE_STRATEGY g_SceneVerdict = {
    .begin = M_VerdictBegin,
    .update = M_VerdictUpdate,
    .end = M_VerdictEnd,
};

static void M_CongratulationsUpdate(void)
{
    if (M_UpdateNameEntryDelay() || !M_StepCongratulations(g_InputSample)) {
        return;
    }
    if (g_Session->end_sequence == END_SEQUENCE_EXTRA) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    } else {
        M_DelayNameEntry(FAKE_ENDING_CONGRATULATIONS);
    }
}

static RESULT M_CongratulationsBegin(const SCENE from)
{
    m_NameEntryDelay = false;
    M_OpenCongratulations(nullptr);
    M_CongratulationsUpdate();
    return OK;
}

static void M_CongratulationsEnd(const SCENE next)
{
    M_CloseCongratulations();
}

const SCENE_STRATEGY g_SceneCongratulations = {
    .begin = M_CongratulationsBegin,
    .update = M_CongratulationsUpdate,
    .end = M_CongratulationsEnd,
};
