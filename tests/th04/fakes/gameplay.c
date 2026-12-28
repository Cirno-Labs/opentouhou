#include "tests/th04/fakes/gameplay.h"

#include "tests/test.h"
#include "tests/th04/fakes/font_assets.h"
#include "tests/th04/th04_session.h"
#include "th04/assets/loaders/pause.h"
#include "th04/audio.h"
#include "th04/high_scores.h"
#include "th04/input.h"
#include "th04/program.h"
#include "th04/scene.h"
#include "th04/scenes/pause.h"
#include "th04/session.h"
#include "th04/wait.h"

GAMEPLAY fake_Gameplay;
const GAMEPLAY *const g_Gameplay = &fake_Gameplay;

static SESSION *m_Session;
static const VSYNC_COUNTERS *m_Clock;
static GAMEPLAY_EVENT m_Event;
static bool m_PauseDone;
static bool m_PauseQuit;
static unsigned m_Resumes;
static unsigned m_DialogueResumes;
static INPUT_FRAME m_DialogueInput;
static unsigned m_GameOverResumes;
static INPUT_FRAME m_GameOverInput;
static bool m_Active;
static bool m_FailLoad;
static bool m_Pausing;

void FakeGameplay_Reset(void)
{
    memset(&fake_Gameplay, 0, sizeof(fake_Gameplay));
    m_Session = nullptr;
    m_Clock = nullptr;
    m_Event = GAMEPLAY_RUNNING;
    m_PauseDone = m_PauseQuit = false;
    m_Resumes = 0;
    m_DialogueResumes = 0;
    m_GameOverResumes = 0;
    memset(&m_GameOverInput, 0, sizeof(m_GameOverInput));
    memset(&m_DialogueInput, 0, sizeof(m_DialogueInput));
    m_Active = m_FailLoad = m_Pausing = false;
}

void FakeGameplay_Request(const GAMEPLAY_EVENT event)
{
    m_Event = event;
}

void FakeGameplay_PrepareEnding(const END_SEQUENCE sequence, const int32_t rank)
{
    CHECK(m_Active);
    m_Session->options.difficulty = rank;
    if (sequence == END_SEQUENCE_EXTRA) {
        m_Session->stage = m_Session->resource_stage = STAGE_EXTRA;
        Session_PrepareExtra();
    } else {
        Session_PrepareEnding(sequence);
    }
    m_Event = GAMEPLAY_GAME_CLEAR;
}

void FakeGameplay_FailLoad(const bool fail)
{
    m_FailLoad = fail;
}

bool FakeGameplay_IsActive(void)
{
    return m_Active;
}

SESSION FakeGameplay_GetSession(void)
{
    CHECK(m_Session != nullptr);
    return *m_Session;
}

VSYNC_COUNTERS FakeGameplay_GetClock(void)
{
    CHECK(m_Clock != nullptr);
    return *m_Clock;
}

unsigned FakeGameplay_GetPauseResumes(void)
{
    return m_Resumes;
}

void FakeGameplay_CompletePause(const bool quit)
{
    CHECK(m_Pausing);
    m_PauseDone = true;
    m_PauseQuit = quit;
}

RESULT GameplayAssets_Load(
    VFS *files, const TEXT_FONT *const font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic gameplay load failure");
    CHECK(FakeFontAssets_IsLoaded());
    out->font = font;
    return OK;
}

RESULT Gameplay_Begin(const GAMEPLAY_ASSETS *assets)
{
    CHECK(!m_Active);
    CHECK_EQ_INT(*g_ProgramKind, PROGRAM_MAIN);
    CHECK(Wait_HandlerInstalled());
    m_Session = TestSession_Edit();
    m_Clock = g_WaitVSync;
    m_Active = true;
    MUST(Audio_BeginProcess(PROGRAM_MAIN, &g_Session->options));
    HighScores_BeginProcess(PROGRAM_MAIN);
    return OK;
}

RESULT Gameplay_Update(const INPUT_SAMPLE *sample)
{
    CHECK(m_Active && !m_Pausing);
    switch (m_Event) {
    case GAMEPLAY_RUNNING:
        break;
    case GAMEPLAY_PAUSE:
        Scene_Notify(SCENE_EVENT_PAUSE);
        break;
    case GAMEPLAY_OUT_OF_LIVES:
        Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
        break;
    case GAMEPLAY_DIALOGUE_BEFORE_BOSS:
    case GAMEPLAY_DIALOGUE_AFTER_BOSS:
        Scene_Notify(SCENE_EVENT_DIALOGUE);
        break;
    case GAMEPLAY_BAD_ENDING: {
        const SCENE_EVENT_DIALOGUE_ARGS args = { .bad_ending = true };
        Scene_NotifyWith(SCENE_EVENT_DIALOGUE, &args, sizeof(args));
        break;
    }
    case GAMEPLAY_GAME_CLEAR:
        Scene_Notify(SCENE_EVENT_GAME_CLEAR);
        break;
    case GAMEPLAY_ABORT_GAME:
        Scene_Notify(SCENE_EVENT_ABORT_GAME);
        break;
    case GAMEPLAY_DEMO_END:
        Scene_Notify(SCENE_EVENT_DONE);
        break;
    }
    return OK;
}

void Gameplay_GetStatistics(RUN_STATISTICS *const out)
{
    CHECK(m_Active);
    memset(out, 0, sizeof(*out));
    out->frames = 123;
    out->score[2] = 4;
}

void Gameplay_ResumePause(const bool quit)
{
    CHECK(m_Active && !m_Pausing);
    CHECK_EQ_INT(m_Event, GAMEPLAY_PAUSE);
    m_Resumes++;
    m_Event = quit ? GAMEPLAY_ABORT_GAME : GAMEPLAY_RUNNING;
}

unsigned FakeGameplay_GetDialogueResumes(void)
{
    return m_DialogueResumes;
}

INPUT_FRAME FakeGameplay_GetDialogueInput(void)
{
    return m_DialogueInput;
}

void Gameplay_ResumeDialogue(void)
{
    CHECK(m_Active && !m_Pausing);
    CHECK(
        m_Event == GAMEPLAY_DIALOGUE_BEFORE_BOSS
        || m_Event == GAMEPLAY_DIALOGUE_AFTER_BOSS
        || m_Event == GAMEPLAY_BAD_ENDING);
    m_DialogueResumes++;
    m_DialogueInput = *g_Input;
    if (m_Event == GAMEPLAY_BAD_ENDING) {
        Session_PrepareEnding(END_SEQUENCE_BAD);
        m_Event = GAMEPLAY_GAME_CLEAR;
    } else {
        m_Event = GAMEPLAY_RUNNING;
    }
}

unsigned FakeGameplay_GetGameOverResumes(void)
{
    return m_GameOverResumes;
}

INPUT_FRAME FakeGameplay_GetGameOverInput(void)
{
    return m_GameOverInput;
}

void Gameplay_ResumeGameOver(void)
{
    CHECK(m_Active && !m_Pausing);
    CHECK_EQ_INT(m_Event, GAMEPLAY_OUT_OF_LIVES);
    m_GameOverResumes++;
    m_GameOverInput = *g_Input;
    m_Event = GAMEPLAY_RUNNING;
}

void Gameplay_End(void)
{
    if (!m_Active) {
        return;
    }
    CHECK(!m_Pausing);
    CHECK(FakeFontAssets_IsLoaded());
    HighScores_EndProcess();
    Audio_EndProcess();
    Wait_EndProgram();
    m_Active = false;
}

RESULT PauseAssets_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, PAUSE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

// Closes over gameplay and resumes it with the choice, as the real one.
static void M_PauseUpdate(void)
{
    CHECK(m_Pausing);
    if (m_PauseDone) {
        Scene_Notify(SCENE_EVENT_RESUME_GAME);
        Gameplay_ResumePause(m_PauseQuit);
    }
}

static RESULT M_PauseBegin(const SCENE from)
{
    CHECK(m_Active && !m_Pausing);
    m_Pausing = true;
    m_PauseDone = m_PauseQuit = false;
    M_PauseUpdate();
    return OK;
}

static void M_PauseEnd(const SCENE next)
{
    m_Pausing = false;
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_PauseBegin,
    .update = M_PauseUpdate,
    .end = M_PauseEnd,
};

void Gameplay_ClearStagePatterns(void)
{
}

RESULT Gameplay_AppendPatterns(const BFNT_PATTERN_BANK *const bank)
{
    return OK;
}

const BFNT_PATTERN_IMAGE *Gameplay_GetPatterns(void)
{
    return nullptr;
}
