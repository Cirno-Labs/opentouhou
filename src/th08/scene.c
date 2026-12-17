#include "th08/scene.h"

#include "th08/ascii.h"
#include "th08/buttons.h"
#include "th08/loading.h"
#include "th08/scenes/bonus.h"
#include "th08/scenes/ending.h"
#include "th08/scenes/game_over.h"
#include "th08/scenes/gameplay.h"
#include "th08/scenes/music_room.h"
#include "th08/scenes/options.h"
#include "th08/scenes/pause.h"
#include "th08/scenes/scores.h"
#include "th08/scenes/select.h"
#include "th08/scenes/spell_select.h"
#include "th08/scenes/title.h"
#include "th08/screen_effect.h"
#include "th08/session.h"

#include "core/base/log.h"
#include "stg/chain.h"

static const SCENE_STRATEGY *const m_Scenes[SCENE_COUNT] = {
    [SCENE_TITLE] = &g_SceneTitle,
    [SCENE_GAMEPLAY] = &g_SceneGameplay,
    [SCENE_SCORE_BROWSE] = &g_SceneScoreBrowse,
    [SCENE_SCORE_ENTRY] = &g_SceneScoreEntry,
    [SCENE_MUSIC_ROOM] = &g_SceneMusicRoom,
    [SCENE_ENDING] = &g_SceneEnding,
    [SCENE_PAUSE] = &g_ScenePause,
    [SCENE_GAME_OVER] = &g_SceneGameOver,
    [SCENE_BONUS] = &g_SceneBonus,
    [SCENE_OPTIONS] = &g_SceneOptions,
    [SCENE_SELECT] = &g_SceneSelect,
    [SCENE_SPELL_SELECT] = &g_SceneSpellSelect,
};

static const SCENE_EDGES m_Edges[SCENE_COUNT] = {
    [SCENE_TITLE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_OPEN_SELECT, .push = SCENE_SELECT },
        { .on = SCENE_EVENT_OPEN_SPELL_SELECT, .push = SCENE_SPELL_SELECT },
        { .on = SCENE_EVENT_OPEN_OPTIONS, .push = SCENE_OPTIONS },
        { .on = SCENE_EVENT_START, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_OPEN_SCORES, .switch_to = SCENE_SCORE_BROWSE },
        { .on = SCENE_EVENT_OPEN_MUSIC_ROOM, .switch_to = SCENE_MUSIC_ROOM },
        { .on = SCENE_EVENT_OPEN_ENDING, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true },
        { .on = SCENE_EVENT_RESET, .switch_to = SCENE_RESET }),
    [SCENE_GAMEPLAY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_PAUSE, .push = SCENE_PAUSE },
        { .on = SCENE_EVENT_STAGE_CLEAR, .push = SCENE_BONUS },
        { .on = SCENE_EVENT_OUT_OF_LIVES, .push = SCENE_GAME_OVER },
        { .on = SCENE_EVENT_NEXT_STAGE, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_RETRY, .switch_to = SCENE_GAMEPLAY },
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_GAME_CLEAR, .switch_to = SCENE_ENDING },
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_ABORT_GAME, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_REPLAY_END, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_SCORE_BROWSE] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_SCORE_ENTRY] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_MUSIC_ROOM] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_ENDING] = SCENE_EDGES_OF(
        { .on = SCENE_EVENT_DONE, .switch_to = SCENE_TITLE },
        { .on = SCENE_EVENT_ENTER_SCORE, .switch_to = SCENE_SCORE_ENTRY },
        { .on = SCENE_EVENT_SHUTDOWN, .pop = true }),
    [SCENE_PAUSE] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_RESUME_GAME, .pop = true }),
    [SCENE_OPTIONS] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SELECT] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_SPELL_SELECT] =
        SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
    [SCENE_GAME_OVER] = SCENE_EDGES_OF({ .on = SCENE_EVENT_DONE, .pop = true }),
};

static CHAIN_ELEM m_Elem;

// Reports failure for a scene that is not ported yet, which leaves the game
// in no scene and quits.
static RESULT M_BeginScene(const SCENE scene, const SCENE from)
{
    FAIL_IF(m_Scenes[scene] == nullptr, "scene %d is not ported", scene);
    return SceneStrategy_Begin(m_Scenes[scene], from);
}

// The calcs that the original's load of the title takes, each reading
// the buttons. The count depends on the machine: on the one the th08
// cases come from it is 83 to 115, which leave a held button on the same
// repeat phase.
#define M_TITLE_LOAD_CALCS 83

// The calcs that the original's load took before this calc, as
// Scene_SetLoadCalcs set them, or -1.
static int32_t m_LoadCalcs = -1;

// Holds the event that Scene_NotifyOnOk sends on a press in the next calc.
static bool m_OnOk;
static SCENE_EVENT m_OnOkEvent;

// Steps the loading sprites. Merges the buttons of a dropped calc into the
// next one. Opens the continue menu at the start of the calc after a death
// sets the flag, and sends a Scene_NotifyOnOk event on its press, read
// anew: the original's load clears the buttons, so a held one counts. The
// notify does nothing while the menu is open. Then applies the switch that
// the last calc asked for, which clears the buttons but for the stage
// clear's, which runs in the stage's calcs. A switch to gameplay reads them
// again: the original loads the stage on a thread in a calc of its own, and
// the stage's first calc reads the buttons anew. A switch
// to the title reads them on every calc that the original's load of the title
// takes, so a held button comes back held and repeating. A switch after a
// counted load also steps the loading sprites in each of its calcs. The calcs
// of a load step the demo icon's fade and the interface's frame counter with
// or without a switch: a run that meets the original only on the frames it
// compares hears of a load late. Last, counts down the screen effects' hold,
// as the end of each of the original's calcs does.
static CHAIN_STATUS M_Calc(void *const arg)
{
    const int32_t load_calcs = m_LoadCalcs;
    m_LoadCalcs = -1;
    Loading_Step();
    if (!g_Gameplay->calc_dropped) {
        Buttons_Update();
    } else {
        Buttons_Merge();
    }
    if (g_Session->run.out_of_lives) {
        Scene_Notify(SCENE_EVENT_OUT_OF_LIVES);
    }
    if (m_OnOk) {
        m_OnOk = false;
        Buttons_Load(1);
        if (Buttons_IsPressed(BUTTONS_MASK_ok)) {
            Scene_Notify(m_OnOkEvent);
        }
    }
    switch (Scene_Apply()) {
    case SCENE_APPLY_NOTHING:
        break;
    case SCENE_APPLY_SWITCHED:
        if (Scene_IsOpen(SCENE_BONUS)) {
            // The buttons go on.
        } else if (Scene_IsOpen(SCENE_GAMEPLAY)) {
            Buttons_Load(1);
        } else if (Scene_IsOpen(SCENE_TITLE)) {
            Buttons_Load(load_calcs >= 0 ? load_calcs : M_TITLE_LOAD_CALCS);
        } else {
            Buttons_Clear();
        }
        if (load_calcs > 0) {
            Loading_RunLoadCalcs(load_calcs);
        }
        break;
    case SCENE_APPLY_QUIT:
        return CHAIN_QUIT;
    case SCENE_APPLY_RESET:
        return CHAIN_RESET;
    }
    if (load_calcs > 0) {
        Ascii_RunLoadCalcs(load_calcs);
    }
    ScreenEffect_CountFrame();
    return CHAIN_CONTINUE;
}

void Scene_SetLoadCalcs(const int32_t calcs)
{
    m_LoadCalcs = calcs;
}

void Scene_NotifyOnOk(const SCENE_EVENT event)
{
    m_OnOk = true;
    m_OnOkEvent = event;
}

const SCENE_FLOW g_SceneFlow = {
    .edges = m_Edges,
    .scene_count = SCENE_COUNT,
    .first = SCENE_TITLE,
    .begin_scene = M_BeginScene,
    .end_scene = SceneStrategy_End,
};

RESULT Scene_Register(void)
{
    MUST(SceneStrategy_InitAll(m_Scenes, SCENE_COUNT));
    Scene_Init(&g_SceneFlow, &g_HeapAllocator);
    m_OnOk = false;
    Chain_InitElem(&m_Elem, M_Calc, nullptr);
    return Chain_AddCalc(&m_Elem, 0);
}
