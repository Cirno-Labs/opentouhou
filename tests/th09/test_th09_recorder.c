#include "replay/recorder.h"
#include "tests/test.h"
#include "tests/th09/fakes/gui_state.h"
#include "th09/buttons.h"
#include "th09/main.h"
#include "th09/scene.h"
#include "th09/session.h"

#include "core/base/memory.h"

int RecorderProgram_Main(int argc, char **argv);
static RECORDER_GAME m_Game;

int Recorder_Main(const RECORDER_GAME *const game, const int argc, char **argv)
{
    m_Game = *game;
    return 0;
}

static bool M_Tick(const void *const input)
{
    return true;
}

const GAME_DESC g_GameDesc = { .tick = M_Tick };

static RESULT M_Begin(const SCENE scene, const SCENE from)
{
    return OK;
}

TEST(decided_loss_counts_once_including_the_last_life)
{
    char *args[] = { "th09record" };
    CHECK_EQ_INT(RecorderProgram_Main(1, args), 0);
    const SCENE_EDGES edges[SCENE_COUNT] = {};
    const SCENE_FLOW flow = {
        .edges = edges,
        .first = SCENE_GAMEPLAY,
        .scene_count = SCENE_COUNT,
        .begin_scene = M_Begin,
    };
    Scene_Init(&flow, &g_HeapAllocator);
    CHECK_EQ_INT(Scene_Apply(), SCENE_APPLY_SWITCHED);
    SESSION state = {};
    state.run.playing = true;
    state.sides[SIDE_P1].lives = 2;
    Session_Restore(&state);
    const BUTTONS_SAMPLE input[2] = {};
    CHECK(m_Game.tick(input));
    fake_GuiState.round.decided = true;
    fake_GuiState.round.winner = SIDE_P2;
    CHECK(m_Game.tick(input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    CHECK(m_Game.tick(input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    state.sides[SIDE_P1].lives_lost = 1;
    Session_Restore(&state);
    CHECK(m_Game.tick(input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    fake_GuiState.round.decided = false;
    CHECK(m_Game.tick(input));
    state.sides[SIDE_P1].lives = 0;
    fake_GuiState.round.decided = true;
    Session_Restore(&state);
    CHECK(m_Game.tick(input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 2);
    state.sides[SIDE_P1].score.value = 100;
    state.rank.clock_frames = 10;
    Session_Restore(&state);
    const RECORDER_SCORE damage = m_Game.sample().score;
    state.sides[SIDE_P1].score.value = 0;
    state.rank.clock_frames = 100;
    Session_Restore(&state);
    CHECK(RecorderScore_Compare(damage, m_Game.sample().score) > 0);
}
