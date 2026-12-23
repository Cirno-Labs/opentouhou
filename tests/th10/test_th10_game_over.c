#include "tests/test.h"
#include "tests/th10/th10_menu_setup.h"
#include "th10/menu.h"
#include "th10/player.h"
#include "th10/progress.h"
#include "th10/scene.h"
#include "th10/scenes/gameplay.h"
#include "th10/scenes/scores.h"
#include "th10/session.h"

#include <string.h>

#define M_ENTRY_START 0
// The calcs that the select takes from the last press to the stage.
#define M_LAUNCH_TICKS 120
// Bounds the calcs from the stage's start to the player's last death.
#define M_DEATH_TICKS 600
// Outlasts each wait of the game over and the score entry: before ok,
// before the score entry opens, before it takes a name, and before the
// game over leaves.
#define M_WAIT_TICKS 13

static const BUTTONS_SAMPLE m_Shoot = { .shoot = true };
static const BUTTONS_SAMPLE m_Up = { .up = true };
static const BUTTONS_SAMPLE m_Left = { .left = true };

// Starts Reimu A on Easy from the title, takes all lives but the last,
// runs into shots until the game over opens and puts points on the score.
static void M_StartGameOver(const char *const case_name, const int32_t points)
{
    MenuSetup_Start(case_name);
    MenuSetup_OpenMenu();
    MenuSetup_Choose(M_ENTRY_START);
    MenuSetup_Press(m_Up);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_CHARACTER);
    MenuSetup_PressTo(m_Shoot, MENU_SCREEN_SHOT_TYPE);
    MenuSetup_Press(m_Shoot);
    for (int32_t i = 0; i < M_LAUNCH_TICKS && !Scene_IsOpen(SCENE_GAMEPLAY);
         i++) {
        MenuSetup_Run(1);
    }
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    Session_LoseLife();
    Session_LoseLife();
    for (int32_t i = 0; i < M_DEATH_TICKS && !Scene_IsOpen(SCENE_GAME_OVER);
         i++) {
        Player_CheckHit(g_Player->pos, (VEC3) { 8.0f, 8.0f, 0.0f });
        MenuSetup_Run(1);
    }
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    // Adds the points only now: in play, a score that reaches an extend
    // gives a life.
    Session_AddScore(points);
    MenuSetup_Run(M_WAIT_TICKS);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(2 * M_WAIT_TICKS);
}

static const HIGH_SCORE *M_GetBest(void)
{
    const SCORE_RECORD *const record = Progress_GetRecord(CHARACTER_REIMU, 0);
    return &record->high_scores[DIFFICULTY_EASY][0];
}

TEST(a_score_off_the_list_offers_the_title_first)
{
    M_StartGameOver("game_over_title", 0);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK_EQ_INT(g_ScoresBoard->entry, -1);
    const int32_t calcs = g_Gameplay->timer.current;
    MenuSetup_Press(m_Shoot);
    CHECK_EQ_INT(g_Gameplay->timer.current, calcs);
    MenuSetup_Run(M_WAIT_TICKS);
    CHECK(!Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(Scene_IsOpen(SCENE_TITLE));
    MenuSetup_Stop();
}

TEST(a_ranking_score_takes_a_name_then_continues)
{
    M_StartGameOver("game_over_name", 50000000);
    CHECK(Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK_EQ_INT(g_ScoresBoard->entry, 0);
    CHECK(M_GetBest()->score != 50000000);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Press(m_Left);
    MenuSetup_Press(m_Up);
    MenuSetup_Press(m_Shoot);
    CHECK(!Scene_IsOpen(SCENE_SCORE_ENTRY));
    CHECK(memcmp(M_GetBest()->name, "A       ", 9) == 0);
    CHECK_EQ_INT(M_GetBest()->score, 50000000);
    CHECK(memcmp(g_Progress->settings.last_name, "A       ", 9) == 0);
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_WAIT_TICKS);
    CHECK(!Scene_IsOpen(SCENE_GAME_OVER));
    CHECK(Scene_IsOpen(SCENE_GAMEPLAY));
    CHECK(g_Gameplay->timer.current < 10);
    CHECK_EQ_INT(g_Session->player.lives, 2);
    CHECK_EQ_INT(g_Session->player.continues, 0);
    MenuSetup_Stop();
}

TEST(save_replay_is_not_ported_and_keeps_the_menu)
{
    M_StartGameOver("game_over_replay", 0);
    MenuSetup_Press(m_Up);
    MenuSetup_Press(m_Shoot);
    MenuSetup_Run(M_WAIT_TICKS);
    CHECK(Scene_IsOpen(SCENE_GAME_OVER));
    MenuSetup_Stop();
}
