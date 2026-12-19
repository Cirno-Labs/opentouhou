#include "replay/recorder.h"
#include "tests/test.h"
#include "tests/th07/fakes/fake.h"
#include "th07/buttons.h"
#include "th07/main.h"
#include "th07/scene.h"
#include "th07/session.h"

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

TEST(pending_death_is_counted_once_before_the_later_resource_debit)
{
    char *args[] = { "th07record" };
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
    state.player.lives = 2;
    state.player.bombs = 1;
    state.run.playing = true;
    Session_Restore(&state);
    fake_PlayerState.state.value = PLAYER_DYING;
    fake_PlayerState.state.bomb_window = 3;
    const BUTTONS_SAMPLE input = {};
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 0);
    state.player.bombs = 0;
    Session_Restore(&state);
    fake_PlayerState.border_state = PLAYER_BORDER_RUNNING;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 0);
    fake_PlayerState.border_state = PLAYER_BORDER_NONE;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    state.stats.deaths = 1;
    Session_Restore(&state);
    fake_PlayerState.state.bomb_window = 0;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    fake_PlayerState.state.value = PLAYER_RESPAWNING;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    state.player.lives = 1;
    Session_Restore(&state);
    fake_PlayerState.state.value = PLAYER_INVULNERABLE;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    // A new game resets its own deaths; it is not a counter wrap.
    state.stats.deaths = 0;
    state.player.lives = 2;
    Session_Restore(&state);
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    fake_PlayerState.state.value = PLAYER_DYING;
    CHECK(m_Game.tick(&input));
    CHECK_EQ_INT(m_Game.sample().setbacks, 2);
}
