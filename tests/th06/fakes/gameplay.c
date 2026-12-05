// Implements th06/scenes/gameplay.h without the stage: begins and ends as
// the scene does, keeps the start of the run in fake_Gameplay.start, and
// counts begins and ends there with run.stage_cleared at each.
#include "th06/scenes/gameplay.h"

#include "tests/th06/fakes/fake.h"
#include "th06/ascii.h"
#include "th06/replay.h"
#include "th06/session.h"

#include "core/base/assert.h"

#include <string.h>

FAKE_GAMEPLAY fake_Gameplay;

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
    Session_SetStageCleared(g_SceneStack->event == SCENE_EVENT_NEXT_STAGE);
    fake_Gameplay.register_count++;
    fake_Gameplay.register_next_stage = g_Session->run.stage_cleared;
    if (fake_Gameplay.on_register != nullptr) {
        MUST(fake_Gameplay.on_register());
    }
    Ascii_Reset();
    return OK;
}

static void M_End(const SCENE to)
{
    Session_SetStageCleared(g_SceneStack->event == SCENE_EVENT_NEXT_STAGE);
    fake_Gameplay.remove_count++;
    fake_Gameplay.remove_next_stage = g_Session->run.stage_cleared;
    Ascii_Reset();
    if (to == SCENE_TITLE) {
        Replay_Discard();
    }
}

const SCENE_STRATEGY g_SceneGameplay = {
    .begin = M_Begin,
    .end = M_End,
};
