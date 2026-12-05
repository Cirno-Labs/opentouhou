// Implements th07/scenes/gameplay.h without the stage: begins and ends as
// the scene does, keeps the start of the run in fake_Gameplay.start,
// counts begins and ends there with run.stage_cleared and run.retried at
// each, and shows fake_Gameplay.state through g_Gameplay.
#include "th07/scenes/gameplay.h"

#include "tests/th07/fakes/fake.h"
#include "th07/ascii.h"
#include "th07/progress.h"
#include "th07/replay.h"
#include "th07/scenes/game_over.h"
#include "th07/scenes/pause.h"
#include "th07/session.h"

#include "core/base/assert.h"

#include <string.h>

FAKE_GAMEPLAY fake_Gameplay;

const GAMEPLAY *const g_Gameplay = &fake_Gameplay.state;

static RESULT M_Begin(const SCENE from)
{
    if (g_SceneStack->payload != nullptr) {
        ASSERT(g_SceneStack->payload_size == sizeof(SCENE_EVENT_START_ARGS));
        memcpy(
            &fake_Gameplay.start, g_SceneStack->payload,
            sizeof(SCENE_EVENT_START_ARGS));
        Session_SetReplay(fake_Gameplay.start.kind != SCENE_EVENT_START_GAME);
        Session_SetDemo(fake_Gameplay.start.kind == SCENE_EVENT_START_DEMO);
    }
    const SCENE_EVENT event = g_SceneStack->event;
    if (event != SCENE_EVENT_NEXT_STAGE && event != SCENE_EVENT_RETRY) {
        Session_SetStageCleared(false);
        Session_SetRetried(false);
    }
    Pause_Reset();
    GameOver_Reset();
    fake_Gameplay.register_count++;
    fake_Gameplay.register_next_stage = g_Session->run.stage_cleared;
    fake_Gameplay.register_retry = g_Session->run.retried;
    if (fake_Gameplay.on_register != nullptr) {
        MUST(fake_Gameplay.on_register());
    }
    Ascii_Reset();
    return OK;
}

static void M_End(const SCENE to)
{
    const SCENE_EVENT event = g_SceneStack->event;
    Session_SetStageCleared(event == SCENE_EVENT_NEXT_STAGE);
    Session_SetRetried(event == SCENE_EVENT_RETRY);
    if (to == SCENE_ENDING) {
        Progress_CountClear();
    }
    fake_Gameplay.remove_count++;
    fake_Gameplay.remove_next_stage = g_Session->run.stage_cleared;
    Ascii_Reset();
    if (g_Session->run.retried) {
        if (!g_Session->run.in_practice
            && g_Session->run.difficulty < DIFFICULTY_EXTRA) {
            Session_SetStage(0);
        } else {
            Session_SetStage(g_Session->run.stage - 1);
        }
    }
    if (to == SCENE_TITLE || event == SCENE_EVENT_RETRY) {
        Replay_Discard();
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .end = M_End,
};
