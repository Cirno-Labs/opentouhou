#include "tests/th04/fakes/gameplay.h"

#include "tests/test.h"
#include "tests/th04/fakes/fonts.h"
#include "th04/audio.h"
#include "th04/saves.h"
#include "th04/scene.h"
#include "th04/scene_run.h"
#include "th04/scenes/pause.h"

static SESSION *m_Session;
static WAIT_CLOCK *m_Clock;
static INPUT_FRAME *m_Input;
static GAMEPLAY_EVENT m_Event;
static PAUSE_RESULT m_Pause;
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
    m_Session = nullptr;
    m_Clock = nullptr;
    m_Input = nullptr;
    m_Event = GAMEPLAY_RUNNING;
    m_Pause = PAUSE_WAIT;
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
    m_Session->options.rank = rank;
    if (sequence == END_SEQUENCE_EXTRA) {
        m_Session->stage = m_Session->resource_stage = STAGE_EXTRA;
        Session_PrepareExtra(m_Session);
    } else {
        Session_PrepareEnding(m_Session, sequence);
    }
    m_Event = GAMEPLAY_ENDING;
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

WAIT_CLOCK FakeGameplay_GetClock(void)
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
    m_Pause = quit ? PAUSE_QUIT : PAUSE_RESUME;
}

RESULT GameplayAssets_Load(
    VFS *files, const TEXT_FONT *const font, const ALLOCATOR *allocator,
    GAMEPLAY_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    FAIL_IF(m_FailLoad, "Synthetic gameplay load failure");
    CHECK(FakeFonts_IsLoaded());
    out->font = font;
    return OK;
}

RESULT Gameplay_Begin(
    const GAMEPLAY_ASSETS *assets, SESSION *const session,
    WAIT_CLOCK *const clock, INPUT_FRAME *const input)
{
    CHECK(!m_Active);
    CHECK_EQ_INT(session->program, PROGRAM_MAIN);
    CHECK(!clock->active);
    m_Session = session;
    m_Clock = clock;
    m_Input = input;
    m_Active = true;
    Wait_Begin(clock, 0);
    MUST(Audio_BeginProcess(PROGRAM_MAIN, &session->options));
    Saves_BeginProcess(PROGRAM_MAIN);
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
    case GAMEPLAY_GAME_OVER:
        Scene_Notify(SCENE_EVENT_OPEN_GAME_OVER);
        break;
    case GAMEPLAY_DIALOGUE_BEFORE_BOSS:
    case GAMEPLAY_DIALOGUE_AFTER_BOSS:
        Scene_Notify(SCENE_EVENT_OPEN_DIALOGUE);
        break;
    case GAMEPLAY_DIALOGUE_BAD_ENDING:
        Scene_Notify(SCENE_EVENT_OPEN_DIALOGUE_BAD);
        break;
    case GAMEPLAY_ENDING:
        Scene_Notify(SCENE_EVENT_OPEN_MAIN_END_FADE);
        break;
    case GAMEPLAY_RETURN_OPENING:
        Scene_Notify(SCENE_EVENT_RETURN_OPENING);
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
    m_Event = quit ? GAMEPLAY_RETURN_OPENING : GAMEPLAY_RUNNING;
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
        || m_Event == GAMEPLAY_DIALOGUE_BAD_ENDING);
    m_DialogueResumes++;
    m_DialogueInput = *m_Input;
    if (m_Event == GAMEPLAY_DIALOGUE_BAD_ENDING) {
        Session_PrepareEnding(m_Session, END_SEQUENCE_BAD);
        m_Event = GAMEPLAY_ENDING;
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
    CHECK_EQ_INT(m_Event, GAMEPLAY_GAME_OVER);
    m_GameOverResumes++;
    m_GameOverInput = *m_Input;
    m_Event = GAMEPLAY_RUNNING;
}

void Gameplay_End(void)
{
    CHECK(m_Active && !m_Pausing);
    CHECK(FakeFonts_IsLoaded());
    Saves_EndProcess();
    Audio_EndProcess();
    Wait_End(m_Clock);
    m_Active = false;
}

RESULT PauseAssets_Load(
    const TEXT_FONT *font, const ALLOCATOR *allocator, PAUSE_ASSETS *const out)
{
    memset(out, 0, sizeof(*out));
    return OK;
}

void Pause_Begin(
    const PAUSE_ASSETS *assets, WAIT_CLOCK *const clock,
    INPUT_FRAME *const input)
{
    CHECK(m_Active && !m_Pausing);
    CHECK(clock == m_Clock && input == m_Input);
    m_Pausing = true;
    m_Pause = PAUSE_WAIT;
}

PAUSE_RESULT Pause_Update(const INPUT_SAMPLE *sample)
{
    CHECK(m_Pausing);
    return m_Pause;
}

void Pause_End(void)
{
    CHECK(m_Pausing);
    m_Pausing = false;
}

// Closes over gameplay and resumes it with the choice, as the real one.
static void M_PauseUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    const PAUSE_RESULT result = Pause_Update(g_SceneRun.sample);
    if (result != PAUSE_WAIT) {
        Scene_Notify(SCENE_EVENT_DONE);
        Gameplay_ResumePause(result == PAUSE_QUIT);
    }
}

static RESULT M_PauseBegin(const SCENE from)
{
    Pause_Begin(nullptr, &g_SceneRun.clock, &g_SceneRun.input);
    M_PauseUpdate();
    return OK;
}

static void M_PauseEnd(const SCENE next)
{
    Pause_End();
}

const SCENE_STRATEGY g_ScenePause = {
    .begin = M_PauseBegin,
    .update = M_PauseUpdate,
    .end = M_PauseEnd,
};

void Gameplay_GetView(GAMEPLAY_VIEW *const out)
{
    memset(out, 0, sizeof(*out));
    out->active = m_Active;
}
