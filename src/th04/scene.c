#include "th04/scene.h"

#include "th04/scenes/congratulations.h"
#include "th04/scenes/cutscene.h"
#include "th04/scenes/dialogue.h"
#include "th04/scenes/ending.h"
#include "th04/scenes/game_over.h"
#include "th04/scenes/gameplay.h"
#include "th04/scenes/music_room.h"
#include "th04/scenes/opening.h"
#include "th04/scenes/pause.h"
#include "th04/scenes/registration.h"
#include "th04/scenes/scores.h"
#include "th04/scenes/selection.h"
#include "th04/scenes/staff_roll.h"
#include "th04/scenes/verdict.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_OPENING] = &g_SceneOpening,
    [SCENE_SELECTION] = &g_SceneSelection,
    [SCENE_SCORES] = &g_SceneScores,
    [SCENE_MUSIC] = &g_SceneMusicRoom,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_DIALOGUE] = &g_SceneDialogue,
    [SCENE_DIALOGUE_BAD] = &g_SceneDialogue,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_MAIN_END_FADE] = &g_SceneMainEndFade,
    [SCENE_MAINE] = &g_SceneMaine,
    [SCENE_REGISTRATION_DELAY] = &g_SceneRegistrationDelay,
    [SCENE_REGISTRATION] = &g_SceneRegistration,
    [SCENE_CUTSCENE] = &g_SceneCutscene,
    [SCENE_STAFF_ROLL] = &g_SceneStaffRoll,
    [SCENE_VERDICT] = &g_SceneVerdict,
    [SCENE_CONGRATULATIONS] = &g_SceneCongratulations,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_OPENING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECTION, .push = SCENE_SELECTION },
        { .on = SCENE_EVENT_OPEN_SCORES, .push = SCENE_SCORES },
        { .on = SCENE_EVENT_OPEN_MUSIC, .push = SCENE_MUSIC },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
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
        { .on = SCENE_EVENT_OPEN_MAINE, .switch_to = SCENE_MAINE },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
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
        { .on = SCENE_EVENT_RETURN_OPENING, .switch_to = SCENE_OPENING },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_CUTSCENE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_STAFF_ROLL, .switch_to = SCENE_STAFF_ROLL },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
    [SCENE_STAFF_ROLL] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_VERDICT, .switch_to = SCENE_VERDICT },
        { .on = SCENE_EVENT_SHUTDOWN, .switch_to = SCENE_QUIT }),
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
