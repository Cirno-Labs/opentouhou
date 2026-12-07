#include "th04/scene.h"

#include "th04/assets/state.h"
#include "th04/audio.h"
#include "th04/display/text.h"
#include "th04/display/video.h"
#include "th04/gameplay.h"
#include "th04/saves.h"
#include "th04/scenes/congratulations.h"
#include "th04/scenes/cutscene.h"
#include "th04/scenes/dialogue.h"
#include "th04/scenes/game_over.h"
#include "th04/scenes/music_room.h"
#include "th04/scenes/opening.h"
#include "th04/scenes/pause.h"
#include "th04/scenes/registration.h"
#include "th04/scenes/scores.h"
#include "th04/scenes/selection.h"
#include "th04/scenes/staff_roll.h"
#include "th04/scenes/verdict.h"

SCENE_RUN g_SceneRun;

static bool M_Check(const RESULT result)
{
    if (!IS_OK(g_SceneRun.result)) {
        Result_Ignore(result);
        return false;
    }
    g_SceneRun.result = result;
    return IS_OK(result);
}

// Each original executable has fresh key_det/shiftkey BSS. Pushed calls
// share this latch; only a process replacement clears it before startup.
static void M_ClearInput(void)
{
    g_SceneRun.input.actions = 0;
    g_SceneRun.input.focus = false;
}

static void M_ClearVideo(void)
{
    Video_ScrollUp(0);
    for (int page = 1; page >= 0; page--) {
        Video_AccessPage((uint8_t)page);
        Video_Clear();
    }
    Video_ShowPage(0);
}

static void M_EndMain(void)
{
    Dialogue_End();
    g_SceneRun.dialogue_started = false;
    Gameplay_End();
    g_SceneRun.gameplay_started = false;
}

static void M_OpeningUpdate(void)
{
    if (IS_OK(g_SceneRun.result)) {
        M_Check(Opening_Update(g_SceneRun.sample));
    }
}

static RESULT M_OpeningBegin(const SCENE from)
{
    M_ClearInput();
    if (from != SCENE_NONE) {
        if (g_SceneRun.gameplay_started) {
            M_EndMain();
            Session_ReturnToOpening(
                &g_SceneRun.session, &g_SceneRun.statistics);
        } else {
            Saves_EndProcess();
            Audio_EndProcess();
            g_SceneRun.ending_started = false;
            Session_EndEnding(&g_SceneRun.session);
        }
        M_ClearVideo();
        if (from != SCENE_GAMEPLAY) {
            Text_Clear(0);
        }
        Palette_Init();
        Palette_Show();
        Wait_Begin(&g_SceneRun.clock, 0);
    }
    g_SceneRun.opening_started = true;
    if (!M_Check(Opening_Begin(
            &g_Assets->opening, &g_SceneRun.session, &g_SceneRun.clock,
            &g_SceneRun.input))) {
        return OK;
    }
    MusicRoom_BeginProcess();
    g_SceneRun.music_process_started = true;
    if (g_SceneRun.sample != nullptr) {
        M_OpeningUpdate();
    }
    return OK;
}

static void M_OpeningEnd(const SCENE next)
{
    MusicRoom_EndProcess();
    g_SceneRun.music_process_started = false;
    if (next == SCENE_GAMEPLAY && !g_SceneRun.session.demo_prepared) {
        Audio_FadeSong(10);
    }
    Opening_End();
    g_SceneRun.opening_started = false;
    Wait_End(&g_SceneRun.clock);
}

static void M_SelectionUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    const SELECTION_EVENTS result = Selection_Update(g_SceneRun.sample);
    if (result.complete) {
        if (result.cancelled) {
            Scene_Notify(SCENE_EVENT_DONE);
            Opening_Return();
        } else {
            Scene_Notify(SCENE_EVENT_START);
        }
    }
}

static RESULT M_SelectionBegin(const SCENE from)
{
    Selection_Begin(
        &g_Assets->selection, &g_Assets->opening.menu.picture,
        &g_SceneRun.session, &g_SceneRun.clock, &g_SceneRun.input,
        g_HighScores->cleared);
    M_SelectionUpdate();
    return OK;
}

static void M_SelectionEnd(const SCENE next)
{
    Selection_End();
}

static void M_ScoresUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    bool complete;
    if (M_Check(Scores_Update(g_SceneRun.sample, &complete)) && complete) {
        Scene_Notify(SCENE_EVENT_DONE);
        Opening_Return();
    }
}

static RESULT M_ScoresBegin(const SCENE from)
{
    Scores_Begin(
        &g_Assets->scores, &g_Assets->opening.title.background,
        g_Assets->opening.gaiji, &g_Assets->opening.score_numerals,
        &g_Assets->opening.score_labels,
        (uint8_t)g_SceneRun.session.options.rank, &g_SceneRun.clock,
        &g_SceneRun.input);
    M_ScoresUpdate();
    return OK;
}

static void M_ScoresEnd(const SCENE next)
{
    Scores_End();
}

static void M_MusicUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    bool complete;
    if (M_Check(MusicRoom_Update(g_SceneRun.sample, &complete)) && complete) {
        Scene_Notify(SCENE_EVENT_DONE);
        Opening_Return();
    }
}

static RESULT M_MusicBegin(const SCENE from)
{
    MusicRoom_Begin(&g_Assets->music, &g_SceneRun.clock, &g_SceneRun.input);
    M_MusicUpdate();
    return OK;
}

static void M_MusicEnd(const SCENE next)
{
    MusicRoom_End();
}

static void M_GameplayUpdate(void)
{
    if (IS_OK(g_SceneRun.result)) {
        M_Check(Gameplay_Update(g_SceneRun.sample));
    }
}

static RESULT M_GameplayBegin(const SCENE from)
{
    M_ClearInput();
    SESSION *const session = &g_SceneRun.session;
    if (session->demo_prepared) {
        Session_BeginDemo(session);
    } else if (session->stage == STAGE_EXTRA) {
        Session_BeginExtra(session, session->character, session->shot);
    } else {
        Session_BeginNormal(session, session->character, session->shot);
    }
    g_SceneRun.gameplay_started = true;
    if (!M_Check(Gameplay_Begin(
            &g_Assets->gameplay, session, &g_SceneRun.clock,
            &g_SceneRun.input))) {
        return OK;
    }
    Dialogue_Begin(&g_Assets->dialogue, &g_SceneRun.clock, &g_SceneRun.input);
    g_SceneRun.dialogue_started = true;
    M_GameplayUpdate();
    return OK;
}

static void M_GameplayEnd(const SCENE next)
{
    Gameplay_GetStatistics(&g_SceneRun.statistics);
}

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
    Pause_Begin(&g_Assets->pause, &g_SceneRun.clock, &g_SceneRun.input);
    M_PauseUpdate();
    return OK;
}

static void M_PauseEnd(const SCENE next)
{
    Pause_End();
}

static void M_DialogueUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    bool complete;
    if (M_Check(Dialogue_Update(g_SceneRun.sample, &complete)) && complete) {
        Scene_Notify(SCENE_EVENT_DONE);
        Gameplay_ResumeDialogue();
    }
}

static RESULT M_DialogueBegin(const SCENE from)
{
    const SESSION *const session = &g_SceneRun.session;
    Dialogue_Start(
        Scene_GetTop() == SCENE_DIALOGUE_BAD
            ? g_Assets->dialogue.bad[session->character]
            : g_Assets->dialogue.stage[session->character][session->stage]);
    M_DialogueUpdate();
    return OK;
}

static void M_GameOverUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    GAME_OVER_RESULT result;
    if (!M_Check(GameOver_Update(g_SceneRun.sample, &result))) {
        return;
    }
    if (result == GAME_OVER_CONTINUE) {
        Scene_Notify(SCENE_EVENT_DONE);
        Gameplay_ResumeGameOver();
    } else if (result == GAME_OVER_BAD_ENDING) {
        Session_PrepareEnding(&g_SceneRun.session, END_SEQUENCE_BAD);
        Scene_Notify(SCENE_EVENT_OPEN_MAIN_END_FADE);
    } else if (result == GAME_OVER_SCORE) {
        Scene_Notify(SCENE_EVENT_OPEN_MAINE);
    }
}

static RESULT M_GameOverBegin(const SCENE from)
{
    g_SceneRun.game_over_started = true;
    GameOver_Begin(
        &g_Assets->game_over, &g_SceneRun.session, &g_SceneRun.clock,
        &g_SceneRun.input);
    M_GameOverUpdate();
    return OK;
}

static void M_GameOverEnd(const SCENE next)
{
    GameOver_End();
    g_SceneRun.game_over_started = false;
}

static void M_MainFadeUpdate(void)
{
    if (Palette_UpdateFade(&g_SceneRun.main_fade, &g_SceneRun.clock)) {
        Scene_Notify(SCENE_EVENT_OPEN_MAINE);
    }
}

static RESULT M_MainFadeBegin(const SCENE from)
{
    Audio_FadeSong(4);
    Palette_BeginFade(
        &g_SceneRun.main_fade, &g_SceneRun.clock, PALETTE_BLACK_OUT, 16);
    M_MainFadeUpdate();
    return OK;
}

static RESULT M_MaineBegin(const SCENE from)
{
    M_EndMain();
    M_ClearInput();
    M_ClearVideo();
    Text_Clear(0);
    Session_EndGameplay(
        &g_SceneRun.session, &g_SceneRun.statistics,
        g_SceneRun.session.end_sequence);
    Palette_Init();
    Wait_Begin(&g_SceneRun.clock, 0);
    Text_SetFont(&g_Assets->font, g_Assets->opening.gaiji);
    if (!M_Check(
            Audio_BeginProcess(PROGRAM_ENDING, &g_SceneRun.session.options))) {
        return OK;
    }
    Saves_BeginProcess(PROGRAM_ENDING);
    g_SceneRun.ending_started = true;
    const END_SEQUENCE sequence = g_SceneRun.session.end_sequence;
    Scene_Notify(
        sequence == END_SEQUENCE_SCORE || sequence == END_SEQUENCE_EXTRA
            ? SCENE_EVENT_OPEN_REGISTRATION_DELAY
            : SCENE_EVENT_OPEN_CUTSCENE);
    return OK;
}

static void M_RegistrationDelayUpdate(void)
{
    if (Wait_IsReady(&g_SceneRun.registration_wait, &g_SceneRun.clock)) {
        Scene_Notify(SCENE_EVENT_OPEN_REGISTRATION);
    }
}

static RESULT M_RegistrationDelayBegin(const SCENE from)
{
    Wait_Delay(&g_SceneRun.registration_wait, &g_SceneRun.clock, 100);
    return OK;
}

static void M_RegistrationUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    bool complete;
    if (!M_Check(Registration_Update(g_SceneRun.sample, &complete))
        || !complete) {
        return;
    }
    const END_SEQUENCE sequence = g_SceneRun.session.end_sequence;
    if (sequence == END_SEQUENCE_EXTRA) {
        Palette_SetTone(0);
        Scene_Notify(SCENE_EVENT_OPEN_CONGRATULATIONS);
    } else if (sequence == END_SEQUENCE_SCORE) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    } else {
        Audio_FadeSong(4);
        Scene_Notify(SCENE_EVENT_RETURN_OPENING);
    }
}

static RESULT M_RegistrationBegin(const SCENE from)
{
    Registration_Begin(
        &g_Assets->registration, &g_SceneRun.session, g_Assets->opening.gaiji,
        &g_SceneRun.clock, &g_SceneRun.input);
    M_RegistrationUpdate();
    return OK;
}

static void M_RegistrationEnd(const SCENE next)
{
    Registration_End();
}

static void M_CutsceneUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    bool complete;
    if (M_Check(Cutscene_Update(g_SceneRun.sample, &complete)) && complete) {
        Scene_Notify(SCENE_EVENT_OPEN_STAFF_ROLL);
    }
}

static RESULT M_CutsceneBegin(const SCENE from)
{
    Cutscene_Begin(
        &g_Assets->cutscene, &g_SceneRun.session, g_Assets->opening.gaiji,
        &g_SceneRun.clock, &g_SceneRun.input);
    M_CutsceneUpdate();
    return OK;
}

static void M_CutsceneEnd(const SCENE next)
{
    Cutscene_End();
}

static void M_StaffRollUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)) {
        return;
    }
    bool complete;
    if (M_Check(StaffRoll_Update(&complete)) && complete) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    }
}

static RESULT M_StaffRollBegin(const SCENE from)
{
    StaffRoll_Begin(&g_Assets->staff_roll, &g_SceneRun.clock);
    M_StaffRollUpdate();
    return OK;
}

static void M_StaffRollEnd(const SCENE next)
{
    StaffRoll_End();
}

static void M_VerdictUpdate(void)
{
    if (!IS_OK(g_SceneRun.result) || !Verdict_Update(g_SceneRun.sample)) {
        return;
    }
    const SESSION *const session = &g_SceneRun.session;
    if (session->end_sequence == END_SEQUENCE_GOOD
        || (session->end_sequence == END_SEQUENCE_BAD
            && session->options.rank == 0)) {
        Scene_Notify(SCENE_EVENT_OPEN_CONGRATULATIONS);
    } else {
        Audio_FadeSong(4);
        Scene_Notify(
            session->end_sequence == END_SEQUENCE_BAD
                ? SCENE_EVENT_OPEN_REGISTRATION_DELAY
                : SCENE_EVENT_RETURN_OPENING);
    }
}

static RESULT M_VerdictBegin(const SCENE from)
{
    Verdict_Begin(
        &g_Assets->verdict, &g_SceneRun.session, g_Assets->opening.gaiji,
        &g_SceneRun.clock, &g_SceneRun.input);
    M_VerdictUpdate();
    return OK;
}

static void M_VerdictEnd(const SCENE next)
{
    Verdict_End();
}

static void M_CongratulationsUpdate(void)
{
    if (!IS_OK(g_SceneRun.result)
        || !Congratulations_Update(g_SceneRun.sample)) {
        return;
    }
    if (g_SceneRun.session.end_sequence == END_SEQUENCE_EXTRA) {
        Scene_Notify(SCENE_EVENT_OPEN_VERDICT);
    } else {
        Audio_FadeSong(4);
        Scene_Notify(SCENE_EVENT_OPEN_REGISTRATION_DELAY);
    }
}

static RESULT M_CongratulationsBegin(const SCENE from)
{
    Congratulations_Begin(
        &g_Assets->congratulations, &g_SceneRun.session, &g_SceneRun.clock,
        &g_SceneRun.input);
    M_CongratulationsUpdate();
    return OK;
}

static void M_CongratulationsEnd(const SCENE next)
{
    Congratulations_End();
}

static const SCENE_STRATEGY m_Opening = {
    .begin = M_OpeningBegin,
    .update = M_OpeningUpdate,
    .end = M_OpeningEnd,
};

static const SCENE_STRATEGY m_Selection = {
    .begin = M_SelectionBegin,
    .update = M_SelectionUpdate,
    .end = M_SelectionEnd,
};

static const SCENE_STRATEGY m_Scores = {
    .begin = M_ScoresBegin,
    .update = M_ScoresUpdate,
    .end = M_ScoresEnd,
};

static const SCENE_STRATEGY m_Music = {
    .begin = M_MusicBegin,
    .update = M_MusicUpdate,
    .end = M_MusicEnd,
};

static const SCENE_STRATEGY m_Gameplay = {
    .begin = M_GameplayBegin,
    .update = M_GameplayUpdate,
    .end = M_GameplayEnd,
};

static const SCENE_STRATEGY m_Pause = {
    .begin = M_PauseBegin,
    .update = M_PauseUpdate,
    .end = M_PauseEnd,
};

static const SCENE_STRATEGY m_Dialogue = {
    .begin = M_DialogueBegin,
    .update = M_DialogueUpdate,
};

static const SCENE_STRATEGY m_GameOver = {
    .begin = M_GameOverBegin,
    .update = M_GameOverUpdate,
    .end = M_GameOverEnd,
};

static const SCENE_STRATEGY m_MainFade = {
    .begin = M_MainFadeBegin,
    .update = M_MainFadeUpdate,
};

static const SCENE_STRATEGY m_Maine = { .begin = M_MaineBegin };
static const SCENE_STRATEGY m_RegistrationDelay = {
    .begin = M_RegistrationDelayBegin,
    .update = M_RegistrationDelayUpdate,
};

static const SCENE_STRATEGY m_Registration = {
    .begin = M_RegistrationBegin,
    .update = M_RegistrationUpdate,
    .end = M_RegistrationEnd,
};

static const SCENE_STRATEGY m_Cutscene = {
    .begin = M_CutsceneBegin,
    .update = M_CutsceneUpdate,
    .end = M_CutsceneEnd,
};

static const SCENE_STRATEGY m_StaffRoll = {
    .begin = M_StaffRollBegin,
    .update = M_StaffRollUpdate,
    .end = M_StaffRollEnd,
};

static const SCENE_STRATEGY m_Verdict = {
    .begin = M_VerdictBegin,
    .update = M_VerdictUpdate,
    .end = M_VerdictEnd,
};

static const SCENE_STRATEGY m_Congratulations = {
    .begin = M_CongratulationsBegin,
    .update = M_CongratulationsUpdate,
    .end = M_CongratulationsEnd,
};

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_OPENING] = &m_Opening,
    [SCENE_SELECTION] = &m_Selection,
    [SCENE_SCORES] = &m_Scores,
    [SCENE_MUSIC] = &m_Music,
    [SCENE_GAMEPLAY] = &m_Gameplay,
    [SCENE_PAUSE] = &m_Pause,
    [SCENE_DIALOGUE] = &m_Dialogue,
    [SCENE_DIALOGUE_BAD] = &m_Dialogue,
    [SCENE_GAME_OVER] = &m_GameOver,
    [SCENE_MAIN_END_FADE] = &m_MainFade,
    [SCENE_MAINE] = &m_Maine,
    [SCENE_REGISTRATION_DELAY] = &m_RegistrationDelay,
    [SCENE_REGISTRATION] = &m_Registration,
    [SCENE_CUTSCENE] = &m_Cutscene,
    [SCENE_STAFF_ROLL] = &m_StaffRoll,
    [SCENE_VERDICT] = &m_Verdict,
    [SCENE_CONGRATULATIONS] = &m_Congratulations,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_OPENING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECTION, .push = SCENE_SELECTION },
        { .on = SCENE_EVENT_OPEN_SCORES, .push = SCENE_SCORES },
        { .on = SCENE_EVENT_OPEN_MUSIC, .push = SCENE_MUSIC },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_SELECTION] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SCORES] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_MUSIC] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_OPEN_DIALOGUE, .push = SCENE_DIALOGUE },
        { .on = SCENE_EVENT_OPEN_DIALOGUE_BAD, .push = SCENE_DIALOGUE_BAD },
        { .on = SCENE_EVENT_OPEN_GAME_OVER, .push = SCENE_GAME_OVER },
        { .on = SCENE_EVENT_OPEN_MAIN_END_FADE, .push = SCENE_MAIN_END_FADE },
        { .on = SCENE_EVENT_RETURN_OPENING, .switch_to = SCENE_OPENING },
        { .on = SCENE_EVENT_OPEN_MAINE, .switch_to = SCENE_MAINE }),
    [SCENE_PAUSE] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_DIALOGUE] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_DIALOGUE_BAD] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAME_OVER] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .pop = true },
        { .on = SCENE_EVENT_OPEN_MAIN_END_FADE, .push = SCENE_MAIN_END_FADE }),
    [SCENE_MAINE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_CUTSCENE, .switch_to = SCENE_CUTSCENE },
        {
            .on = SCENE_EVENT_OPEN_REGISTRATION_DELAY,
            .switch_to = SCENE_REGISTRATION_DELAY,
        }),
    [SCENE_REGISTRATION_DELAY] = SCENE_EDGES_OF(
        {
            .on = SCENE_EVENT_OPEN_REGISTRATION,
            .switch_to = SCENE_REGISTRATION,
        }),
    [SCENE_REGISTRATION] = SCENE_EDGES_OF(
        {
            .on = SCENE_EVENT_OPEN_CONGRATULATIONS,
            .switch_to = SCENE_CONGRATULATIONS,
        },
        { .on = SCENE_EVENT_OPEN_VERDICT, .switch_to = SCENE_VERDICT },
        { .on = SCENE_EVENT_RETURN_OPENING, .switch_to = SCENE_OPENING }),
    [SCENE_CUTSCENE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_STAFF_ROLL, .switch_to = SCENE_STAFF_ROLL }),
    [SCENE_STAFF_ROLL] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_VERDICT, .switch_to = SCENE_VERDICT }),
    [SCENE_VERDICT] = SCENE_EDGES_OF(
        {
            .on = SCENE_EVENT_OPEN_CONGRATULATIONS,
            .switch_to = SCENE_CONGRATULATIONS,
        },
        {
            .on = SCENE_EVENT_OPEN_REGISTRATION_DELAY,
            .switch_to = SCENE_REGISTRATION_DELAY,
        },
        { .on = SCENE_EVENT_RETURN_OPENING, .switch_to = SCENE_OPENING }),
    [SCENE_CONGRATULATIONS] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_VERDICT, .switch_to = SCENE_VERDICT },
        {
            .on = SCENE_EVENT_OPEN_REGISTRATION_DELAY,
            .switch_to = SCENE_REGISTRATION_DELAY,
        }),
};

static SCENE_ENTER m_Enter;

static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    if (m_Enter != nullptr) {
        m_Enter(from);
    }
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

static SCENE_FLOW m_Flow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

RESULT Scene_Register(const SCENE first, const SCENE_ENTER enter)
{
    m_Enter = enter;
    m_Flow.first = first;
    MUST(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT));
    Scene_Init(&m_Flow, &g_HeapAllocator);
    return Scene_Apply() != SCENE_APPLY_QUIT
        ? OK
        : FAIL("the first scene failed to begin");
}

bool Scene_Update(void)
{
    SceneStrategy_Update(true);
    return Scene_Apply() != SCENE_APPLY_QUIT;
}

SCENE Scene_Get(void)
{
    return g_SceneStack->depth == 0 ? SCENE_NONE : g_SceneStack->scenes[0];
}

SCENE Scene_GetTop(void)
{
    const int32_t depth = g_SceneStack->depth;
    return depth == 0 ? SCENE_NONE : g_SceneStack->scenes[depth - 1];
}
