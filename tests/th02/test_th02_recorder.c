#include "replay/recorder.h"
#include "tests/test.h"
#include "tests/th02/fakes/fake.h"
#include "tests/th02/fakes/player.h"
#include "tests/th02/fakes/scene.h"
#include "th02/session.h"

int RecorderProgram_Main(int argc, char **argv);
static RECORDER_GAME m_Game;

int Recorder_Main(const RECORDER_GAME *const game, const int argc, char **argv)
{
    m_Game = *game;
    return 0;
}

TEST(actual_recorder_counts_a_miss_before_the_delayed_life_debit)
{
    Fake_Reset();
    char *args[] = { "th02record" };
    CHECK_EQ_INT(RecorderProgram_Main(1, args), 0);
    Session_Init();
    fake_Scene.stack.depth = 1;
    fake_Scene.stack.scenes[0] = SCENE_GAMEPLAY;
    const INPUT_SAMPLE input = {};
    m_Game.tick(&input);
    fake_Player.hit = 1;
    fake_Player.invincibility = 1;
    m_Game.tick(&input);
    CHECK_EQ_INT(m_Game.sample().setbacks, 0);
    fake_Player.invincibility = 0;
    fake_Player.bomb_invincible = 1;
    m_Game.tick(&input);
    CHECK_EQ_INT(m_Game.sample().setbacks, 0);
    fake_Player.bomb_invincible = 0;
    m_Game.tick(&input);
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    fake_Miss.stage_misses = 1;
    m_Game.tick(&input);
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    m_Game.tick(&input);
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    fake_Player.hit = 0;
    m_Game.tick(&input);
    Session_AdvanceStage();
    fake_Miss.stage_misses = 0;
    m_Game.tick(&input);
    CHECK_EQ_INT(m_Game.sample().setbacks, 1);
    fake_Player.hit = 1;
    m_Game.tick(&input);
    CHECK_EQ_INT(m_Game.sample().setbacks, 2);
}
